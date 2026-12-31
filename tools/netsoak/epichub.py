# Epic's network and the invite servers on this PC, for matches between two games without Epic (docs/NETWORK_SOAK.md).
#
# The relay helper of each game loads tools\epicrelay\simulator in place of Epic's library, and that sends everything here
# by UDP. The hub passes it on to the other player and drops, delays, jitters and reorders it as relay.py does. The same
# port number answers WebSockets as the public servers do that carry the notes between a host and a guest. The hub also
# keeps the lobbies of the helper's lobby mode: datagrams of kind L carry a JSON request, answer or event, unimpaired.
#
# Usage: py -I epichub.py --port 43600 [--loss 5] [--delay 40] [--jitter 20] [--reorder 5] [--seed 1] [--blackout 40,3]
#                         [--cut 0-1,60,8] [--stats epichub_stats.json]
#        py -I epichub.py --selftest
# A player's number is that of the last two digits of its ID, less one. Times count from the first connection of two players.

import argparse
import base64
import email.utils
import hashlib
import heapq
import importlib.util
import json
import os
import select
import socket
import struct
import sys
import threading
import time

_spec = importlib.util.spec_from_file_location("relay", os.path.join(os.path.dirname(os.path.abspath(__file__)), "relay.py"))
relay = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(relay)

HOST = "127.0.0.1"
HEAD = 98  # Kind, sender, receiver, socket name and channel, as in epicsim.cpp.
WS_GUID = b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

# The values of EOS_EResult and EOS_ELobbyMemberStatus that lobbies need.
SUCCESS, INVALID_PARAMETERS, NOT_FOUND, NOT_OWNER, ALREADY_EXISTS, FULL, NO_PERMISSION = 0, 10, 18, 9000, 9002, 9004, 9005
JOINED, LEFT, DISCONNECTED, KICKED, CLOSED = 0, 1, 2, 3, 5
LOBBY_ANSWER = 60000  # An answer is one datagram, so a long list of lobbies ends here.


class NoteServer:
    """Takes and gives out notes as a Nostr server does. It keeps none: the game sends its own again."""

    def __init__(self, port):
        self.lock = threading.Lock()
        self.listeners = {}  # connection -> {subscription: filter}
        self.listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.listener.bind((HOST, port))
        self.listener.listen(64)
        self.notes = 0
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            try:
                link, _ = self.listener.accept()
            except OSError:
                return
            threading.Thread(target=self.serve, args=(link,), daemon=True).start()

    def close(self):
        self.listener.close()

    @staticmethod
    def exactly(link, size):
        data = b""
        while len(data) < size:
            more = link.recv(size - len(data))
            if not more:
                raise ConnectionError
            data += more
        return data

    @staticmethod
    def frame(link, text, kind=1):
        data = text if isinstance(text, bytes) else text.encode()
        head = bytes([0x80 | kind])
        head += bytes([len(data)]) if len(data) < 126 else b"\x7e" + struct.pack(">H", len(data)) if len(data) < 65536 else b"\x7f" + struct.pack(">Q", len(data))
        link.sendall(head + data)

    @staticmethod
    def wanted(note, asked):
        if "kinds" in asked and note.get("kind") not in asked["kinds"]:
            return False
        tags = [tag[1] for tag in note.get("tags", []) if len(tag) > 1 and tag[0] == "x"]
        return "#x" not in asked or any(tag in asked["#x"] for tag in tags)

    def serve(self, link):
        try:
            head = b""
            while b"\r\n\r\n" not in head:
                head += self.exactly(link, 1)
            keys = [line.split(b":", 1)[1].strip() for line in head.split(b"\r\n") if line.lower().startswith(b"sec-websocket-key:")]
            proof = base64.b64encode(hashlib.sha1(keys[0] + WS_GUID).digest()).decode()
            link.sendall(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\nDate: %s\r\n\r\n"
                          % (proof, email.utils.formatdate(usegmt=True))).encode())
            with self.lock:
                self.listeners[link] = {}
            text = b""
            while True:
                first, second = self.exactly(link, 2)
                size = second & 127
                if size == 126:
                    size = struct.unpack(">H", self.exactly(link, 2))[0]
                elif size == 127:
                    size = struct.unpack(">Q", self.exactly(link, 8))[0]
                mask = self.exactly(link, 4) if second & 128 else b"\0\0\0\0"
                data = bytes(byte ^ mask[at & 3] for at, byte in enumerate(self.exactly(link, size)))
                kind = first & 15
                if kind == 8:
                    return
                if kind == 9:
                    with self.lock:
                        self.frame(link, data, 10)
                elif kind < 3:
                    text += data
                    if first & 128:
                        self.message(link, json.loads(text))
                        text = b""
        except (OSError, ConnectionError, ValueError, IndexError):
            pass
        finally:
            with self.lock:
                self.listeners.pop(link, None)
            link.close()

    def message(self, link, words):
        with self.lock:
            if words[0] == "REQ":
                self.listeners[link][words[1]] = words[2]
                self.frame(link, json.dumps(["EOSE", words[1]]))
            elif words[0] == "CLOSE":
                self.listeners[link].pop(words[1], None)
            elif words[0] == "EVENT":
                self.notes += 1
                self.frame(link, json.dumps(["OK", words[1]["id"], True, ""]))
                for other, subscriptions in list(self.listeners.items()):
                    for name, asked in subscriptions.items():
                        if self.wanted(words[1], asked):
                            try:
                                self.frame(other, json.dumps(["EVENT", name, words[1]], separators=(",", ":")))
                            except OSError:
                                pass


