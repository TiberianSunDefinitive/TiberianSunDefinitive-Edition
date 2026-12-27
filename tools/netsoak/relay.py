# Loopback UDP relay that drops, delays, jitters and reorders the datagrams of a soak run.
#
# Every game instance listens on its own port (game_base + i) and is told that each other instance is at a
# relay port instead: instance i reaches instance j by sending to relay port listen_base + i * 16 + j. The
# relay forwards the datagram to instance j's game port from the relay port instance j has for instance i
# (listen_base + j * 16 + i), so instance j sees it arrive from the address it recorded for instance i.
#
# Usage: py -I relay.py --peers 3 --listen-base 41000 --game-base 42000 --loss 20 --delay 20 --jitter 30
#                       --reorder 10 --seed 1 [--blackout 40,3] [--cut 0-1,60,8] [--cut 0to1,60,8] [--duration 1800]
#                       [--stats relay_stats.json]
#        py -I relay.py --selftest
# Stop it with Ctrl+C or --duration; it then writes the per-pair counts as JSON to --stats. The harness ends it
# with a forced stop that no handler sees, so the counts are also written to --stats about once a second.

import argparse
import heapq
import json
import os
import random
import select
import socket
import sys
import threading
import time

HOST = "127.0.0.1"
SPAN = 16


def relay_port(listen_base, src, dst):
    return listen_base + src * SPAN + dst


class Impairment:
    """Decides what happens to each datagram. Percentages are 0 to 100; times are milliseconds."""

    def __init__(self, loss=0.0, delay=0.0, jitter=0.0, reorder=0.0, seed=1, blackout=None, cuts=None):
        self.loss = loss
        self.delay = delay
        self.jitter = jitter
        self.reorder = reorder
        self.blackout = blackout  # (start seconds, length seconds) after the first datagram, or None
        # Dead routes: (i, j, start seconds, length seconds or None for good, both directions) after the first datagram.
        # Inside the window what i sends to j is dropped, and with `both` what j sends to i; every other pair is untouched.
        self.cuts = list(cuts or [])
        self.rng = random.Random(seed)
        self.started = None

    def decide(self, now, src=None, dst=None):
        """Returns None to drop the datagram, or the time (seconds) at which to send it."""
        if self.started is None:
            self.started = now
        if src is not None and dst is not None:
            for i, j, start, length, both in self.cuts:
                if (i, j) == (src, dst) or (both and (j, i) == (src, dst)):
                    begin = self.started + start
                    if now >= begin and (length is None or now < begin + length):
                        return None
        if self.blackout is not None:
            begin = self.started + self.blackout[0]
            if begin <= now < begin + self.blackout[1]:
                return None
        if self.rng.random() * 100.0 < self.loss:
            return None
        wait = self.delay + self.rng.random() * self.jitter
        if self.rng.random() * 100.0 < self.reorder:
            # Held back long enough that datagrams sent after it overtake it.
            wait += 2.0 * (self.delay + self.jitter) + 20.0
        return now + wait / 1000.0


