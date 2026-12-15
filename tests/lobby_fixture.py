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
state = {"generation": 0}


def reset(scenario):
    playing = scenario in ("resume", "draw", "promotion", "lost_move", "reconnect", "gone", "returns")
    state.update(scenario=scenario, requests=[], game=playing, color="white",
                 generation=state["generation"] + 1, cancellations=0, status="started",
                 moves="" if scenario == "promotion" else "e2e4 e7e5 g1f3 b8c6",
                 offer="black" if scenario == "draw" else None,
                 clock=600000, increment=5000, rated=False, level=None)


def start_game(form, ai):
    color = form.get("color")
    if color not in ("black", "white"):
        color = "black"
    state.update(game=True, color=color, generation=state["generation"] + 1,
                 status="started", moves="e2e4" if color == "black" else "", offer=None,
                 clock=int(form["clock.limit"]) * 1000 if ai else int(form["time"]) * 60000,
                 increment=int(form["clock.increment" if ai else "increment"]) * 1000,
                 rated=form.get("rated") == "true", level=int(form["level"]) if ai else None)


def game_state():
    event = dict(type="gameState", moves=state["moves"], status=state["status"],
                 wtime=state["clock"], btime=state["clock"])
    if state["offer"]:
        event[state["offer"][0] + "draw"] = True
    if state["status"] == "resign":
        event["winner"] = "black" if state["color"] == "white" else "white"
    if state["status"] == "timeout":
        event["winner"] = state["color"]
    return event


reset("match")


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def handle(self):
        try:
            super().handle()
        except (ConnectionResetError, BrokenPipeError):
            pass  # The PSP closes its streams on cancellation or exit.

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
        expected = None if self.path == "/api/version" else "Bearer fixture_token"
        if self.headers.get("Authorization") != expected or not self.headers.get("User-Agent", "").startswith("PSP-LICHESS-TEST-BUILD/"):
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
                reset(scenario)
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
            if scenario == "list_error":
                self.json({"error": "Could not load your games"}, 503)
                return
            if scenario == "slow":
                time.sleep(28)  # Exceeds the old 25-second whole-request budget.
            with lock:
                white_turn = len(state["moves"].split()) % 2 == 0
                games = [{"gameId": "test0001", "color": state["color"],
                          "opponent": {"username": "FixtureOpponent"},
                          "isMyTurn": white_turn == (state["color"] == "white"),
                          "secondsLeft": state["clock"] // 1000,
                          "variant": {"key": "standard"}}] if state["game"] else []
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
                color, generation = state["color"], state["generation"]
                opponent = {"aiLevel": state["level"]} if state["level"] else {"name": "FixtureOpponent", "rating": 1512}
                user = {"name": "FixtureUser", "rating": 1497}
                promotion = state["scenario"] == "promotion"
                last = game_state()
                full = dict(type="gameFull", variant={"key": "fromPosition" if promotion else "standard"},
                            initialFen="7k/P7/8/8/8/8/8/K7 w - - 0 1" if promotion else "startpos",
                            white=user if color == "white" else opponent,
                            black=user if color == "black" else opponent,
                            clock={"initial": state["clock"], "increment": state["increment"]},
                            rated=state["rated"], state=last)
                drop = state["scenario"] == "reconnect"
                scenario = state["scenario"]
                if drop:
                    state["scenario"] = "resume"
            try:
                self.chunk(full)
                if scenario in ("gone", "returns"):
                    self.chunk(dict(type="opponentGone", gone=True, claimWinInSeconds=2))
                if drop:
                    self.end_stream()
                    return
                for tick in range(1200):
                    if scenario == "returns" and tick == 20:
                        self.chunk(dict(type="opponentGone", gone=False))
                    with lock:
                        changed = generation != state["generation"]
                        current = game_state()
                    if changed:
                        self.end_stream()
                        break
                    self.chunk(current if current != last else None)
                    last = current
                    if current["status"] != "started":
                        self.end_stream()
                        break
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
                start_game(form, ai=True)
                color = state["color"]
                if state["scenario"] == "lost_creation":
                    self.close_connection = True
                    return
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
                            start_game(form, ai=False)
                        self.end_stream()
                        return
                    time.sleep(0.15)
            except (OSError, ssl.SSLError):
                with lock:
                    state["cancellations"] += 1
        elif path.startswith("/api/board/game/test0001/move/"):
            move = path.rsplit("/", 1)[1]
            with lock:
                state.update(moves=(state["moves"] + " " + move).strip(), offer=None)
                if state["scenario"] == "lost_move":
                    self.close_connection = True
                    return
            self.json({"ok": True})
        elif path in ("/api/board/game/test0001/draw/yes", "/api/board/game/test0001/draw/no"):
            with lock:
                if path.endswith("/no"):
                    state["offer"] = None
                elif state["offer"] and state["offer"] != state["color"]:
                    state.update(game=False, status="draw", offer=None)
                else:
                    state["offer"] = state["color"]
            self.json({"ok": True})
        elif path in ("/api/board/game/test0001/claim-victory", "/api/board/game/test0001/claim-draw"):
            with lock:
                state.update(game=False, status="timeout" if path.endswith("victory") else "draw")
            self.json({"ok": True})
        elif path in ("/api/board/game/test0001/abort", "/api/board/game/test0001/resign"):
            with lock:
                state.update(game=False, status="aborted" if path.endswith("/abort") else "resign")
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