class Hub:
    def __init__(self, port, impairment):
        self.notes = NoteServer(port)
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
        self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 1 << 22)
        self.socket.bind((HOST, port))
        self.socket.setblocking(False)
        if hasattr(socket, "SIO_UDP_CONNRESET"):
            self.socket.ioctl(socket.SIO_UDP_CONNRESET, False)
        self.impairment = impairment
        self.players = {}
        self.queue = []
        self.counter = 0
        self.stats = {"received": 0, "dropped": 0, "sent": 0, "largest": 0, "lobby": {}}
        self.lobbies = {}
        self.names = {}  # account -> display name
        self.countries = {}  # account -> country code
        self.accounts = set()  # players who signed in with an account
        self.presence = {}  # account -> {status, rich, records}
        self.seen = {}
        self.silence = 10.0  # A member whose helper says nothing for this long has left.
        self.created = 0
        self.stop = threading.Event()

    def close(self):
        self.socket.close()
        self.notes.close()

    def write_stats(self, path):
        with open(path + ".tmp", "w") as handle:
            json.dump(dict(self.stats, notes=self.notes.notes), handle, indent=2)
        try:
            os.replace(path + ".tmp", path)
        except OSError:
            pass

    @staticmethod
    def number(name):
        return int(name[-2:], 16) - 1

    def take(self, data, address, now):
        if len(data) < HEAD:
            return
        kind = data[:1]
        sender, receiver = data[1:33].decode("latin-1"), data[33:65].decode("latin-1")
        self.players[sender] = address
        self.seen[sender] = now
        if kind == b"L":
            self.lobby(sender, json.loads(data[HEAD:]))
        if kind in (b"H", b"L"):
            return
        self.stats["received"] += 1
        self.stats["largest"] = max(self.stats["largest"], len(data) - HEAD)
        # Epic sees to it that the end of a connection arrives; the rest takes its chance.
        at = now if kind == b"C" else self.impairment.decide(now, self.number(sender), self.number(receiver))
        if at is None:
            self.stats["dropped"] += 1
            return
        self.counter += 1
        heapq.heappush(self.queue, (at, self.counter, receiver, data))

    def tell(self, player, words):
        data = json.dumps(words, ensure_ascii=False, separators=(",", ":")).encode()
        self.socket.sendto(b"L" + bytes(HEAD - 1) + data, self.players[player])

    @staticmethod
    def snapshot(lobby, bare=False):
        """A lobby as the wire carries it; a search result says who is in it, but nothing about them."""
        members = [{"id": name, "attributes": {} if bare else held} for name, held in lobby["members"].items()]
        return dict(lobby, members=members, banned=[])

    def news(self, lobby, to, event, **words):
        for name in to:
            self.tell(name, dict(words, event=event, lobby=self.snapshot(lobby)))

    def close_lobby(self, lobby):
        del self.lobbies[lobby["id"]]
        for name in lobby["members"]:
            self.news(lobby, [name], "status", user=name, status=CLOSED)

    def depart(self, lobby, member, status):
        # There is no host migration.
        if member == lobby["owner"]:
            self.close_lobby(lobby)
            return
        told = list(lobby["members"])
        del lobby["members"][member]
        self.news(lobby, told, "status", user=member, status=status)

    def expire(self, now):
        for lobby in list(self.lobbies.values()):
            for name in list(lobby["members"]):
                if lobby["id"] in self.lobbies and now - self.seen[name] > self.silence:
                    self.depart(lobby, name, DISCONNECTED)

    def found(self, words):
        where = words.get("where", {})
        for lobby in self.lobbies.values():
            if "lobby" in words:
                if lobby["id"] != words["lobby"]:
                    continue
            elif "target" in words:
                if words["target"] not in lobby["members"]:
                    continue
            elif lobby["permission"] != 0:
                continue
            values = dict(lobby["attributes"], bucket=lobby["bucket"])
            if len(lobby["members"]) < lobby["max"] and all(values.get(key) == value for key, value in where.items()):
                yield lobby

    def lobby(self, sender, words):
        op = words["op"]
        self.stats["lobby"][op] = self.stats["lobby"].get(op, 0) + 1

        def answer(result, **more):
            self.tell(sender, dict(more, id=words["id"], result=result))

        if op == "account":
            self.names[words["epic"]] = words["name"]
            if "country" in words:
                self.countries[words["epic"]] = words["country"]
            self.accounts.add(sender)
            answer(SUCCESS)
            return
        if op == "user":
            name = self.names.get(words["epic"])
            answer(NOT_FOUND) if name is None else answer(SUCCESS, name=name, country=self.countries.get(words["epic"], ""))
            return
        if op == "presence_set":
            epic = words["epic"]
            state = {"status": int(words["status"]), "rich": words.get("rich", ""), "records": dict(words.get("records", {}))}
            self.presence[epic] = state
            answer(SUCCESS)
            for other in list(self.accounts):
                if other != sender and other in self.players:
                    self.tell(other, {"event": "presence", "epic": epic, "presence": state})
            return
        if op == "presence_get":
            epic = words["epic"]
            state = self.presence.get(epic, {"status": 0, "rich": "", "records": {}})
            answer(SUCCESS, epic=epic, presence=state)
            return
        if op == "create":
            self.created += 1
            lobby = {"id": "sim%029x" % self.created, "owner": sender, "bucket": words["bucket"], "max": int(words["max"]),
                     "permission": int(words["permission"]), "invites": int(words["invites"]), "rejoin": int(words["rejoin"]),
                     "attributes": {}, "members": {sender: {}}, "banned": set()}
            self.lobbies[lobby["id"]] = lobby
            answer(SUCCESS, lobby=self.snapshot(lobby))
            self.news(lobby, [sender], "status", user=sender, status=JOINED)
            return
        if op == "search":
            listed, size = [], 100
            for lobby in self.found(words):
                entry = self.snapshot(lobby, bare=True)
                size += len(json.dumps(entry, ensure_ascii=False, separators=(",", ":")).encode()) + 1
                if size > LOBBY_ANSWER or len(listed) >= int(words["max"]):
                    break
                listed.append(entry)
            answer(SUCCESS, lobbies=listed)
            return

        lobby = self.lobbies.get(words["lobby"])
        if lobby is None:
            answer(NOT_FOUND)
        elif op == "join":
            if sender in lobby["members"]:
                answer(ALREADY_EXISTS)
            elif sender in lobby["banned"]:
                answer(NO_PERMISSION)
            elif len(lobby["members"]) >= lobby["max"]:
                answer(FULL)
            else:
                lobby["members"][sender] = {}
                answer(SUCCESS, lobby=self.snapshot(lobby))
                self.news(lobby, lobby["members"], "status", user=sender, status=JOINED)
        elif sender not in lobby["members"]:
            answer(NOT_FOUND)
        elif op == "leave":
            answer(SUCCESS)
            self.depart(lobby, sender, LEFT)
        elif op == "destroy":
            if sender != lobby["owner"]:
                answer(NOT_OWNER)
            else:
                answer(SUCCESS)
                self.close_lobby(lobby)
        elif op == "kick":
            target = words["target"]
            if sender != lobby["owner"]:
                answer(NOT_OWNER)
            elif target == sender:
                answer(INVALID_PARAMETERS)
            elif target not in lobby["members"]:
                answer(NOT_FOUND)
            else:
                answer(SUCCESS)
                if lobby["rejoin"]:
                    lobby["banned"].add(target)
                self.depart(lobby, target, KICKED)
        elif op == "update":
            settings = [key for key in ("bucket", "permission", "max", "invites") if key in words]
            of_lobby = bool(settings or words.get("set") or words.get("remove"))
            if of_lobby and sender != lobby["owner"]:
                answer(NOT_OWNER)
                return
            for key in settings:
                lobby[key] = words[key] if key == "bucket" else int(words[key])
            lobby["attributes"].update(words.get("set", {}))
            for key in words.get("remove", []):
                lobby["attributes"].pop(key, None)
            held = lobby["members"][sender]
            held.update(words.get("memberSet", {}))
            for key in words.get("memberRemove", []):
                held.pop(key, None)
            answer(SUCCESS)
            if of_lobby:
                self.news(lobby, lobby["members"], "update")
            if words.get("memberSet") or words.get("memberRemove"):
                self.news(lobby, lobby["members"], "member", user=sender)
        else:
            answer(INVALID_PARAMETERS)

    def run(self, duration=None, stats_path=None):
        end = None if duration is None else time.monotonic() + duration
        next_stats = 0.0
        while not self.stop.is_set():
            now = time.monotonic()
            if end is not None and now >= end:
                break
            if stats_path and now >= next_stats:
                self.write_stats(stats_path)
                next_stats = now + 1.0
            wait = max(0.0, min(0.05, self.queue[0][0] - now)) if self.queue else 0.05
            select.select([self.socket], [], [], wait)
            now = time.monotonic()
            while True:
                try:
                    data, address = self.socket.recvfrom(65536)
                except (BlockingIOError, ConnectionResetError):
                    break
                self.take(data, address, now)
            self.expire(now)
            while self.queue and self.queue[0][0] <= now:
                _at, _count, receiver, data = heapq.heappop(self.queue)
                if receiver in self.players:
                    self.socket.sendto(data, self.players[receiver])
                    self.stats["sent"] += 1


