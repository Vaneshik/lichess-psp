"""Loopback HTTPS fixture for optional PSP/PPSSPP integration tests.

Only accepts the dummy token fixture_token and a marked test-build User-Agent.
No Lichess account or external network connection is used.
"""
import argparse
import json
import ssl
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

lock = threading.Lock()
state = {"scenario": "match", "requests": [], "game": False, "color": "black", "generation": 0, "cancellations": 0}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def json(self, data, status=200):
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def stream(self):
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson")
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()

    def chunk(self, value=None):
        body = b"\n" if value is None else json.dumps(value).encode() + b"\n"
        self.wfile.write(f"{len(body):x}\r\n".encode() + body + b"\r\n")
        self.wfile.flush()

    def end_stream(self):
        self.wfile.write(b"0\r\n\r\n")
        self.wfile.flush()

    def authenticated(self):
        if self.headers.get("Authorization") != "Bearer fixture_token" or not self.headers.get("User-Agent", "").startswith("PSP-LICHESS-TEST-BUILD/"):
            self.json({"error": "fixture requires dummy credentials and test build"}, 401)
            return False
        return True

    def record(self, path, form=None):
        with lock:
            state["requests"].append({"method": self.command, "path": path, "form": form})

    def do_GET(self):
        path = urlsplit(self.path).path
        if path == "/__state":
            with lock:
                snapshot = dict(state)
            self.json(snapshot)
            return
        if path == "/__control":
            scenario = parse_qs(urlsplit(self.path).query).get("scenario", ["match"])[0]
            with lock:
                state.update(scenario=scenario, requests=[], game=False, generation=state["generation"] + 1, cancellations=0)
            self.json({"ok": True})
            return
        if not self.authenticated():
            return
        self.record(path)
        if path == "/api/account":
            self.json({"id": "fixtureuser", "username": "FixtureUser"})
        elif path == "/api/version":
            with lock:
                scenario = state["scenario"]
            if scenario == "slow_test":
                time.sleep(12)
            self.json({"server": {"date": "2026-11-15T00:00:00Z", "commit": "fixture"}})
        elif path == "/api/account/playing":
            with lock:
                scenario = state["scenario"]
            if scenario == "slow":
                time.sleep(28)  # Exceeds the old 25-second whole-request budget.
            with lock:
                games = [{"gameId": "test0001", "color": state["color"], "opponent": {"username": "FixtureOpponent"}, "variant": {"key": "standard"}}] if state["game"] else []
            self.json({"nowPlaying": games})
        elif path == "/api/stream/event":
            self.stream()
            with lock:
                generation = state["generation"]
            try:
                for _ in range(1200):
                    with lock:
                        active, current, color = state["game"], state["generation"], state["color"]
                    if active and current > generation:
                        self.chunk({"type": "gameStart", "game": {"gameId": "test0001", "color": color, "opponent": {"username": "FixtureOpponent"}, "variant": {"key": "standard"}}})
                        generation = current
                    else:
                        self.chunk()
                    time.sleep(0.15)
            except (OSError, ssl.SSLError):
                pass
        elif path == "/api/board/game/stream/test0001":
            self.stream()
            with lock:
                color = state["color"]
            moves = "e2e4" if color == "black" else ""
            game_state = {"type": "gameState", "moves": moves, "status": "started", "wtime": 600000, "btime": 600000}
            try:
                self.chunk({"type": "gameFull", "variant": {"key": "standard"}, "initialFen": "startpos", "white": {"name": "FixtureOpponent" if color == "black" else "FixtureUser"}, "black": {"name": "FixtureUser" if color == "black" else "FixtureOpponent"}, "state": game_state})
                for _ in range(1200):
                    with lock:
                        active = state["game"]
                    if not active:
                        self.chunk(dict(game_state, status="aborted"))
                        self.end_stream()
                        break
                    self.chunk()
                    time.sleep(0.15)
            except (OSError, ssl.SSLError):
                pass
        else:
            self.json({"error": "fixture route missing"}, 404)

    def do_POST(self):
        if not self.authenticated():
            return
        path = urlsplit(self.path).path
        body = self.rfile.read(int(self.headers.get("Content-Length", "0"))).decode()
        form = {key: values[0] for key, values in parse_qs(body).items()}
        self.record(path, form)
        if path == "/api/challenge/ai":
            with lock:
                state.update(game=True, color=form.get("color") if form.get("color") in ("white", "black") else "black", generation=state["generation"] + 1)
                color = state["color"]
            self.json({"id": "test0001", "player": color}, 201)
        elif path == "/api/board/seek":
            with lock:
                scenario = state["scenario"]
            if scenario == "rate_limit":
                self.json({"error": "fixture rate limit"}, 429)
                return
            self.stream()
            try:
                for index in range(1200):
                    self.chunk()
                    if scenario == "match" and index == 4:
                        with lock:
                            state.update(game=True, color="black", generation=state["generation"] + 1)
                        self.end_stream()
                        return
                    time.sleep(0.15)
            except (OSError, ssl.SSLError):
                with lock:
                    state["cancellations"] += 1
        elif path in ("/api/board/game/test0001/abort", "/api/board/game/test0001/resign"):
            with lock:
                state["game"] = False
            self.json({"ok": True})
        else:
            self.json({"error": "fixture route missing"}, 404)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cert", required=True)
    parser.add_argument("--key", required=True)
    parser.add_argument("--port", type=int, default=19443)
    args = parser.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(args.cert, args.key)
    server.socket = context.wrap_socket(server.socket, server_side=True)
    print(f"Loopback fixture on https://127.0.0.1:{args.port}", flush=True)
    server.serve_forever()
