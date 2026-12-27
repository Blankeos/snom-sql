"""Stands in for GitHub: says where the latest release is, and remembers what it was asked."""
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer


def github(answer):
    """`answer` is an address to lead to, or raw bytes to send as they are."""
    asked = []

    class Hand(BaseHTTPRequestHandler):
        def do_HEAD(self):
            asked.append((self.path, dict(self.headers)))
            if isinstance(answer, bytes):
                self.wfile.write(answer)
                self.close_connection = True
                return
            self.send_response(302)
            self.send_header("Location", answer)
            self.send_header("Content-Length", "0")
            self.end_headers()

        do_GET = do_HEAD

        def log_message(self, *_):
            pass

    server = HTTPServer(("127.0.0.1", 0), Hand)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return f"http://127.0.0.1:{server.server_port}", asked
