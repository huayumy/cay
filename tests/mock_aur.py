#!/usr/bin/env python3
"""Tiny mock of the AUR RPC used by the test suite.

Usage: mock_aur.py <port>

The handler rejects requests without a cay User-Agent (like the real AUR's
Anubis protection does), and serves /rpc/ for both GET and POST.
"""
import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlparse

PKGS = {
    "yay": {
        "Name": "yay",
        "Version": "12.4.2-1",
        "Description": "Yet another \"yogurt\" > pacman wrapper (AUR 助手)",
        "NumVotes": 2649,
        "Popularity": 13.12392,
        "Maintainer": "jguer",
        "URL": "https://github.com/Jguer/yay",
        "PackageBase": "yay",
        "OutOfDate": None,
        "LastModified": 1793196922,
        "Depends": ["pacman>6.1", "git"],
    },
    "yay-bin": {
        "Name": "yay-bin",
        "Version": "12.4.2-1",
        "Description": "Binary release of yay",
        "NumVotes": 120,
        "Popularity": 1.5,
        "Maintainer": "jguer",
        "URL": "https://github.com/Jguer/yay",
        "PackageBase": "yay-bin",
        "OutOfDate": None,
        "LastModified": 1793000000,
        "Depends": [],
    },
    "mockpkg": {
        "Name": "mockpkg",
        "Version": "2.0-1",
        "Description": "Package used by the cay test suite",
        "NumVotes": 7,
        "Popularity": 0.25,
        "Maintainer": "tests",
        "URL": "https://example.invalid/mockpkg",
        "PackageBase": "mockpkg",
        "OutOfDate": None,
        "LastModified": 1790000000,
        "Depends": ["yay"],
    },
    "orphanpkg": {
        "Name": "orphanpkg",
        "Version": "1.0-1",
        "Description": "Orphaned package",
        "NumVotes": 0,
        "Popularity": 0.0,
        "Maintainer": None,
        "URL": None,
        "PackageBase": "orphanpkg",
        "OutOfDate": 1700000000,
        "LastModified": 1600000000,
        "Depends": [],
    },
}


def results(names):
    return [PKGS[n] for n in names if n in PKGS]


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send_json(self, payload, status=200):
        data = json.dumps(payload).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def send_html(self, body, status=200):
        data = body.encode()
        self.send_response(status)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def user_agent_ok(self):
        return self.headers.get("User-Agent", "").startswith("cay/")

    def handle_rpc(self, query):
        kind = query.get("type", [""])[0]
        if kind == "search":
            arg = query.get("arg", [""])[0]
            if arg == "__blocked__":
                return self.send_html("<html><title>Oh noes!</title></html>")
            if arg == "__empty__":
                return self.send_json({"resultcount": 0, "results": []})
            needle = arg.lower()
            found = [
                p
                for p in PKGS.values()
                if needle in p["Name"].lower()
                or needle in (p["Description"] or "").lower()
            ]
            return self.send_json({"resultcount": len(found), "results": found})
        if kind == "info":
            names = query.get("arg[]", []) or query.get("arg", [])
            found = results(names)
            return self.send_json({"resultcount": len(found), "results": found})
        return self.send_json({"resultcount": 0, "results": []})

    def do_GET(self):
        if not self.user_agent_ok():
            return self.send_html("<html>blocked: missing User-Agent</html>", 403)
        parsed = urlparse(self.path)
        if parsed.path != "/rpc/":
            return self.send_html("<html>not found</html>", 404)
        self.handle_rpc(parse_qs(parsed.query))

    def do_POST(self):
        if not self.user_agent_ok():
            return self.send_html("<html>blocked: missing User-Agent</html>", 403)
        if urlparse(self.path).path != "/rpc/":
            return self.send_html("<html>not found</html>", 404)
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length).decode()
        self.handle_rpc(parse_qs(body))


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    server = HTTPServer(("127.0.0.1", port), Handler)
    print(server.server_address[1], flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
