#include "native_contracts.h"

#include <chrono>
#include <iostream>
#include <random>
#include <thread>

namespace {
using namespace std::chrono_literals;

void Check(bool passed, const std::string& message)
{
	if (!passed)
		throw std::runtime_error(message);
}

template <typename Condition>
void PumpUntil(Condition done)
{
	const auto deadline = std::chrono::steady_clock::now() + 5s;
	while (!done()) {
		g_TaskQueue.CompleteFrame(10);
		Check(std::chrono::steady_clock::now() < deadline, "Timed out waiting for a WebSocket callback");
		std::this_thread::sleep_for(2ms);
	}
}

struct ServerCallbacks
{
	RecordingForward open, messages, close;
};

cell_t Listen(NativeContext& ctx, TestHandles& handles, ServerCallbacks& callbacks)
{
	// IXWebSocket reports the configured port even when binding port zero.
	// Bind directly, retrying another high port in case of concurrent tests.
	std::mt19937 generator(std::random_device{}());
	std::uniform_int_distribution<int> ports(49152, 65535);
	for (int attempt = 0; attempt < 10; ++attempt) {
		const auto server = ctx.Call("WebSocketServer.WebSocketServer", {ctx.String("127.0.0.1"), ports(generator), 0, 0});
		Check(server != 0, "Could not create server");
		auto& socket = handles.Server(server);
		socket.pOpenForward = &callbacks.open;
		socket.pMessageForward = &callbacks.messages;
		socket.pCloseForward = &callbacks.close;
		if (ctx.Call("WebSocketServer.Start", {server}))
			return server;
		handlesys->FreeHandle(server, nullptr);
		ctx.error.clear();
	}
	throw std::runtime_error("Could not bind a loopback WebSocket listener");
}

const std::string& Text(const Arguments& args, size_t index)
{
	return std::get<std::string>(args.at(index));
}

void CheckMessage(const Arguments& args, cell_t handle, const std::string& payload)
{
	const Arguments expected{handle, payload, static_cast<cell_t>(payload.size() + 1)};
	Check(args == expected, "Wrong client handle, KeyValues bytes or buffer size");
}

template <typename Condition>
void WaitForNetwork(Condition done)
{
	// Leave the game thread's callback queue untouched while the peers exchange frames.
	const auto deadline = std::chrono::steady_clock::now() + 5s;
	while (!done()) {
		Check(std::chrono::steady_clock::now() < deadline, "Timed out waiting for network I/O");
		std::this_thread::sleep_for(1ms);
	}
}

void WaitForPong(WebSocketClient& client)
{
	const auto pongs = client.m_webSocket->getStats().pongsReceived.load();
	Check(client.m_webSocket->ping("sync").success, "Could not send test ping");
	WaitForNetwork([&] { return client.m_webSocket->getStats().pongsReceived.load() > pongs; });
}

void TestInboundLimits(TestHandles& handles)
{
	NativeContext ctx;
	ServerCallbacks callbacks;
	const OwnedHandle listener(Listen(ctx, handles, callbacks));
	const auto server = listener.value;
	auto& transport = handles.Server(server).m_webSocketServer;
	const auto url = ctx.String("ws://127.0.0.1:" + std::to_string(transport.getPort()));
	const OwnedHandle first(ctx.Call("WebSocket.WebSocket", {url, WebSocket_STRING}));
	const OwnedHandle second(ctx.Call("WebSocket.WebSocket", {url, WebSocket_STRING}));
	Check(ctx.Call("WebSocket.Connect", {first.value}), "Could not start first client");
	PumpUntil([&] { return callbacks.open.calls.size() == 1 && handles.Client(first.value).IsConnected(); });
	const auto firstId = Text(callbacks.open.calls[0], 2);
	Check(ctx.Call("WebSocket.Connect", {second.value}), "Could not start second client");
	PumpUntil([&] { return callbacks.open.calls.size() == 2 && handles.Client(second.value).IsConnected(); });
	const auto secondId = Text(callbacks.open.calls[1], 2);

	const std::string bytes = "WebSocketServer.MaxMessageBytes";
	const std::string pending = "WebSocketServer.MaxPendingMessagesPerClient";
	Check(ctx.Call(bytes + ".get", {server}) == 65536 && ctx.Call(pending + ".get", {server}) == 32,
	      "Wrong inbound defaults");
	for (const auto& property : {bytes, pending}) {
		const auto initial = ctx.Call(property + ".get", {server});
		Check(!ctx.Call(property + ".set", {server, -1}) && !ctx.error.empty(), "Accepted negative limit");
		ctx.error.clear();
		Check(ctx.Call(property + ".get", {server}) == initial, "Invalid update changed the limit");
	}

	Check(ctx.Call(bytes + ".set", {server, 4}) && ctx.Call(pending + ".set", {server, 1}), "Could not set inbound limits");
	Check(ctx.Call("WebSocket.WriteString", {first.value, ctx.String(u8"ññ")}), "Could not send exact byte limit");
	WaitForPong(handles.Client(first.value));
	Check(ctx.Call("WebSocket.WriteString", {second.value, ctx.String("peer")}), "Could not send from second peer");
	WaitForPong(handles.Client(second.value));
	Check(ctx.Call("WebSocket.WriteString", {first.value, ctx.String("over")}), "Could not send second queued message");
	WaitForNetwork([&] { return !transport.getClientById(firstId); });
	callbacks.messages.onExecute = [&](const Arguments& args) {
		const auto sender = std::get<cell_t>(args.at(1));
		const bool connected = ctx.Call("WebSocket.Connected.get", {sender});
		Check(connected == (Text(args, 5) == secondId), "Queued callback lost its sender after disconnect");
	};
	PumpUntil([&] { return callbacks.close.calls.size() == 1; });
	Check(std::get<cell_t>(callbacks.close.calls.front().at(1)) == 1008 &&
	      Text(callbacks.close.calls.front(), 4) == firstId, "Pending limit closed wrong peer or returned wrong code");
	Check(callbacks.messages.calls.size() == 2 && Text(callbacks.messages.calls[0], 2) == u8"ññ" &&
	      Text(callbacks.messages.calls[0], 5) == firstId && Text(callbacks.messages.calls[1], 5) == secondId,
	      "Pending limit lost admitted messages or mixed up connections");

	callbacks.messages.onExecute = {};
	Check(ctx.Call("WebSocket.WriteString", {second.value, ctx.String("next")}), "Could not reuse the drained slot");
	PumpUntil([&] { return callbacks.messages.calls.size() == 3; });
	Check(Text(callbacks.messages.calls.back(), 2) == "next", "Draining did not restore capacity");
	Check(ctx.Call(bytes + ".set", {server, 0}) && ctx.Call(pending + ".set", {server, 0}), "Could not disable limits");
	for (int i = 0; i < 3; ++i)
		Check(ctx.Call("WebSocket.WriteString", {second.value, ctx.String("longer than four")}), "Could not send queued payload");
	WaitForPong(handles.Client(second.value));
	PumpUntil([&] { return callbacks.messages.calls.size() == 6; });
	Check(ctx.Call(bytes + ".set", {server, 4}), "Could not restore byte limit");
	Check(ctx.Call("WebSocket.WriteString", {second.value, ctx.String(u8"ññx")}), "Could not send five-byte payload");
	PumpUntil([&] { return callbacks.close.calls.size() == 2; });
	Check(std::get<cell_t>(callbacks.close.calls.back().at(1)) == 1009 &&
	      Text(callbacks.close.calls.back(), 4) == secondId && callbacks.messages.calls.size() == 6,
	      "Byte limit did not reject the entire message");
	Check(ctx.error.empty(), ctx.error);
}

void TestSendFailure(TestHandles& handles)
{
	NativeContext ctx;
	ServerCallbacks callbacks;
	const OwnedHandle listener(Listen(ctx, handles, callbacks));
	auto& server = handles.Server(listener.value);
	const auto url = ctx.String("ws://127.0.0.1:" + std::to_string(server.m_webSocketServer.getPort()));
	const OwnedHandle client(ctx.Call("WebSocket.WebSocket", {url, WebSocket_STRING}));
	Check(ctx.Call("WebSocket.Connect", {client.value}), "Could not connect");
	PumpUntil([&] { return callbacks.open.calls.size() == 1; });
	const auto id = Text(callbacks.open.calls.front(), 2);
	Check(server.m_webSocketServer.getClientById(id) != nullptr, "Test peer is missing");
	// The text send API rejects Latin-1 input locally. A known peer alone cannot report success.
	const auto latin1 = ctx.String(std::string(1, static_cast<char>(0xe9)));
	Check(!ctx.Call("WebSocketServer.SendMessageToClient", {listener.value, ctx.String(id), latin1}),
	      "Native returned success after the transport rejected the send");
	PumpUntil([&] { return !callbacks.close.calls.empty(); });
}
void Exchange(TestHandles& handles)
{
	ServerCallbacks callbacks;
	RecordingForward firstMessages, secondMessages, clientOpen, clientClose;
	NativeContext ctx;
	const OwnedHandle listener(Listen(ctx, handles, callbacks));
	const auto serverId = listener.value;
	auto& server = handles.Server(serverId);
	handles.released.clear(); // A bind retry may have released an unused listener.

	const auto url = ctx.String("ws://127.0.0.1:" + std::to_string(server.m_webSocketServer.getPort()));
	const OwnedHandle firstHandle(ctx.Call("WebSocket.WebSocket", {url, WebSocket_STRING}));
	const OwnedHandle secondHandle(ctx.Call("WebSocket.WebSocket", {url, WebSocket_STRING}));
	const auto firstSocket = firstHandle.value;
	const auto secondSocket = secondHandle.value;
	auto& first = handles.Client(firstSocket);
	auto& second = handles.Client(secondSocket);
	first.pMessageForward = &firstMessages;
	second.pMessageForward = &secondMessages;
	first.pOpenForward = &clientOpen;
	first.pCloseForward = &clientClose;
	Check(ctx.Call("WebSocket.AutoReconnect.set", {secondSocket, 0}), "Could not disable reconnect before server-side close");
	const auto header = ctx.String("X-Client");
	Check(ctx.Call("WebSocket.SetHeader", {firstSocket, header, ctx.String("first")}), "Could not set client header");
	const auto start = std::chrono::steady_clock::now();
	Check(ctx.Call("WebSocket.Connect", {firstSocket}), "Could not start first client");
	PumpUntil([&] { return callbacks.open.calls.size() == 1 && clientOpen.calls.size() == 1; });
	Check(clientOpen.calls.front() == Arguments{firstSocket}, "Wrong client open callback");
	const std::string firstId = Text(callbacks.open.calls.front(), 2);
	const std::string address = Text(callbacks.open.calls.front(), 1);
	const auto firstIdAddr = ctx.String(firstId);
	const auto output = ctx.String("");
	Check(ctx.Call("WebSocket.GetHeader", {firstSocket, ctx.String("Upgrade"), output, 64}) && ctx.At(output) == "websocket",
	      "Client could not read the upgrade response");
	Check(!ctx.Call("WebSocket.GetHeader", {firstSocket, ctx.String("X-Missing"), output, 64}),
	      "Client reported a missing response header as present");
	Check(ctx.Call("WebSocketServer.GetHeader", {serverId, firstIdAddr, header, output, 64}) && ctx.At(output) == "first",
	      "Missing handshake header");
	Check(ctx.Call("WebSocketServer.GetClientIdByIndex", {serverId, 0, output, 128}) && ctx.At(output) == firstId,
	      "Wrong client ID at index zero");
	Check(ctx.Call("WebSocketServer.MaxClientIdLength.get", {serverId}) == static_cast<cell_t>(firstId.size() + 1),
	      "Client ID buffer length excludes the terminator");

	Check(ctx.Call("WebSocket.Connect", {secondSocket}), "Could not start second client");
	PumpUntil([&] { return callbacks.open.calls.size() == 2 && ctx.Call("WebSocket.Connected.get", {secondSocket}); });
	const std::string secondId = Text(callbacks.open.calls.back(), 2);
	Check(firstId != secondId && ctx.Call("WebSocketServer.ClientsCount.get", {serverId}) == 2, "Client IDs are not distinct");
	Check(!ctx.Call("WebSocketServer.SendMessageToClient", {serverId, ctx.String("missing"), ctx.String("ignored")}), "Unknown client accepted a message");

	const std::string request = u8"\"request\"\n{\n\t\"sequence\" \"41\"\n\t\"jugador\" { \"nombre\" \"José Pérez\" }\n}\n";
	const std::string reply = "\"reply\"\n{\n\t\"sequence\"\t\t\"42\"\n}\n";
	const std::string event = "\"event\" { \"estado\" \"listo\" }";
	Check(ctx.Call("WebSocket.WriteString", {firstSocket, ctx.String(request)}), "Could not send request");
	PumpUntil([&] { return callbacks.messages.calls.size() == 1; });
	Check(handles.released.size() == 1, "Temporary client handle was not released");
	const Arguments expected{serverId, static_cast<cell_t>(handles.released.front()), request,
	                         static_cast<cell_t>(request.size() + 1), address, firstId};
	Check(callbacks.messages.calls.front() == expected, "Server callback changed the KeyValues request or its sender");

	Check(ctx.Call("WebSocketServer.SendMessageToClient", {serverId, firstIdAddr, ctx.String(reply)}), "Could not send targeted reply");
	Check(ctx.Call("WebSocketServer.BroadcastMessage", {serverId, ctx.String(event)}), "Broadcast failed");
	PumpUntil([&] { return firstMessages.calls.size() >= 2 && !secondMessages.calls.empty(); });
	CheckMessage(firstMessages.calls.at(0), firstSocket, reply);
	CheckMessage(firstMessages.calls.at(1), firstSocket, event);
	CheckMessage(secondMessages.calls.at(0), secondSocket, event);

	callbacks.messages.onExecute = [&ctx, reply](const Arguments& args) {
		const auto sender = std::get<cell_t>(args.at(1));
		Check(ctx.Call("WebSocket.Connected.get", {sender}) && ctx.Call("WebSocket.WriteString", {sender, ctx.String(reply)}),
		      "Could not reply using the callback's temporary client handle");
	};
	Check(ctx.Call("WebSocket.WriteString", {secondSocket, ctx.String(event)}), "Could not send second client's document");
	PumpUntil([&] { return callbacks.messages.calls.size() == 2 && secondMessages.calls.size() >= 2; });
	CheckMessage(secondMessages.calls.at(1), secondSocket, reply);
	Check(handles.released.size() == 2 && handles.released[0] != handles.released[1], "Invalid temporary handles");
	Check(Text(callbacks.messages.calls.back(), 2) == event && Text(callbacks.messages.calls.back(), 5) == secondId,
	      "Second client's document or identity changed");

	callbacks.messages.onExecute = {};
	Check(ctx.Call("WebSocket.MessagesSent.get", {firstSocket}) == 1 &&
	      ctx.Call("WebSocket.MessagesReceived.get", {firstSocket}) == 2, "Incorrect message counts for first client");
	Check(ctx.Call("WebSocket.BytesSent.get", {firstSocket}) > 0 && ctx.Call("WebSocket.BytesReceived.get", {firstSocket}) > 0,
	      "Transferred bytes were not recorded");
	PumpUntil([&] { return ctx.Call("WebSocket.ConnectionDuration.get", {firstSocket}) >= 1; });
	const auto duration = ctx.Call("WebSocket.ConnectionDuration.get", {firstSocket});
	const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start);
	Check(duration <= elapsed.count(), "Connection duration exceeds time since Connect");
	Check(ctx.Call("WebSocket.ResetStats", {firstSocket}) &&
	      !ctx.Call("WebSocket.MessagesSent.get", {firstSocket}) && !ctx.Call("WebSocket.BytesReceived.get", {firstSocket}),
	      "Reset did not clear counters");
	Check(ctx.Call("WebSocket.MessagesSent.get", {secondSocket}) == 1, "Reset affected the second client");
	Check(ctx.error.empty(), ctx.error);
	Check(!ctx.Call("WebSocket.Connected.get", {static_cast<cell_t>(handles.released.back())}) &&
	      ctx.error.find("Invalid WebSocket handle") != std::string::npos, "Released callback handle remained usable");
	ctx.error.clear();

