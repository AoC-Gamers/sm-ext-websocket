#include "native_contracts.h"

#include <chrono>
#include <thread>

namespace {
void Require(bool ok, const std::string& message)
{
	if (!ok)
		throw std::runtime_error(message);
}

void BoolProperty(NativeContext& ctx, const std::string& name, cell_t handle)
{
	for (cell_t value : {1, 0, 1}) {
		Require(ctx.Call(name + ".set", {handle, value}) == 1, name + " setter failed");
		Require(ctx.Call(name + ".get", {handle}) == value, name + " did not round trip");
	}
}

void CheckTLS(NativeContext& ctx, const std::string& api, cell_t handle,
              const ix::SocketTLSOptions& options, const std::filesystem::path& root)
{
	const std::string fixtures = "third_party/ixwebsocket/test/compatibility/python/websockets/";
	const auto cert = fixtures + "trusted-client-crt.pem";
	const auto key = fixtures + "trusted-client-key.pem";
	const std::string ca = "third_party/ixwebsocket/test/cacert.pem";
	Require(!ctx.Call(api + ".SetTLSCAFile", {handle, ctx.String("missing-ca.pem")}) &&
	        ctx.error.find("caFile not found") != std::string::npos, api + " accepted missing CA");
	ctx.error.clear();
	Require(ctx.Call(api + ".SetTLSCAFile", {handle, ctx.String("SYSTEM")}) && options.caFile == "SYSTEM",
	        api + " lost the system CA selection");
	Require(ctx.Call(api + ".SetTLSCAFile", {handle, ctx.String(ca)}) && options.caFile == root / ca,
	        api + " did not resolve a game-relative CA path");
	Require(ctx.Call(api + ".SetTLSCertAndKey", {handle, ctx.String(cert), ctx.String(key)}) &&
	        options.certFile == root / cert && options.keyFile == root / key, api + " lost the certificate pair");
	Require(ctx.Call(api + ".SetTLSCiphers", {handle, ctx.String("HIGH")}) && options.ciphers == "HIGH",
	        api + " cipher selection failed");
	BoolProperty(ctx, api + ".HostnameValidation", handle);
}

void Proxy(NativeContext& ctx, const std::string& api, cell_t handle)
{
	Require(!ctx.Call(api + ".HasProxy.get", {handle}), "Unexpected initial proxy");
	Require(ctx.Call(api + ".SetProxy", {handle, ctx.String("http://127.0.0.1:3128")}) &&
	        ctx.Call(api + ".HasProxy.get", {handle}), api + " did not enable proxy");
	Require(ctx.Call(api + ".ClearProxy", {handle}) && !ctx.Call(api + ".HasProxy.get", {handle}),
	        api + " did not clear proxy");
}

void Register(NativeContext& ctx, const std::string& name, cell_t handle,
              IChangeableForward*& slot, const std::vector<ParamType>& signature)
{
	Require(!ctx.Call(name, {handle, 0}) && ctx.error.find("forward") != std::string::npos,
	        name + " accepted a missing callback");
	ctx.error.clear();
	Require(ctx.Call(name, {handle, NativeContext::callbackId}), name + " registration failed");
	auto* forward = static_cast<RecordingForward*>(slot);
	Require(forward && forward->bound && forward->signature == signature, name + " callback signature changed");
}

const std::vector<Arguments>& Calls(IChangeableForward* forward)
{
	return static_cast<RecordingForward*>(forward)->calls;
}
} // namespace