def selftest():
    failures = []

    def check(ok, what):
        print("%-70s %s" % (what, "ok" if ok else "FAILED"))
        if not ok:
            failures.append(what)

    names = ["0" * 30 + "01", "0" * 30 + "02"]
    hub = Hub(43690, relay.Impairment(seed=1, cuts=[relay.parse_cut("0to1,0.5")]))
    thread = threading.Thread(target=hub.run, daemon=True)
    thread.start()
    ends = []
    for name in names:
        end = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        end.settimeout(0.3)
        end.sendto(b"H" + name.encode() + bytes(65), (HOST, 43690))
        ends.append(end)
    time.sleep(0.1)

    def packet(kind, src, dst, text):
        return kind + names[src].encode() + names[dst].encode() + b"n" * 32 + b"\2" + text

    def arrives(src, dst, kind, text):
        ends[src].sendto(packet(kind, src, dst, text), (HOST, 43690))
        try:
            return ends[dst].recv(4096) == packet(kind, src, dst, text)
        except socket.timeout:
            return False

    check(arrives(0, 1, b"D", b"one") and arrives(1, 0, b"D", b"two"), "each player's datagrams reach the other")
    time.sleep(0.6)
    check(not arrives(0, 1, b"D", b"three") and arrives(1, 0, b"D", b"four"), "a cut stops one direction")
    check(arrives(0, 1, b"C", b""), "the end of a connection always arrives")

    def client():
        link = socket.create_connection((HOST, 43690))
        link.settimeout(1.0)
        link.sendall(b"GET / HTTP/1.1\r\nHost: x\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n")
        reply = b""
        while b"\r\n\r\n" not in reply:
            reply += link.recv(1)
        return link, reply

    def say(link, words):
        data = json.dumps(words).encode()
        mask = b"\1\2\3\4"
        size = bytes([0x80 | len(data)]) if len(data) < 126 else b"\xfe" + struct.pack(">H", len(data))
        link.sendall(b"\x81" + size + mask + bytes(byte ^ mask[at & 3] for at, byte in enumerate(data)))

    def hear(link):
        first, size = NoteServer.exactly(link, 2)
        if size == 126:
            size = struct.unpack(">H", NoteServer.exactly(link, 2))[0]
        return json.loads(NoteServer.exactly(link, size))

    guest, reply = client()
    check(b"s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" in reply, "the WebSocket handshake of RFC 6455")
    host, _ = client()
    say(host, ["REQ", "s", {"kinds": [20001], "#x": ["aa"], "limit": 64}])
    check(hear(host) == ["EOSE", "s"], "a subscription is answered")
    note = {"id": "1" * 64, "kind": 20001, "tags": [["x", "aa"]], "content": "c" * 300}
    say(guest, ["EVENT", dict(note, tags=[["x", "bb"]])])
    say(guest, ["EVENT", note])
    check(hear(guest)[0] == "OK" and hear(guest)[0] == "OK", "a note is taken")
    check(hear(host) == ["EVENT", "s", note], "a listener gets the notes it asked for and no others")
    lobby_selftest(hub, check)
    for link in (guest, host, *ends):
        link.close()
    hub.stop.set()
    thread.join()
    hub.close()
    if failures:
        print("%d check(s) failed" % len(failures))
    return 1 if failures else 0