	Check(ctx.Call("WebSocket.Disconnect", {firstSocket}), "Could not close first client");
	PumpUntil([&] { return !callbacks.close.calls.empty() && !clientClose.calls.empty(); });
	Check(Text(callbacks.close.calls.front(), 4) == firstId && !ctx.Call("WebSocket.Connected.get", {firstSocket}), "Wrong disconnected client");
	PumpUntil([&] { return ctx.Call("WebSocketServer.ClientsCount.get", {serverId}) == 1; });
	Check(!ctx.Call("WebSocketServer.GetHeader", {serverId, firstIdAddr, header, output, 64}) &&
	      !ctx.Call("WebSocketServer.DisconnectClient", {serverId, firstIdAddr}),
	      "Closed client is still reachable");
	Check(ctx.Call("WebSocketServer.SendMessageToClient", {serverId, ctx.String(secondId), ctx.String(event)}), "Remaining client lost after peer disconnect");
	PumpUntil([&] { return secondMessages.calls.size() >= 3; });
	CheckMessage(secondMessages.calls.at(2), secondSocket, event);
	Check(ctx.Call("WebSocketServer.DisconnectClient", {serverId, ctx.String(secondId)}), "Could not close remaining client");
	PumpUntil([&] { return callbacks.close.calls.size() == 2; });
	Check(firstMessages.calls.size() == 2 && secondMessages.calls.size() == 3, "Unexpected duplicate or cross-client delivery");
	Check(ctx.Call("WebSocketServer.Stop", {serverId}), "Could not stop listener");
	Check(ctx.error.empty(), ctx.error);
}
void CheckOptions(NativeContext& ctx, const std::string& prefix, cell_t handle,
                  std::initializer_list<std::pair<const char*, cell_t>> options)
{
	// Read after all writes to catch setters that overwrite a sibling option.
	for (const auto& [name, value] : options)
		Check(ctx.Call(prefix + name + ".set", {handle, value}), "Failed to set " + prefix + name);
	for (const auto& [name, value] : options)
		Check(ctx.Call(prefix + name + ".get", {handle}) == value, "Wrong value for " + prefix + name);
}