class Relay:
    def __init__(self, peers, listen_base, game_base, impairment):
        self.peers = peers
        self.listen_base = listen_base
        self.game_base = game_base
        self.impairment = impairment
        self.sockets = {}
        self.by_socket = {}
        self.queue = []
        self.counter = 0
        self.stats = {}
        self.slowest = 0.0
        self.stop = threading.Event()
        for i in range(peers):
            for j in range(peers):
                if i == j:
                    continue
                s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                # On a busy computer the relay may not run for a moment; what comes meanwhile waits here.
                s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
                s.bind((HOST, relay_port(listen_base, i, j)))
                s.setblocking(False)
                self.sockets[(i, j)] = s
                self.by_socket[s] = (i, j)
                self.stats["%d>%d" % (i, j)] = {"received": 0, "dropped": 0, "sent": 0}

    def write_stats(self, path):
        # Written to a side file and moved over the real one, so a reader never sees half a file.
        side = path + ".tmp"
        try:
            with open(side, "w") as handle:
                # A pass takes 50 ms at the most while the relay gets its share of the processor.
                json.dump(dict(self.stats, slowest_pass_ms=round(1000 * self.slowest)), handle, indent=2)
            os.replace(side, path)
        except OSError:
            pass

    def close(self):
        for s in self.sockets.values():
            s.close()

    def run(self, duration=None, stats_path=None):
        end = None if duration is None else time.monotonic() + duration
        readable = list(self.sockets.values())
        next_stats = 0.0
        last_pass = time.monotonic()
        while not self.stop.is_set():
            now = time.monotonic()
            if end is not None and now >= end:
                break
            if stats_path and now >= next_stats:
                self.write_stats(stats_path)
                next_stats = now + 1.0
            timeout = 0.05
            if self.queue:
                timeout = max(0.0, min(timeout, self.queue[0][0] - now))
            ready, _, _ = select.select(readable, [], [], timeout)
            now = time.monotonic()
            self.slowest = max(self.slowest, now - last_pass)
            last_pass = now
            for s in ready:
                src, dst = self.by_socket[s]
                key = "%d>%d" % (src, dst)
                while True:
                    try:
                        data, _addr = s.recvfrom(4096)
                    except (BlockingIOError, ConnectionResetError):
                        break
                    self.stats[key]["received"] += 1
                    at = self.impairment.decide(now, src, dst)
                    if at is None:
                        self.stats[key]["dropped"] += 1
                        continue
                    self.counter += 1
                    heapq.heappush(self.queue, (at, self.counter, src, dst, data))
            while self.queue and self.queue[0][0] <= now:
                _at, _n, src, dst, data = heapq.heappop(self.queue)
                out = self.sockets[(dst, src)]
                try:
                    out.sendto(data, (HOST, self.game_base + dst))
                    self.stats["%d>%d" % (src, dst)]["sent"] += 1
                except OSError:
                    pass


def parse_cut(text):
    """'I-J,START[,LENGTH]' for both directions, 'ItoJ,START[,LENGTH]' for what I sends to J."""
    pair, *times = text.split(",")
    both = "to" not in pair
    i, j = pair.split("-" if both else "to")
    if not 1 <= len(times) <= 2:
        raise ValueError("--cut wants I-J,START[,LENGTH] or ItoJ,START[,LENGTH]")
    return (int(i), int(j), float(times[0]), float(times[1]) if len(times) > 1 else None, both)


