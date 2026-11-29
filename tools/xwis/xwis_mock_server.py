#!/usr/bin/env python3
"""A local stand-in for an XWIS style lobby service, for testing the game's XWIS client.

It binds 127.0.0.1 only and refuses any other address. It speaks plain IRC lines for the sign-in,
the channel list, chat and game channels, plus the two placeholder lines the client uses for game
options and game start (GAMEOPTIONS, GAMESTART). It is not the real service: the real wire forms
are listed in manual/content/systems/xwis-lobby.md under "Not confirmed". Accounts are made up here.

Run:     py -I tools/xwis/xwis_mock_server.py [--port 16667]
Selftest py -I tools/xwis/xwis_mock_server.py --selftest

Point the game at it with these keys in SUN.INI:
    [XWIS]
    ChatHost=127.0.0.1
    ChatPort=16667

Mock accounts: Player/player12, Bob/bobpw123, Cy/cypw1234. Sign in as "Taken" to see a nickname in use,
as "Banned" for a ban, any other nickname with a wrong password for a password refusal.
"""

import argparse
import socket
import socketserver
import sys
import threading

HOST = "127.0.0.1"
SERVER = "mock.xwis.local"
ACCOUNTS = {"player": "player12", "bob": "bobpw123", "cy": "cypw1234"}
LOBBIES = ["Lob_18_1", "Lob_18_2"]


class State:
    def __init__(self):
        self.lock = threading.Lock()
        self.clients = {}      # lower nick -> handler
        self.channels = {}     # name -> {"members": [nick...], "limit": int, "key": str, "options": str}
        self.next_game = 1000


