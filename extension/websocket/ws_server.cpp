#include "ws_server.h"
#include "ws_client.h"

WebSocketServer::WebSocketServer(const std::string& host, int port, int addressFamily, int pingInterval) : m_webSocketServer(
	port,
	host,
	ix::SocketServer::kDefaultTcpBacklog,
	ix::SocketServer::kDefaultMaxConnections,
	ix::WebSocketServer::kDefaultHandShakeTimeoutSecs,
	addressFamily,
	pingInterval)
{
	m_webSocketServer.setOnConnectionCallback([this](std::weak_ptr<ix::WebSocket> socket, std::shared_ptr<ix::ConnectionState> state) {
		auto peer = std::make_shared<WsServerPeer>(socket, std::move(state));
		// IX owns the socket throughout registration. The callback must not create an ownership cycle.
		socket.lock()->setOnMessageCallback([this, peer](const ix::WebSocketMessagePtr& event) {
			OnPeerEvent(peer, *event);
		});
	});
}

void WebSocketServer::OnPeerEvent(const std::shared_ptr<WsServerPeer>& peer, const ix::WebSocketMessage& event)
{
	switch (event.type) {
		case ix::WebSocketMessageType::Open:
			OnOpen(event.openInfo, peer->state);
			break;
		case ix::WebSocketMessageType::Message:
			OnMessage(peer, event.str);
			break;
		case ix::WebSocketMessageType::Close:
			OnClose(event.closeInfo, peer->state);
			break;
		case ix::WebSocketMessageType::Error:
			OnError(event.errorInfo, peer->state);
			break;
		case ix::WebSocketMessageType::Ping:
		case ix::WebSocketMessageType::Pong:
		case ix::WebSocketMessageType::Fragment:
			break;
	}
}

WebSocketServer::~WebSocketServer()
{
	m_webSocketServer.stop();

	g_TaskQueue.CompleteForOwner(this);

	if (pMessageForward) forwards->ReleaseForward(pMessageForward);
	if (pOpenForward) forwards->ReleaseForward(pOpenForward);
	if (pCloseForward) forwards->ReleaseForward(pCloseForward);
	if (pErrorForward) forwards->ReleaseForward(pErrorForward);
}

void WebSocketServer::OnMessage(const std::shared_ptr<WsServerPeer>& peer, const std::string& message)
{
	auto client = peer->socket.lock();
	if (!client || client->getReadyState() != ix::ReadyState::Open)
		return;

	const auto byteLimit = static_cast<size_t>(maxMessageBytes.load());
	if (byteLimit && message.size() > byteLimit) {
		client->close(1009, "Message exceeds byte limit");
		return;
	}
	if (!pMessageForward || !pMessageForward->GetFunctionCount())
		return;

	// IX serializes reads for each peer. Only the game thread can finish an admitted task.
	const auto pendingLimit = static_cast<size_t>(maxPendingMessagesPerClient.load());
	if (pendingLimit && peer->pending.load() >= pendingLimit) {
		client->close(1008, "Too many pending messages");
		return;
	}
	g_TaskQueue.Push(std::make_unique<WsServerMessageTaskContext>(this, message, peer, std::move(client)));
}

void WebSocketServer::OnOpen(ix::WebSocketOpenInfo openInfo, std::shared_ptr<ix::ConnectionState> connectionState)
{
	if (!pOpenForward || !pOpenForward->GetFunctionCount())
	{
		return;
	}

	g_TaskQueue.Push(std::make_unique<WsServerOpenTaskContext>(this, openInfo, connectionState));
}

void WebSocketServer::OnClose(ix::WebSocketCloseInfo closeInfo, std::shared_ptr<ix::ConnectionState> connectionState)
{
	if (!pCloseForward || !pCloseForward->GetFunctionCount())
	{
		return;
	}

	g_TaskQueue.Push(std::make_unique<WsServerCloseTaskContext>(this, closeInfo, connectionState));
}

void WebSocketServer::OnError(ix::WebSocketErrorInfo errorInfo, std::shared_ptr<ix::ConnectionState> connectionState)
{
	if (!pErrorForward || !pErrorForward->GetFunctionCount())
	{
		return;
	}

	g_TaskQueue.Push(std::make_unique<WsServerErrorTaskContext>(this, errorInfo, connectionState));
}

void WebSocketServer::broadcastMessage(const std::string& message)
{
	m_webSocketServer.broadcast(message);
}

bool WebSocketServer::sendToClient(const std::string& clientId, const std::string& message)
{
	auto client = m_webSocketServer.getClientById(clientId);
	return client && client->send(message).success;
}

