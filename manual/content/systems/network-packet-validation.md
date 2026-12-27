---
title: Network packet validation
summary: Rejects malformed or misattributed multiplayer traffic before it changes synchronized state.
category: multiplayer-networking
keys: []
---

Private packets must fit the receiving buffers and pass their checksum, header,
packet-code, and payload-length checks. The complete event stream then decodes
before any event enters the simulation queue. Its leading `FRAMEINFO`, or sole
`FRAMESYNC`, supplies the frame and the identity already assigned to that
connection; compact events inherit that identity. A packet that holds an order
no machine may send is dropped whole, and so is one whose sender says it is more
than 250 frames ahead of this machine.

When a match starts or a saved game resumes, each machine's `FRAMESYNC` carries a
check value. It covers

- the game's version, and whether it is a 32-bit or 64-bit build;
- the rules, art and AI files, the game mode and the
  [theater control file](/formats/theater-control/);
- the map or, when a saved game is resumed, that game's checksum;
- the options `AlliesAllowed`, `BuildOffAlly` and `AutoSurrender`,
  [friendly fire](/systems/friendly-fire/) and
  [shared credits](/systems/team-credits/).

A machine whose value differs ends the match, with a message that the other
players have a different version of the game or of the saved game; a version
whose packets no longer decode is reported as not responding instead. Machines on
different versions, or a 32-bit and a 64-bit build of one version, therefore never
play together, whether the match was arranged in the network lobby or started from
a [launch file](/formats/spawn-ini/). Once the match runs, a value that differs is
only logged.

In a match started from a room on the local network every datagram also carries a
seal, made with a key that only its sender and its receiver hold. The lobby hands
the keys to the match it starts, and they are written to no file. A datagram
without a valid seal is dropped, and so is one received before. Matches from
CnCNet, from another launcher or from the
[classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) carry no
seal.

When a launch file starts a match without a tunnel, the debug log says whether its
datagrams carry a seal. It also counts the datagrams that were dropped:
`udp-seen-before` stands for one received before, `udp-bad-seal` for one without a
valid seal. The network itself makes copies, so an ordinary match may show the
first. It may show the second as well: for datagrams that no player of this match
made, such as a classic lobby's questions on the same port or a late datagram of an
earlier match, and for a copy that came from a player's other network card.

In a match played through a tunnel only datagrams from the tunnel's own address
and port count. A packet that is too far ahead of the next one due is neither
stored nor acknowledged, so its sender sends it again. At most 4,096 datagrams
wait to be read; the log counts any more as `udp-queue-full`. A receipt counts
only when it comes from the machine the message went to.

Frame arithmetic, collection indexes, animation selectors, production and
superweapon selectors, unit mission numbers, game speed, and the legacy latency
selector are checked before use. A production order names an existing vehicle,
infantry, aircraft, or structure type. A superweapon strike names one of the
sender's superweapons. A mission order carries a defined mission or none, but
never the missile mission. A placement order that names a cell names a structure
and a cell on the map, and a wall is sold only by the house that owns it. A
mission order, a rally point or a superweapon strike that names a cell off the map
has no effect. An alliance changes only where the match allows it and only with
another human player's house, and a defeated house changes none. The orders that
set the special options or start an animation have no effect in a network game.
Requests to save the match that come close together
[write one file](/formats/save-games/#when-the-file-is-written).

Power, archive-target, repair, primary-factory, mission, idle, deploy, scatter,
and sell commands require the affected object to still belong to their sender.
A missing or destroyed object remains a no-op, while a captured object rejects
its former owner's command.

An order that arrives after the frame it was meant for is passed over and counted
in the debug log, and the match goes on. The
[host](/formats/spawn-ini/#the-host) of the match
[removes a player](/systems/leaving-a-match/#whom-the-host-removes) whose order
reaches it that late.

Timing changes count only from the host the match began with and, once that player
is out of the match, from the lowest seat still in it. Their values are bounded
and aligned, and they set the match to between 10 and 60 frames a second. When a
machine cannot keep up with 10, the others wait for it in short steps, and truces,
time limits and the shrinking zone last longer in real time.

The questions of the classic network lobby get no answer while a match runs, so
that lobby does not list it. In-game chat, progress, sign-off, ready, kick,
and movie-skip controls require one unique roster endpoint: an exact IP and
port, or one same-IP entry whose stored port is zero. Unknown private endpoints
are discarded rather than changing a roster address.

No machine can send an order that removes a player. Each machine takes the player
out by itself, at the frame the host's decision names. Another machine's word
counts only on a machine that does not hear the host. Two of the machines it still
hears have to say the same; one is enough when it is the only one heard and the
player has left or is silent there too.

The host may
[pass a player's packets on](/systems/leaving-a-match/#when-two-players-lose-each-other)
to a machine that does not hear that player. They count as the player's own, and
an order that arrives twice is taken once.

The host announcement, the out-of-sync heartbeat, the decision to continue and a
request to load a saved game are session controls as well. The decision and the
load request are accepted only from the master, and a load request carries the
number of a [numbered save](/formats/save-games/#numbered-multiplayer-saves), below
one thousand, so it cannot name a file outside the saved-games folder. The launch
file decides [whose announcement counts](/formats/spawn-ini/#the-host).

Outside a sealed match, checksums and endpoint matching detect damage and
attribute traffic; they do not authenticate participants. Every machine follows
the host's decision on who is removed.