void TestTransportSettings(TestHandles& handles, const TestSourceMod& core)
{
	NativeContext ctx;
	const OwnedHandle client(ctx.Call("WebSocket.WebSocket", {ctx.String("ws://127.0.0.1"), WebSocket_STRING}));
	const OwnedHandle server(ctx.Call("WebSocketServer.WebSocketServer", {ctx.String("127.0.0.1"), 0, 0, 0}));
	const OwnedHandle request(ctx.Call("HttpRequest.HttpRequest", {ctx.String("http://127.0.0.1")}));
	auto& ws = handles.Client(client.value);
	auto& listener = handles.Server(server.value);
	auto& http = handles.Request(request.value);

	CheckTLS(ctx, "WebSocket", client.value, ws.m_tlsOptions, core.gamePath);
	CheckTLS(ctx, "WebSocketServer", server.value, listener.m_tlsOptions, core.gamePath);
	CheckTLS(ctx, "HttpRequest", request.value, http.m_tlsOptions, core.gamePath);
	BoolProperty(ctx, "WebSocket.TLSEnabled", client.value);
	BoolProperty(ctx, "WebSocketServer.TLSEnabled", server.value);
	Proxy(ctx, "WebSocket", client.value);
	Proxy(ctx, "HttpRequest", request.value);

	const auto protocol = ctx.String("keyvalues");
	for (const auto& [api, handle] : std::vector<std::pair<std::string, cell_t>>{
	         {"WebSocket", client.value}, {"WebSocketServer", server.value}}) {
		Require(ctx.Call(api + ".AddSubProtocol", {handle, protocol}), "Could not add subprotocol");
		if (handle == client.value)
			Require(ws.m_webSocket->getSubProtocols() == std::vector<std::string>{"keyvalues"}, "Wrong subprotocol");
		Require(ctx.Call(api + ".RemoveSubProtocol", {handle, protocol}), "Could not remove subprotocol");
		Require(ctx.Call(api + ".AddSubProtocol", {handle, protocol}) && ctx.Call(api + ".ClearSubProtocols", {handle}),
		        "Could not clear subprotocols");
	}
	Require(ws.m_webSocket->getSubProtocols().empty(), "Client retained cleared subprotocol");
	const auto output = ctx.String("");
	for (const std::string field : {"UserAgent", "ServerHeader"}) {
		const auto value = "sm-test/" + field;
		Require(ctx.Call("WebSocket_Set" + field, {ctx.String(value)}) &&
		        ctx.Call("WebSocket_Get" + field, {output, 64}) && ctx.At(output) == value, "Wrong " + field);
	}
	for (const std::string metric : {"PingsSent", "PingsReceived", "PongsSent", "PongsReceived", "BufferedAmount", "ConnectionDuration"})
		Require(!ctx.Call("WebSocket." + metric + ".get", {client.value}), "Unexpected initial " + metric);
	Require(ctx.Call("WebSocket.ReadyState.get", {client.value}) == static_cast<cell_t>(ix::ReadyState::Closed),
	        "New WebSocket is not closed");
	Require(!ctx.Call("WebSocketServer.GetConnectionCountForIp", {server.value, ctx.String("127.0.0.1")}),
	        "Inactive server reported a connection");
	Require(!ctx.Call("WebSocketServer.GetClientIdByIndex", {server.value, 0, output, 64}), "Empty server returned client ID");

	for (const std::string property : {"FollowRedirect", "Compression", "Verbose", "UseConnectionPool", "KeepAlive"})
		BoolProperty(ctx, "HttpRequest." + property, request.value);
	for (const auto& [property, value] : std::map<std::string, cell_t>{{"Timeout", 12}, {"MaxRedirects", 3}}) {
		Require(ctx.Call("HttpRequest." + property + ".set", {request.value, value}) &&
		        ctx.Call("HttpRequest." + property + ".get", {request.value}) == value, "Wrong HTTP " + property);
	}
	Require(ctx.Call("HttpRequest.SetBody", {request.value, ctx.String("plain body")}) &&
	        http.m_request->body == "plain body", "HTTP request lost its body");
	Require(ctx.Call("HttpRequest.SetBasicAuth", {request.value, ctx.String("user"), ctx.String("fixture")}) &&
	        http.m_request->authType == ix::HttpAuthType::Basic && http.m_request->authUsername == "user" &&
	        http.m_request->authPassword == "fixture", "Basic auth configuration failed");
	Require(ctx.Call("HttpRequest.SetBearerAuth", {request.value, ctx.String("test-token")}) &&
	        http.m_request->authType == ix::HttpAuthType::Bearer && http.m_request->authToken == "test-token",
	        "Bearer auth configuration failed");
	Require(ctx.Call("HttpRequest.ClearAuth", {request.value}) && http.m_request->authType == ix::HttpAuthType::None &&
	        http.m_request->authToken.empty() && http.m_request->authPassword.empty() && http.m_request->authUsername.empty(),
	        "Clearing auth left credentials on the request");
	Require(ctx.error.empty(), ctx.error);
}