void SocketOptions()
{
	NativeContext ctx;
	const OwnedHandle client(ctx.Call("WebSocket.WebSocket", {ctx.String("ws://127.0.0.1"), WebSocket_STRING}));
	const OwnedHandle server(ctx.Call("WebSocketServer.WebSocketServer", {ctx.String("127.0.0.1"), 0, 0, 0}));
	CheckOptions(ctx, "WebSocket.", client.value, {{"AutoReconnect", 1}, {"MinReconnectWait", 200},
	             {"MaxReconnectWait", 900}, {"HandshakeTimeout", 14}, {"PingInterval", 23},
	             {"PingTimeout", 31}, {"IdleTimeout", 42}, {"SendTimeout", 53}, {"CloseTimeout", 64}});
	CheckOptions(ctx, "WebSocketServer.", server.value, {{"MaxConnectionsPerIp", 3}, {"EnablePong", 0},
	             {"PerMessageDeflate", 0}, {"HandshakeTimeout", 15}, {"PingTimeout", 32},
	             {"IdleTimeout", 43}, {"SendTimeout", 54}, {"CloseTimeout", 65}});
	Check(ctx.Call("WebSocket.AutoReconnect.set", {client.value, 0}), "Could not disable reconnect");
	Check(ctx.error.empty(), ctx.error);
	Check(!ctx.Call("WebSocket.MinReconnectWait.get", {client.value}) &&
	      ctx.error.find("auto reconnection not enabled") != std::string::npos, "Missing error for disabled reconnect");
	ctx.error.clear();
	Check(!ctx.Call("WebSocketServer.ClientsCount.get", {client.value}) &&
	      ctx.error.find("Invalid WebSocketServer handle") != std::string::npos, "Server accepted a client handle");
	ctx.error.clear();
	Check(!ctx.Call("WebSocket.Disconnect", {client.value}) &&
	      ctx.error.find("not connected") != std::string::npos, "Disconnected socket reported successful disconnect");
}
} // namespace