class Handler(socketserver.StreamRequestHandler):
    def setup(self):
        super().setup()
        self.nick = None
        self.password = None
        self.signed_in = False
        self.joined = set()

    def send(self, line):
        try:
            self.wfile.write((line + "\r\n").encode("utf-8", "replace"))
            self.wfile.flush()
        except OSError:
            pass

    def numeric(self, code, text, target="*"):
        self.send(":%s %s %s :%s" % (SERVER, code, target, text))

    def handle(self):
        state = self.server.state
        try:
            for raw in self.rfile:
                line = raw.decode("utf-8", "replace").rstrip("\r\n")
                if not line:
                    continue
                if not self.dispatch(state, line):
                    break
        except OSError:
            pass
        finally:
            self.leave_all(state)
            if self.nick:
                with state.lock:
                    if state.clients.get(self.nick.lower()) is self:
                        del state.clients[self.nick.lower()]

    @staticmethod
    def split(line):
        trailing = None
        if " :" in line:
            line, trailing = line.split(" :", 1)
        parts = line.split()
        if trailing is not None:
            parts.append(trailing)
        return parts

    def dispatch(self, state, line):
        parts = self.split(line)
        if not parts:
            return True
        cmd = parts[0].upper()
        args = parts[1:]
        if cmd == "PASS" and args:
            self.password = args[0]
        elif cmd == "NICK" and args:
            self.nick = args[0]
        elif cmd == "USER":
            return self.register(state)
        elif cmd == "PING":
            self.send("PONG %s" % (args[0] if args else SERVER))
        elif cmd == "PONG":
            pass
        elif cmd == "QUIT":
            return False
        elif not self.signed_in:
            self.numeric("451", "You have not registered")
        elif cmd == "LIST":
            self.list_channels(state)
        elif cmd == "JOIN" and args:
            self.join(state, args[0], args[1] if len(args) > 1 else "")
        elif cmd == "PART" and args:
            self.part(state, args[0])
        elif cmd == "NAMES" and args:
            self.names(state, args[0])
        elif cmd == "MODE" and len(args) >= 3 and args[1] == "+l":
            with state.lock:
                channel = state.channels.get(args[0])
                if channel and channel["members"] and channel["members"][0] == self.nick:
                    channel["limit"] = int(args[2]) if args[2].isdigit() else 0
        elif cmd == "PRIVMSG" and len(args) >= 2:
            self.privmsg(state, args[0], args[1])
        elif cmd == "GAMEOPTIONS" and len(args) >= 2:
            with state.lock:
                channel = state.channels.get(args[0])
                if channel and channel["members"] and channel["members"][0] == self.nick:
                    channel["options"] = args[1]
        elif cmd == "GAMESTART" and args:
            self.game_start(state, args[0])
        return True

    def register(self, state):
        nick = self.nick or ""
        password = self.password or ""
        if not nick or len(nick) > 9:
            self.numeric("432", "Erroneous nickname", nick or "*")
            return False
        low = nick.lower()
        if low == "banned":
            self.numeric("465", "You are banned from this service", nick)
            return False
        with state.lock:
            taken = low == "taken" or low in state.clients
        if taken:
            self.numeric("433", "Nickname is already in use", nick)
            return False
        if ACCOUNTS.get(low) != password:
            self.numeric("464", "Password incorrect", nick)
            return False
        with state.lock:
            state.clients[low] = self
        self.signed_in = True
        self.numeric("001", "Welcome to the mock XWIS service", nick)
        return True

    def list_channels(self, state):
        with state.lock:
            rows = [(name, len(state.channels.get(name, {}).get("members", []))) for name in LOBBIES]
            topics = {name: "Lobby" for name in LOBBIES}
            for name, channel in state.channels.items():
                if name.lstrip("#") not in LOBBIES and channel["members"]:
                    rows.append((name, len(channel["members"])))
                    topics[name] = channel["options"]
        for name, count in rows:
            self.send(":%s 322 %s %s %d :%s" % (SERVER, self.nick, name, count, topics.get(name, "")))
        self.numeric("323", "End of list", self.nick)

    def channel_members(self, state, name):
        channel = state.channels.get(name)
        return list(channel["members"]) if channel else []

    def broadcast(self, state, name, line, skip=None):
        with state.lock:
            targets = [state.clients.get(n.lower()) for n in self.channel_members(state, name)]
        for target in targets:
            if target is not None and target is not skip:
                target.send(line)

    def join(self, state, name, key):
        with state.lock:
            channel = state.channels.setdefault(name, {"members": [], "limit": 0, "key": key, "options": ""})
            if self.nick in channel["members"]:
                return
            if channel["members"] and channel["key"] and channel["key"] != key:
                full = "475"
            elif channel["limit"] and len(channel["members"]) >= channel["limit"]:
                full = "471"
            else:
                full = None
            if full is None:
                channel["members"].append(self.nick)
                self.joined.add(name)
        if full:
            self.numeric(full, "Cannot join channel", name)
            return
        self.broadcast(state, name, ":%s!%s@127.0.0.1 JOIN %s" % (self.nick, self.nick, name))
        self.names(state, name)

    def names(self, state, name):
        with state.lock:
            members = self.channel_members(state, name)
        shown = ["@" + m if i == 0 else m for i, m in enumerate(members)]
        self.send(":%s 353 %s = %s :%s" % (SERVER, self.nick, name, " ".join(shown)))
        self.numeric("366", "End of names", self.nick)

    def part(self, state, name):
        self.broadcast(state, name, ":%s!%s@127.0.0.1 PART %s" % (self.nick, self.nick, name))
        with state.lock:
            channel = state.channels.get(name)
            if channel and self.nick in channel["members"]:
                channel["members"].remove(self.nick)
                if not channel["members"]:
                    del state.channels[name]
            self.joined.discard(name)

    def leave_all(self, state):
        for name in list(self.joined):
            self.part(state, name)

    def privmsg(self, state, target, text):
        line = ":%s!%s@127.0.0.1 PRIVMSG %s :%s" % (self.nick, self.nick, target, text)
        if target.startswith("#") or target in state.channels:
            self.broadcast(state, target, line, skip=self)
        else:
            with state.lock:
                other = state.clients.get(target.lower())
            if other:
                other.send(line)

    def game_start(self, state, name):
        with state.lock:
            channel = state.channels.get(name)
            if not channel or channel["members"][0] != self.nick or len(channel["members"]) < 2:
                return
            state.next_game += 1
            game = state.next_game
            players = ",".join("%s=127.0.0.1" % m for m in channel["members"])
        self.broadcast(state, name, ":%s GAMESTART %s %d :%s" % (SERVER, name, game, players))


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def make_server(port):
    server = Server((HOST, port), Handler)
    server.state = State()
    return server


