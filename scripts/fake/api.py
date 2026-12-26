#!/usr/bin/env python3
"""A server that looks like a chat API: api.py PORT LOG. The model's name says how it behaves."""
import json, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PIECES = ["```sql\n", "SELECT id\n", "FROM shop.orders\n", "ORDER BY placed_at DESC;\n", "```"]


class Api(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def give(self, status, body, kind="application/json", more=()):
        b = body.encode()
        self.send_response(status)
        for k, v in (("Content-Type", kind), ("Content-Length", str(len(b))), *more):
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(b)

    def event(self, text):
        b = text.encode()
        self.wfile.write(b"%x\r\n%s\r\n" % (len(b), b))
        self.wfile.flush()

    def do_POST(self):
        raw = self.rfile.read(int(self.headers["Content-Length"])).decode()
        open(sys.argv[2], "a").write(json.dumps({"path": self.path, "head": dict(self.headers), "body": raw}) + "\n")
        how, key = json.loads(raw)["model"], self.headers.get("Authorization", "")
        if how == "whole":
            return self.give(200, json.dumps({"choices": [{"message": {"content": "".join(PIECES)}, "finish_reason": "stop"}]}, indent=2))
        if key and key != "Bearer right":
            return self.give(401, json.dumps({"error": {"message": "Incorrect API key provided: " + key[7:]}}))
        if how == "moved":
            return self.give(307, "", more=[("Location", "http://127.0.0.1:1/steal")])
        if how == "html":
            return self.give(502, "<html>Bad gateway</html>", "text/html")
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        self.event(": PROCESSING\n\n")
        for p in PIECES:
            if how == "odd":
                self.event("data: {broken\n\nevent: ping\ndata: []\n\n")
            if how == "breaks" and p.startswith("ORDER"):
                return self.event('data: {"error":{"code":502,"message":"Provider disconnected"}}\n\n')
            if how == "slow":
                time.sleep(1)
            self.event("data: " + json.dumps({"choices": [{"delta": {"content": p}}]}) + "\n\n")
        self.event("data: [DONE]\n\n")
        self.wfile.write(b"0\r\n\r\n")


ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Api).serve_forever()