int main(int argc, char** argv)
{
	TestExtension extension;
	TestForwards manager;
	TestHandles clients;
	myself = &extension;
	forwards = &manager;
	handlesys = &clients;
	TestSourceMod core;
	TestShares shares;
	smutils = &core;
	sharesys = &shares;
	core.gamePath = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();

	try {
		Check(g_WebsocketExt.SDK_OnLoad(nullptr, 0, false), "Extension load failed");
		Check(shares.tables == std::vector<const sp_nativeinfo_t*>{ws_natives, ws_natives_server, http_natives} &&
		      shares.library == "websocket" && core.frame, "Missing extension registrations");
		core.frame(false);
		if (argc == 1)
			Exchange(clients);
		else if (argc == 2 && std::string(argv[1]) == "--limits")
			TestInboundLimits(clients);
		else if (argc == 2 && std::string(argv[1]) == "--send-failure")
			TestSendFailure(clients);
		else if (argc == 2 && std::string(argv[1]) == "--options")
			SocketOptions();
		else if (argc == 2 && std::string(argv[1]) == "--settings")
			TestTransportSettings(clients, core);
		else if (argc == 2 && std::string(argv[1]) == "--callbacks")
			TestCallbackRegistration(clients, manager, core, shares);
		else if (argc == 4 && std::string(argv[1]) == "--http")
			TestHttpDelivery(clients, argv[2], argv[3]);
		else
			throw std::runtime_error("Unknown test scenario");
		g_WebsocketExt.SDK_OnUnload();
		Check(clients.types.empty() && manager.owned.empty() && !core.frame, "Extension cleanup incomplete");
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