bool WebSocketServer::disconnectClient(const std::string& clientId)
{
	auto client = m_webSocketServer.getClientById(clientId);
	if (!client) return false;

	client->stop();

	return true;
}

std::vector<std::string> WebSocketServer::getClientIds()
{
	std::vector<std::string> clientIds;

	for (const auto& [websocket, connectionState] : m_webSocketServer.getClients()) {
		clientIds.push_back(connectionState->getId());
	}

	return clientIds;
}

bool WebSocketServer::getClientHeaders(const std::string& clientId, ix::WebSocketHttpHeaders& outHeaders)
{
	auto client = m_webSocketServer.getClientById(clientId);
	if (!client) return false;

	std::lock_guard<std::mutex> lock(m_headersMutex);
	auto it = m_connectionHeaders.find(clientId);
	if (it != m_connectionHeaders.end())
	{
		outHeaders = it->second;
		return true;
	}

	return false;
}

void WsServerMessageTaskContext::OnCompleted()
{
	HandleError err;
	HandleSecurity sec(nullptr, myself->GetIdentity());

	WebSocketClient* pWebSocketClient = new WebSocketClient(m_client);

	pWebSocketClient->m_websocket_handle = handlesys->CreateHandleEx(g_htWsClient, pWebSocketClient, &sec, nullptr, &err);
	const Handle_t clientHandle = pWebSocketClient->m_websocket_handle;
	if (!clientHandle) {
		delete pWebSocketClient;
		return;
	}

	{
		std::lock_guard<std::mutex> lock(m_server->m_headersMutex);
		auto it = m_server->m_connectionHeaders.find(m_peer->state->getId());
		if (it != m_server->m_connectionHeaders.end()) {
			pWebSocketClient->m_headers = it->second;
		}
	}

	std::string remoteAddress = WebSocketServer::GetRemoteAddress(m_peer->state);
	m_server->pMessageForward->PushCell(m_server->m_webSocketServer_handle);
	m_server->pMessageForward->PushCell(clientHandle);
	m_server->pMessageForward->PushString(m_message.c_str());
	m_server->pMessageForward->PushCell(m_message.length() + 1);
	m_server->pMessageForward->PushString(remoteAddress.c_str());
	m_server->pMessageForward->PushString(m_peer->state->getId().c_str());
	m_server->pMessageForward->Execute(nullptr);

	handlesys->FreeHandle(clientHandle, nullptr);
}

void WsServerOpenTaskContext::OnCompleted()
{
	{
		std::lock_guard<std::mutex> lock(m_server->m_headersMutex);
		m_server->m_connectionHeaders[m_connectionState->getId()] = m_openInfo.headers;
	}

	std::string remoteAddress = WebSocketServer::GetRemoteAddress(m_connectionState);
	m_server->pOpenForward->PushCell(m_server->m_webSocketServer_handle);
	m_server->pOpenForward->PushString(remoteAddress.c_str());
	m_server->pOpenForward->PushString(m_connectionState->getId().c_str());
	m_server->pOpenForward->Execute(nullptr);
}

void WsServerCloseTaskContext::OnCompleted()
{
	{
		std::lock_guard<std::mutex> lock(m_server->m_headersMutex);
		m_server->m_connectionHeaders.erase(m_connectionState->getId());
	}

	std::string remoteAddress = WebSocketServer::GetRemoteAddress(m_connectionState);
	m_server->pCloseForward->PushCell(m_server->m_webSocketServer_handle);
	m_server->pCloseForward->PushCell(m_closeInfo.code);
	m_server->pCloseForward->PushString(m_closeInfo.reason.c_str());
	m_server->pCloseForward->PushString(remoteAddress.c_str());
	m_server->pCloseForward->PushString(m_connectionState->getId().c_str());
	m_server->pCloseForward->Execute(nullptr);
}

void WsServerErrorTaskContext::OnCompleted()
{
	{
		std::lock_guard<std::mutex> lock(m_server->m_headersMutex);
		auto it = m_server->m_connectionHeaders.find(m_connectionState->getId());
		if (it != m_server->m_connectionHeaders.end()) {
			m_server->m_connectionHeaders.erase(it);
		}
	}

	std::string remoteAddress = WebSocketServer::GetRemoteAddress(m_connectionState);
	m_server->pErrorForward->PushCell(m_server->m_webSocketServer_handle);
	m_server->pErrorForward->PushString(m_errorInfo.reason.c_str());
	m_server->pErrorForward->PushString(remoteAddress.c_str());
	m_server->pErrorForward->PushString(m_connectionState->getId().c_str());
	m_server->pErrorForward->Execute(nullptr);
}