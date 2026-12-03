#include <sourcemod>
#include <websocket>

#if defined _json_included
  #error The KeyValues consumer must compile without the JSON API.
#endif

WebSocketServer g_Server;

public void OnPluginStart()
{
  // Keep the smoke test local to the server running this example.
  g_Server = new WebSocketServer("127.0.0.1", 19827);
  g_Server.MaxMessageBytes = 4096;
  g_Server.MaxPendingMessagesPerClient = 8;
  g_Server.SetMessageCallback(OnMessage);
  g_Server.Start();
}

void OnMessage(WebSocketServer server, WebSocket client, const char[] message, int wireSize,
               const char[] remoteAddr, const char[] remoteId)
{
  KeyValues request = new KeyValues("request");
  if (request.ImportFromString(message))
  {
    KeyValues reply = new KeyValues("reply");
    reply.SetNum("sequence", request.GetNum("sequence") + 1);
    if (request.JumpToKey("player"))
    {
      char name[64];
      request.GetString("name", name, sizeof(name));
      reply.JumpToKey("player", true);
      reply.SetString("name", name);
      reply.Rewind();
    }
    char text[256];
    if (reply.ExportToString(text, sizeof(text)) > 0)
      server.SendMessageToClient(remoteId, text);
    delete reply;
  }
  delete request;
}

public void OnPluginEnd()
{
  delete g_Server;
}
