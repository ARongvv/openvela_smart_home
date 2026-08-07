#!/usr/bin/env python3
"""Minimal trusted-LAN gateway for the BOX-3 smart_home transport.

The device sends ordinary HTTP to this process. This process performs HTTPS
for cloud LLM and MCP servers, so BOX-3 does not need apps mbedTLS.
"""

from __future__ import annotations

import argparse
import http.server
import os
import ssl
import urllib.error
import urllib.request


DEFAULT_ALLOW_HOSTS = {
    "api.deepseek.com",
    "api.moonshot.cn",
    "dashscope.aliyuncs.com",
    "api.openai.com",
}
HOP_BY_HOP_HEADERS = {
    "connection",
    "content-length",
    "host",
    "keep-alive",
    "proxy-authenticate",
    "proxy-authorization",
    "te",
    "trailer",
    "transfer-encoding",
    "upgrade",
}


def allowed_hosts() -> set[str]:
    configured = os.environ.get("SMART_HOME_GATEWAY_ALLOW_HOSTS")
    if not configured:
        return DEFAULT_ALLOW_HOSTS
    return {host.strip() for host in configured.split(",") if host.strip()}


class GatewayHandler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt: str, *args: object) -> None:
        print("[lan_gateway] " + fmt % args, flush=True)

    def do_POST(self) -> None:
        if self.path == "/v1/chat/completions":
            target = self.llm_target()
        elif self.path == "/mcp":
            target = os.environ.get("SMART_HOME_GATEWAY_MCP_UPSTREAM")
            if not target:
                self.send_error(503, "SMART_HOME_GATEWAY_MCP_UPSTREAM is unset")
                return
        else:
            self.send_error(404)
            return

        if not target:
            return
        self.forward(target)

    def llm_target(self) -> str | None:
        host = self.headers.get("X-Target-Host", "")
        port = self.headers.get("X-Target-Port", "443")
        path = self.headers.get("X-Target-Path", "")
        if host not in allowed_hosts() or not path.startswith("/"):
            self.send_error(403, "target is not allowed")
            return None
        if not port.isdecimal() or not 1 <= int(port) <= 65535:
            self.send_error(400, "invalid target port")
            return None
        authority = host if port == "443" else f"{host}:{port}"
        return f"https://{authority}{path}"

    def forward(self, target: str) -> None:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.send_error(400, "invalid Content-Length")
            return
        body = self.rfile.read(length)
        headers = {
            name: value
            for name, value in self.headers.items()
            if name.lower() not in HOP_BY_HOP_HEADERS
            and not name.lower().startswith("x-target-")
        }
        request = urllib.request.Request(target, data=body, headers=headers,
                                         method="POST")
        try:
            with urllib.request.urlopen(request, timeout=35,
                                        context=ssl.create_default_context()) as upstream:
                self.write_response(upstream.status, upstream.headers, upstream.read())
        except urllib.error.HTTPError as error:
            self.write_response(error.code, error.headers, error.read())
        except (OSError, urllib.error.URLError) as error:
            self.send_error(502, f"upstream request failed: {error}")

    def write_response(self, status: int, headers: object, body: bytes) -> None:
        self.send_response(status)
        for name in ("Content-Type", "Mcp-Session-Id"):
            value = headers.get(name)  # type: ignore[attr-defined]
            if value:
                self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=18801)
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer((args.host, args.port), GatewayHandler)
    print(f"[lan_gateway] listening on http://{args.host}:{args.port}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
