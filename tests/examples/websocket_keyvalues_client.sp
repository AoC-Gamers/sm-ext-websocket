#include <sourcemod>
#include <websocket>

#if defined _json_included
  #error The KeyValues consumer must compile without the JSON API.
#endif

WebSocket g_Client;
Handle g_Timeout;
int g_Sequence;

public void OnPluginStart()
{
  RegServerCmd("ws_test_keyvalues", StartTest);
}

Action StartTest(int args)
{
  if (g_Timeout != null)
    return Plugin_Handled;

  delete g_Client;
  g_Sequence = 41;
  g_Client = new WebSocket("ws://127.0.0.1:19827", WebSocket_STRING);
  g_Client.SetOpenCallback(SendRequest);
  g_Client.SetMessageCallback(CheckReply);
  g_Client.SetErrorCallback(OnError);
  g_Timeout = CreateTimer(10.0, OnTimeout);
  g_Client.Connect();
  return Plugin_Handled;
}

void SendRequest(WebSocket client)
{
  KeyValues request = new KeyValues("request");
  request.SetNum("sequence", g_Sequence);
  request.JumpToKey("player", true);
  request.SetString("name", "José Pérez");
  request.Rewind();
  char text[256];
  int size = request.ExportToString(text, sizeof(text));
  delete request;
  if (size <= 0 || !client.WriteString(text))
    SetFailState("Could not send KeyValues request %d", g_Sequence);
}

void CheckReply(WebSocket client, const char[] message, int size)
{
  KeyValues reply = new KeyValues("reply");
  char name[64];
  bool valid = size == strlen(message) + 1 && reply.ImportFromString(message)
            && reply.GetNum("sequence", -1) == g_Sequence + 1 && reply.JumpToKey("player");
  if (valid)
    reply.GetString("name", name, sizeof(name));
  delete reply;
  if (!valid || !StrEqual(name, "José Pérez"))
    SetFailState("Unexpected KeyValues response for sequence %d", g_Sequence);

  if (g_Sequence == 41)
  {
    g_Sequence = 82;
    SendRequest(client);
    return;
  }
  delete g_Timeout;
  PrintToServer("[websocket] KeyValues round trip passed (42, 83)");
  client.Disconnect();
}

void OnError(WebSocket client, const char[] reason)
{
  SetFailState("KeyValues connection failed: %s", reason);
}

Action OnTimeout(Handle timer)
{
  g_Timeout = null;
  SetFailState("Timed out waiting for KeyValues sequence %d", g_Sequence);
  return Plugin_Stop;
}
