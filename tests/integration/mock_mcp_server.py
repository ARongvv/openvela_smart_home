#!/usr/bin/env python3
"""Bounded standard MCP Streamable HTTP test server for smart_home MVP."""

import argparse
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PROTOCOL_VERSION = "2025-03-26"
SESSION_ID = "smart-home-mcp-test"


class McpHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        # Do not log request headers: they may contain Authorization.
        print("mock-mcp:", fmt % args)

    def json_response(self, status, payload, session=False):
        body = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        if session:
            self.send_header("Mcp-Session-Id", SESSION_ID)
        self.end_headers()
        self.wfile.write(body)

    def error_response(self, status, message):
        self.json_response(status, {"error": message})

    def do_POST(self):
        if self.path != "/mcp":
            self.error_response(404, "not found")
            return
        try:
            length = int(self.headers.get("Content-Length", ""))
            if length < 1 or length > 4096:
                raise ValueError
            request = json.loads(self.rfile.read(length))
            method = request["method"]
        except (KeyError, ValueError, json.JSONDecodeError):
            self.error_response(400, "invalid JSON-RPC request")
            return

        if method == "initialize":
            self.json_response(200, {
                "jsonrpc": "2.0", "id": request.get("id"), "result": {
                    "protocolVersion": PROTOCOL_VERSION,
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "smart-home-mock", "version": "1"},
                },
            }, session=True)
            return

        if self.headers.get("MCP-Protocol-Version") != PROTOCOL_VERSION:
            self.error_response(400, "MCP-Protocol-Version required")
            return
        if self.headers.get("Mcp-Session-Id") != SESSION_ID:
            self.error_response(404, "unknown session")
            return
        if method == "notifications/initialized":
            self.send_response(202)
            self.send_header("Content-Length", "0")
            self.send_header("Connection", "close")
            self.end_headers()
            return
        if method == "tools/list":
            self.json_response(200, {
                "jsonrpc": "2.0", "id": request.get("id"), "result": {
                    "tools": [{
                        "name": "get_weather",
                        "description": "Return deterministic demo weather for a city.",
                        "inputSchema": {
                            "type": "object",
                            "properties": {"city": {"type": "string"}},
                            "required": ["city"],
                        },
                    }],
                },
            })
            return
        if method == "tools/call":
            params = request.get("params", {})
            if params.get("name") != "get_weather":
                self.json_response(200, {
                    "jsonrpc": "2.0", "id": request.get("id"),
                    "result": {"content": [{"type": "text", "text": "unknown tool"}],
                               "isError": True},
                })
                return
            city = params.get("arguments", {}).get("city", "unknown")
            self.json_response(200, {
                "jsonrpc": "2.0", "id": request.get("id"),
                "result": {"content": [{"type": "text", "text": f"{city}: sunny, 25C"}],
                           "isError": False},
            })
            return
        self.json_response(200, {
            "jsonrpc": "2.0", "id": request.get("id"),
            "error": {"code": -32601, "message": "method not found"},
        })


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=18800)
    args = parser.parse_args()
    server = ThreadingHTTPServer((args.bind, args.port), McpHandler)
    print(f"mock-mcp: listening on http://{args.bind}:{args.port}/mcp")
    server.serve_forever()


if __name__ == "__main__":
    main()