def selftest():
    server = make_server(0)
    port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()

    def open_client(nick, password):
        sock = socket.create_connection((HOST, port), timeout=5)
        reader = sock.makefile("rb")
        sock.sendall(("PASS %s\r\nNICK %s\r\nUSER %s 0 * :%s\r\n" % (password, nick, nick, nick)).encode())
        return sock, reader

    def read_line(reader):
        return reader.readline().decode().rstrip("\r\n")

    failures = []

    def check(condition, what):
        print("%-60s %s" % (what, "ok" if condition else "FAILED"))
        if not condition:
            failures.append(what)

    for nick, password, code in (("Taken", "x", " 433 "), ("Banned", "x", " 465 "), ("Player", "wrongpw", " 464 ")):
        sock, reader = open_client(nick, password)
        check(code in read_line(reader), "%s refused with%s" % (nick, code))
        sock.close()

    a_sock, a = open_client("Player", "player12")
    check(" 001 " in read_line(a), "Player signs in")
    b_sock, b = open_client("Bob", "bobpw123")
    check(" 001 " in read_line(b), "Bob signs in")
    dup_sock, dup = open_client("Player", "player12")
    check(" 433 " in read_line(dup), "second Player sees nickname in use")
    dup_sock.close()

    a_sock.sendall(b"PING :t\r\n")
    check(read_line(a) == "PONG t", "PING answered")
    a_sock.sendall(b"LIST\r\n")
    rows = []
    while True:
        line = read_line(a)
        rows.append(line)
        if " 323 " in line:
            break
    check(any("Lob_18_1" in r for r in rows), "list shows the lobbies")

    a_sock.sendall(b"JOIN #game1 secret\r\nMODE #game1 +l 4\r\nGAMEOPTIONS #game1 :1,2,3\r\n")
    check("JOIN #game1" in read_line(a), "Player creates a game channel")
    read_line(a)
    read_line(a)
    b_sock.sendall(b"JOIN #game1 wrong\r\n")
    check(" 475 " in read_line(b), "wrong game password refused")
    b_sock.sendall(b"JOIN #game1 secret\r\n")
    check("JOIN #game1" in read_line(b), "Bob joins with the password")
    check("JOIN #game1" in read_line(a), "Player sees Bob join")
    b_sock.sendall(b"PRIVMSG #game1 :hello\r\n")
    check(read_line(a).endswith("PRIVMSG #game1 :hello"), "chat is relayed")
    a_sock.sendall(b"GAMESTART #game1\r\n")
    seen = ""
    for _ in range(6):
        line = read_line(b)
        if "GAMESTART" in line:
            seen = line
            break
    check("GAMESTART #game1" in seen and "Player=127.0.0.1,Bob=127.0.0.1" in seen, "game start hands out addresses")
    a_sock.sendall(b"QUIT :bye\r\n")
    b_sock.sendall(b"QUIT :bye\r\n")
    server.shutdown()
    print("ALL OK" if not failures else "FAILED")
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=16667)
    parser.add_argument("--host", default=HOST)
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args()
    if args.host != HOST:
        print("This mock binds %s only." % HOST)
        return 2
    if args.selftest:
        return selftest()
    server = make_server(args.port)
    print("Mock XWIS service on %s:%d (Ctrl+C stops it)" % (HOST, args.port))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