void TestCallbackRegistration(TestHandles& handles, TestForwards& manager, TestSourceMod& core, TestShares& shares)
{
	NativeContext ctx;
	const auto url = ctx.String("ws://127.0.0.1");
	const OwnedHandle client(ctx.Call("WebSocket.WebSocket", {url, WebSocket_BINARY}));
	const OwnedHandle server(ctx.Call("WebSocketServer.WebSocketServer", {ctx.String("127.0.0.1"), 0, 0, 0}));
	auto& ws = handles.Client(client.value);
	auto& listener = handles.Server(server.value);
	Register(ctx, "WebSocket.SetMessageCallback", client.value, ws.pMessageForward, {Param_Cell, Param_Array, Param_Cell});
	Register(ctx, "WebSocket.SetOpenCallback", client.value, ws.pOpenForward, {Param_Cell});
	Register(ctx, "WebSocket.SetCloseCallback", client.value, ws.pCloseForward, {Param_Cell, Param_Cell, Param_String});
	Register(ctx, "WebSocket.SetErrorCallback", client.value, ws.pErrorForward, {Param_Cell, Param_String});
	Register(ctx, "WebSocketServer.SetMessageCallback", server.value, listener.pMessageForward,
	         {Param_Cell, Param_Cell, Param_String, Param_Cell, Param_String, Param_String});
	Register(ctx, "WebSocketServer.SetOpenCallback", server.value, listener.pOpenForward, {Param_Cell, Param_String, Param_String});
	Register(ctx, "WebSocketServer.SetCloseCallback", server.value, listener.pCloseForward,
	         {Param_Cell, Param_Cell, Param_String, Param_String, Param_String});
	Register(ctx, "WebSocketServer.SetErrorCallback", server.value, listener.pErrorForward, {Param_Cell, Param_String, Param_String, Param_String});
	Require(manager.owned.size() == 8, "Rebinding callbacks leaked forwards");

	ws.OnMessage(std::string("\0\xff", 2));
	ws.OnMessage("");
	ix::WebSocketErrorInfo error;
	error.reason = "connection closed";
	ws.OnError(error);
	struct LoopbackPeer : ix::ConnectionState {
		LoopbackPeer() {
			_remoteIp = "127.0.0.1";
			_remotePort = 18081;
		}
	};
	auto peer = std::make_shared<LoopbackPeer>();
	listener.OnOpen({}, peer);
	listener.OnError(error, peer);
	core.frame(true);
	Require(Calls(ws.pMessageForward) == std::vector<Arguments>{{client.value, std::vector<cell_t>{0, 255}, 2},
	        {client.value, std::vector<cell_t>{}, 0}}, "Incorrect binary callback payload");
	Require(Calls(ws.pErrorForward) == std::vector<Arguments>{{client.value, error.reason}}, "Wrong client error");
	Require(Calls(listener.pErrorForward) == std::vector<Arguments>{{server.value, error.reason,
	        std::string("127.0.0.1:18081"), peer->getId()}} && listener.m_connectionHeaders.empty(),
	        "Server error lost its sender or retained handshake metadata");

	Require(!ctx.Call("WebSocket.WriteBinary", {client.value, ctx.String("abc"), 3}), "Disconnected socket wrote bytes");
	for (const auto mode : {WebSocket_STRING, WebSocket_JSON}) {
		const OwnedHandle receiver(ctx.Call("WebSocket.WebSocket", {url, mode}));
		auto& socket = handles.Client(receiver.value);
		Register(ctx, "WebSocket.SetMessageCallback", receiver.value, socket.pMessageForward,
		         {Param_Cell, mode == WebSocket_STRING ? Param_String : Param_Cell, Param_Cell});
		socket.OnMessage("document");
		core.frame(true);
		if (mode == WebSocket_STRING)
			Require(Calls(socket.pMessageForward) == std::vector<Arguments>{{receiver.value, std::string("document"), 9}},
			        "Text mode failed without JSON");
		else
			Require(Calls(socket.pMessageForward).empty() && core.lastError.find("require sm-ext-json") != std::string::npos,
			        "Missing JSON provider was not reported");
	}
	Require(shares.requestedVersions == std::vector<unsigned int>{4, 3}, "Unexpected JSON interface negotiation");
	const OwnedHandle http(ctx.Call("HttpRequest.HttpRequest", {ctx.String("http://127.0.0.1")}));
	for (const std::string method : {"HttpRequest.SetJsonBody", "HttpRequest.PostJson", "HttpRequest.PutJson", "HttpRequest.PatchJson"}) {
		ctx.error.clear();
		Require(!ctx.Call(method, {http.value, 1, NativeContext::callbackId, 12}) &&
		        ctx.error.find("require sm-ext-json") != std::string::npos, method + " accepted missing provider");
	}
	ctx.error.clear();
	Require(!ctx.Call("WebSocket.WriteJSON", {client.value, 1, 0}) && ctx.error.find("require sm-ext-json") != std::string::npos,
	        "WriteJSON accepted missing provider");
}

