// SourceMod callbacks are unused by this transport test.
#include "http/http_request.h"
#include <iostream>

IExtension* myself = nullptr;
IForwardManager* forwards = nullptr;
IHandleSys* handlesys = nullptr;
TaskQueue g_TaskQueue;

int main(int argc, char** argv)
{
	if (argc != 3)
		return 2;
	HttpRequest request(argv[1]);
	request.SetCompression(false);
	request.SetTimeout(4);
	request.SetMaxRedirects(2);
	request.SetFollowRedirect(false);
	request.SetKeepAlive(false);
	request.AddHeader("X-Game", "l4d2");

	const std::string operation(argv[2]);
	bool queued;
	if (operation == "FORM") {
		request.AppendFormParam("mode", "old");
		request.AppendFormParam("mode", "coop & versus");
		request.AppendFormParam("map name", "c1m1");
		queued = request.PostForm(0);
	} else if (operation == "DELETE" || operation == "GET") {
		queued = request.Send(argv[2], 0);
	} else {
		queued = request.SendJson(argv[2], R"({"players":3})", 0);
	}
	if (!queued)
		return 1;
	// Keep the request alive until the loopback server has received its body.
	std::cin.get();
	return 0;
}