def lobby_selftest(hub, check):
    names = ["0" * 30 + "%02x" % number for number in (3, 4, 5)]
    ends, events, asked = [], [[], [], []], [0]
    for name in names:
        end = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        end.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
        end.settimeout(0.3)
        ends.append(end)

    def send(who, kind, body=b""):
        ends[who].sendto(kind + names[who].encode() + bytes(65) + body, (HOST, 43690))

    def hear(who):
        try:
            words = json.loads(ends[who].recv(65536)[HEAD:])
        except socket.timeout:
            return None
        if "event" in words:
            events[who].append((words["event"], words.get("user"), words.get("status"), words["lobby"]))
        return words

    def ask(who, op, **words):
        asked[0] += 1
        send(who, b"L", json.dumps(dict(words, op=op, id=str(asked[0]))).encode())
        while True:
            answer = hear(who)
            if answer is None or answer.get("id") == str(asked[0]):
                return answer or {"result": None}

    def got(who, event, user=None, status=None):
        while hear(who):
            pass
        seen = any(found[:3] == (event, user, status) for found in events[who])
        events[who].clear()
        return seen

    def search():
        return ask(2, "search", max="200", where={"bucket": "OpenTS1"})["lobbies"]

    made = ask(0, "create", bucket="OpenTS1", max="2", permission="0", invites="0", rejoin="1")
    lobby = made["lobby"]["id"]
    check(made["result"] == SUCCESS and got(0, "status", names[0], JOINED), "a lobby is created")
    ask(0, "update", lobby=lobby, set={"GAME": "g" * 1000}, memberSet={"KEY": "a" * 128})
    listed = search()
    check(len(listed) == 1 and listed[0]["attributes"]["GAME"] == "g" * 1000 and listed[0]["owner"] == names[0],
          "a search finds it")
    joined = ask(1, "join", lobby=lobby)
    check(joined["result"] == SUCCESS and joined["lobby"]["members"][0]["attributes"]["KEY"] == "a" * 128
          and got(0, "status", names[1], JOINED), "a guest joins, and the owner hears of it")
    check(search() == [] and ask(2, "join", lobby=lobby)["result"] == FULL, "a full lobby is not listed and takes nobody")
    check(ask(1, "update", lobby=lobby, set={"GAME": "x"})["result"] == NOT_OWNER and ask(1, "kick", lobby=lobby, target=names[0])["result"]
          == NOT_OWNER and ask(1, "destroy", lobby=lobby)["result"] == NOT_OWNER, "only the owner changes it")
    got(1, "")
    ask(1, "update", lobby=lobby, memberSet={"KEY": "b" * 128})
    check(got(0, "member", names[1]) and got(1, "member", names[1]), "a member's news reaches everybody, himself too")
    ask(0, "update", lobby=lobby, max="3")
    check(got(1, "update") and len(search()) == 1, "the owner's news reaches the guest")
    ask(0, "kick", lobby=lobby, target=names[1])
    check(got(1, "status", names[1], KICKED) and got(0, "status", names[1], KICKED)
          and ask(1, "join", lobby=lobby)["result"] == NO_PERMISSION, "a kick reaches both, and he stays out")
    ask(2, "join", lobby=lobby)
    hub.silence = 1.0
    for _ in range(6):  # Only the guest goes on saying hello.
        send(2, b"H")
        time.sleep(0.3)
    check(got(2, "status", names[2], CLOSED) and not hub.lobbies, "a lobby whose owner is gone is closed")
    for who in (1, 2):
        send(who, b"H")
    check(hub.stats["lobby"]["search"] == 3, "the requests are counted")
    for end in ends:
        end.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--selftest", action="store_true")
    parser.add_argument("--port", type=int, default=43600)
    for name in ("loss", "delay", "jitter", "reorder"):
        parser.add_argument("--" + name, type=float, default=0.0)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--blackout", default=None, help="start,length in seconds")
    parser.add_argument("--cut", action="append", default=[], help="as relay.py takes it")
    parser.add_argument("--duration", type=float, default=None)
    parser.add_argument("--stats", default=None)
    args = parser.parse_args()
    if args.selftest:
        return selftest()
    blackout = tuple(float(part) for part in args.blackout.split(",")) if args.blackout else None
    hub = Hub(args.port, relay.Impairment(args.loss, args.delay, args.jitter, args.reorder, args.seed, blackout,
                                          [relay.parse_cut(cut) for cut in args.cut]))
    try:
        hub.run(args.duration, args.stats)
    except KeyboardInterrupt:
        pass
    finally:
        hub.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
