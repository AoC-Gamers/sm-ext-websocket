#include "websocket_services.h"
#include "websocket/ws_server.h"

#include <chrono>
#include <iostream>
#include <random>
#include <thread>
#include <netinet/in.h>

namespace {
using namespace std::chrono_literals;

void Check(bool passed, const char* message)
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

std::unique_ptr<WebSocketServer> Listen()
{
	// IXWebSocket reports the configured port even when binding port zero.
	// Bind directly, retrying another high port in case of concurrent tests.
	std::mt19937 generator(std::random_device{}());
	std::uniform_int_distribution<int> ports(49152, 65535);
	for (int attempt = 0; attempt < 10; ++attempt) {
		auto server = std::make_unique<WebSocketServer>("127.0.0.1", ports(generator), AF_INET, 0);
		if (!server->m_webSocketServer.listen())
			return server;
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

void Exchange(ClientHandles& handles)
{
	RecordingForward serverOpen, serverMessages, serverClose, firstMessages, secondMessages, clientOpen, clientClose;
	auto server = Listen();
	server->m_webSocketServer_handle = 10;
	server->pOpenForward = &serverOpen;
	server->pMessageForward = &serverMessages;
	server->pCloseForward = &serverClose;
	server->m_webSocketServer.start();

	const std::string url = "ws://127.0.0.1:" + std::to_string(server->m_webSocketServer.getPort());
	WebSocketClient first(url.c_str(), WebSocket_STRING);
	WebSocketClient second(url.c_str(), WebSocket_STRING);
	first.m_websocket_handle = 11;
	second.m_websocket_handle = 12;
	first.pMessageForward = &firstMessages;
	second.pMessageForward = &secondMessages;
	first.pOpenForward = &clientOpen;
	first.pCloseForward = &clientClose;
	first.m_webSocket->setExtraHeaders({{"X-Client", "first"}});
	first.m_webSocket->start();
	PumpUntil([&] { return serverOpen.calls.size() == 1 && clientOpen.calls.size() == 1; });
	Check(clientOpen.calls.front() == Arguments{11}, "Wrong client open callback");
	const std::string firstId = Text(serverOpen.calls.front(), 2);
	const std::string address = Text(serverOpen.calls.front(), 1);
	ix::WebSocketHttpHeaders headers;
	Check(server->getClientHeaders(firstId, headers) && headers.at("X-Client") == "first", "Missing handshake header");

	second.m_webSocket->start();
	PumpUntil([&] { return serverOpen.calls.size() == 2 && second.IsConnected(); });
	const std::string secondId = Text(serverOpen.calls.back(), 2);
	Check(firstId != secondId && server->getClientIds().size() == 2, "Client IDs are not distinct");
	Check(!server->sendToClient("missing", "ignored"), "Unknown client accepted a message");

	const std::string request = u8"\"request\"\n{\n\t\"sequence\" \"41\"\n\t\"jugador\" { \"nombre\" \"José Pérez\" }\n}\n";
	const std::string reply = "\"reply\"\n{\n\t\"sequence\"\t\t\"42\"\n}\n";
	const std::string event = "\"event\" { \"estado\" \"listo\" }";
	Check(first.m_webSocket->sendText(request).success, "Could not send request");
	PumpUntil([&] { return serverMessages.calls.size() == 1; });
	Check(handles.released.size() == 1, "Temporary client handle was not released");
	const Arguments expected{10, static_cast<cell_t>(handles.released.front()), request,
	                         static_cast<cell_t>(request.size() + 1), address, firstId};
	Check(serverMessages.calls.front() == expected, "Server callback changed the KeyValues request or its sender");

	Check(server->sendToClient(firstId, reply), "Could not send targeted reply");
	server->broadcastMessage(event);
	PumpUntil([&] { return firstMessages.calls.size() >= 2 && !secondMessages.calls.empty(); });
	CheckMessage(firstMessages.calls.at(0), 11, reply);
	CheckMessage(firstMessages.calls.at(1), 11, event);
	CheckMessage(secondMessages.calls.at(0), 12, event);

	serverMessages.onExecute = [&](const Arguments& args) {
		auto& sender = handles.Get(std::get<cell_t>(args.at(1)));
		Check(sender.IsConnected() && sender.m_webSocket->sendText(reply).success,
		      "Could not reply using the callback's temporary client handle");
	};
	Check(second.m_webSocket->sendText(event).success, "Could not send second client's document");
	PumpUntil([&] { return serverMessages.calls.size() == 2 && secondMessages.calls.size() >= 2; });
	CheckMessage(secondMessages.calls.at(1), 12, reply);
	Check(handles.released.size() == 2 && handles.released[0] != handles.released[1], "Invalid temporary handles");
	Check(Text(serverMessages.calls.back(), 2) == event && Text(serverMessages.calls.back(), 5) == secondId,
	      "Second client's document or identity changed");

	first.m_webSocket->stop();
	PumpUntil([&] { return !serverClose.calls.empty() && !clientClose.calls.empty(); });
	Check(Text(serverClose.calls.front(), 4) == firstId && !first.IsConnected(), "Wrong disconnected client");
	PumpUntil([&] { return server->getClientIds().size() == 1; });
	Check(!server->getClientHeaders(firstId, headers) && !server->disconnectClient(firstId),
	      "Closed client is still reachable");
	Check(server->sendToClient(secondId, event), "Remaining client lost after peer disconnect");
	PumpUntil([&] { return secondMessages.calls.size() >= 3; });
	CheckMessage(secondMessages.calls.at(2), 12, event);
	second.m_webSocket->stop();
	PumpUntil([&] { return serverClose.calls.size() == 2; });
	Check(firstMessages.calls.size() == 2 && secondMessages.calls.size() == 3, "Unexpected duplicate or cross-client delivery");
}
} // namespace

int main()
{
	TestExtension extension;
	TestForwards manager;
	ClientHandles clients;
	myself = &extension;
	forwards = &manager;
	handlesys = &clients;
	g_htWsClient = 1;
	try {
		Exchange(clients);
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
