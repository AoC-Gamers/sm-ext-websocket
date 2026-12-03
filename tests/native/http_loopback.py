"""Verify the wire output of HttpRequest with the actual IXWebSocket client."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from queue import Queue
import subprocess
import sys
from threading import Thread
import unittest
from urllib.parse import parse_qs

CLIENT = sys.argv[1:]
del sys.argv[1:]


class Receiver(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def receive(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.send_response(200)
        self.send_header("X-Result", "ok")
        self.send_header("Content-Length", "8")
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(b"received")
        self.server.requests.put((self.command, self.path, self.headers, body))

    do_GET = do_DELETE = do_POST = do_PUT = do_PATCH = receive


class HttpTest(unittest.TestCase):
    def test_requests(self):
        with ThreadingHTTPServer(("127.0.0.1", 0), Receiver) as server:
            server.requests = Queue()
            worker = Thread(target=server.serve_forever)
            worker.start()
            try:
                url = f"http://127.0.0.1:{server.server_port}/games"
                operations = ("GET", "DELETE", "FORM") if "--http" in CLIENT else ("GET", "DELETE", "POST", "PUT", "PATCH", "FORM")
                for operation in operations:
                    with self.subTest(operation=operation):
                        self.check_request(server, url, operation)
            finally:
                server.shutdown()
                worker.join()

    def check_request(self, server, url, operation):
        with subprocess.Popen([*CLIENT, url, operation], stdin=subprocess.PIPE) as client:
            try:
                method, path, headers, body = server.requests.get(timeout=5)
            finally:
                client.communicate(input=b"\n", timeout=5)
            self.assertEqual(client.returncode, 0)
        self.assertEqual(path, "/games")
        self.assertEqual(headers["X-Game"], "l4d2")
        self.assertEqual(method, "POST" if operation == "FORM" else operation)
        if operation == "FORM":
            self.assertEqual(headers.get_content_type(), "application/x-www-form-urlencoded")
            self.assertEqual(parse_qs(body.decode()), {"mode": ["coop & versus"], "map name": ["c1m1"]})
        elif operation in ("GET", "DELETE"):
            self.assertEqual(body, b"")
        else:
            self.assertEqual(headers.get_content_type(), "application/json")
            self.assertEqual(body, b'{"players":3}')


if __name__ == "__main__":
    unittest.main()