void TestHttpDelivery(TestHandles& handles, const std::string& url, const std::string& operation)
{
	NativeContext ctx;
	// The extension releases the request after delivering the response callback.
	const auto request = ctx.Call("HttpRequest.HttpRequest", {ctx.String(url)});
	Require(request != 0, "Could not create request");
	auto& http = handles.Request(request);
	Require(ctx.Call("HttpRequest.Compression.set", {request, 0}), "Could not disable compression");
	Require(ctx.Call("HttpRequest.AddHeader", {request, ctx.String("X-Game"), ctx.String("l4d2")}), "Request header failed");
	std::string method = operation == "GET" ? "Get" : "Delete";
	if (operation == "FORM") {
		method = "PostForm";
		for (const auto& [key, value] : std::map<std::string, std::string>{{"mode", "coop & versus"}, {"map name", "c1m1"}})
			Require(ctx.Call("HttpRequest.AppendFormParam", {request, ctx.String(key), ctx.String(value)}), "Could not set form field");
	}
	const auto send = "HttpRequest." + method;
	Require(!ctx.Call(send, {request, 0, 41}) && ctx.error.find("response forward") != std::string::npos,
	        "Request accepted an invalid response callback");
	ctx.error.clear();
	Require(ctx.Call(send, {request, NativeContext::callbackId, 41}), send + " did not queue request");
	bool delivered = false;
	auto* forward = static_cast<RecordingForward*>(http.pResponseForward);
	Require(forward->signature == std::vector<ParamType>{Param_Cell, Param_String, Param_Cell, Param_Cell, Param_Cell},
	        "Wrong HTTP callback signature");
	forward->onExecute = [&](const Arguments& args) {
		Require(args == Arguments{request, std::string("received"), 200, 9, 41}, "HTTP response arguments changed");
		const auto key = ctx.String("X-Result");
		const auto out = ctx.String("");
		Require(ctx.Call("HttpRequest.HasResponseHeader", {request, key}) &&
		        ctx.Call("HttpRequest.GetResponseHeader", {request, key, out, 32}) && ctx.At(out) == "ok",
		        "Response header unavailable inside callback");
		Require(!ctx.Call("HttpRequest.GetResponseHeader", {request, ctx.String("X-Absent"), out, 32}) &&
		        ctx.At(out).empty(), "Missing header left stale data");
		delivered = true;
	};
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!delivered && std::chrono::steady_clock::now() < deadline) {
		g_TaskQueue.CompleteFrame(10);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	Require(delivered && handles.released == std::vector<Handle_t>{static_cast<Handle_t>(request)}, "HTTP request did not complete");
	Require(!ctx.Call("HttpRequest.Timeout.get", {request}) && ctx.error.find("Invalid httpClient handle") != std::string::npos,
	        "Request handle remained valid after the callback");
}