def selftest():
    failures = []

    def check(ok, what):
        print("%-70s %s" % (what, "ok" if ok else "FAILED"))
        if not ok:
            failures.append(what)

    clean = Impairment(seed=3)
    check(all(clean.decide(t) == t for t in (0.0, 1.0, 2.5)), "no impairment sends at once and keeps everything")

    lossy = Impairment(loss=20, seed=4)
    dropped = sum(1 for n in range(10000) if lossy.decide(n * 0.001) is None)
    check(1700 < dropped < 2300, "20 percent loss drops about a fifth")

    delayed = Impairment(delay=50, jitter=30, seed=5)
    times = [delayed.decide(0.0) for _ in range(500)]
    check(all(0.05 <= t <= 0.081 for t in times), "delay and jitter keep each send within their bounds")

    reordering = Impairment(delay=20, jitter=10, reorder=15, seed=6)
    sends = [(reordering.decide(n * 0.01), n) for n in range(1000)]
    order = [n for _t, n in sorted(sends)]
    overtaken = sum(1 for k in range(1, len(order)) if order[k] < order[k - 1])
    check(overtaken > 30, "reordering lets later datagrams overtake earlier ones")

    gap = Impairment(blackout=(1.0, 2.0), seed=7)
    first = gap.decide(10.0)
    during = gap.decide(11.5)
    after = gap.decide(13.5)
    check(first is not None and during is None and after is not None, "a blackout drops everything for its length only")

    cutter = Impairment(seed=9, cuts=[parse_cut("0-1,1,2"), parse_cut("1-2,10")])
    cutter.decide(0.0, 0, 2)
    check(cutter.decide(0.5, 0, 1) is not None, "a cut pair still passes before its window")
    check(cutter.decide(1.5, 0, 1) is None and cutter.decide(1.5, 1, 0) is None, "a cut drops both directions of its pair")
    check(cutter.decide(1.5, 0, 2) is not None and cutter.decide(1.5, 2, 1) is not None, "other pairs pass during the cut")
    check(cutter.decide(3.5, 0, 1) is not None, "a cut with a length heals afterwards")
    check(cutter.decide(11.0, 1, 2) is None and cutter.decide(500.0, 2, 1) is None, "a cut without a length lasts for good")
    one_way = Impairment(seed=9, cuts=[parse_cut("1to2,1")])
    one_way.decide(0.0, 0, 2)
    check(one_way.decide(1.5, 1, 2) is None and one_way.decide(1.5, 2, 1) is not None, "a one-way cut drops one direction only")
    check(Impairment(seed=1, blackout=(1.0, 1.0)).decide(0.0, 0, 1) is not None, "default behaviour is unchanged")

    # A real loopback check of the addressing between three peers; the 0-1 route is cut, 0>2 and 2>1 still arrive.
    relay = Relay(3, 41600, 42600, Impairment(seed=8, cuts=[(0, 1, 0.0, None, True)]))
    thread = threading.Thread(target=relay.run, kwargs={"duration": 2.0})
    thread.start()
    game = {}
    for i in range(3):
        g = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        g.bind((HOST, 42600 + i))
        g.settimeout(1.0)
        game[i] = g
    game[0].sendto(b"hello", (HOST, relay_port(41600, 0, 2)))
    try:
        data, addr = game[2].recvfrom(100)
        check(data == b"hello" and addr[1] == relay_port(41600, 2, 0),
              "instance 2 receives instance 0's datagram from the relay port it has for instance 0")
    except socket.timeout:
        check(False, "instance 2 receives instance 0's datagram")
    game[2].sendto(b"two", (HOST, relay_port(41600, 2, 1)))
    game[1].settimeout(1.0)
    try:
        data, addr = game[1].recvfrom(100)
        check(data == b"two", "with the 0-1 route cut, 2>1 still arrives")
    except socket.timeout:
        check(False, "with the 0-1 route cut, 2>1 still arrives")
    game[0].sendto(b"x", (HOST, relay_port(41600, 0, 1)))
    game[1].settimeout(0.3)
    try:
        game[1].recvfrom(100)
        check(False, "with the 0-1 route cut, 0>1 is dropped")
    except socket.timeout:
        check(True, "with the 0-1 route cut, 0>1 is dropped")
    game[1].settimeout(0.2)
    try:
        game[1].recvfrom(100)
        check(False, "instance 1 is not sent a datagram meant for instance 2")
    except socket.timeout:
        check(True, "instance 1 is not sent a datagram meant for instance 2")
    relay.stop.set()
    thread.join()
    side = os.path.join(os.environ.get("TEMP", "."), "relay_selftest_stats.json")
    relay.write_stats(side)
    with open(side) as handle:
        check(json.load(handle)["0>2"]["sent"] == 1, "the stats file holds the counts")
    os.remove(side)
    check(relay.stats["0>2"]["received"] == 1 and relay.stats["0>2"]["sent"] == 1, "the relay counts what it forwarded")
    relay.close()
    for g in game.values():
        g.close()

    if failures:
        print("%d check(s) failed" % len(failures))
        return 1
    return 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--selftest", action="store_true")
    parser.add_argument("--peers", type=int, default=2)
    parser.add_argument("--listen-base", type=int, default=41000)
    parser.add_argument("--game-base", type=int, default=42000)
    parser.add_argument("--loss", type=float, default=0.0)
    parser.add_argument("--delay", type=float, default=0.0)
    parser.add_argument("--jitter", type=float, default=0.0)
    parser.add_argument("--reorder", type=float, default=0.0)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--blackout", default=None, help="start,length in seconds after the first datagram")
    parser.add_argument("--cut", action="append", default=[], help="I-J,START[,LENGTH]: drop both directions of that pair; ItoJ,...: only what I sends to J; repeatable")
    parser.add_argument("--duration", type=float, default=None)
    parser.add_argument("--stats", default=None)
    args = parser.parse_args()
    if args.selftest:
        return selftest()
    if not 2 <= args.peers <= SPAN:
        print("peers must be between 2 and %d" % SPAN)
        return 2
    blackout = None
    if args.blackout:
        start, length = args.blackout.split(",")
        blackout = (float(start), float(length))
    relay = Relay(args.peers, args.listen_base, args.game_base,
                  Impairment(args.loss, args.delay, args.jitter, args.reorder, args.seed, blackout,
                             [parse_cut(c) for c in args.cut]))
    try:
        relay.run(args.duration, args.stats)
    except KeyboardInterrupt:
        pass
    finally:
        relay.close()
        if args.stats:
            relay.write_stats(args.stats)
    return 0


if __name__ == "__main__":
    sys.exit(main())
