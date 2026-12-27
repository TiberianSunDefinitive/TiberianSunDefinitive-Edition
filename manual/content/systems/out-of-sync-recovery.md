---
title: Out-of-sync recovery
summary: "What the players see when a network game goes out of sync, and how the master's choice to load a saved game, continue or quit is carried out on every machine."
category: multiplayer-networking
keys: []
related:
  - type: using
    id: out-of-sync-reports
  - type: format
    id: save-games
  - type: format
    id: spawn-ini
  - type: system
    id: network-packet-validation
  - type: system
    id: chat
---

## When the game goes out of sync

Every machine checks the checksums the others report before it runs a frame's commands, so
each finds the divergence within a frame or two of the others. A machine that finds one writes
its [report](/using/out-of-sync-reports/) and tells the others whose checksum disagreed with
its own. The game halts and a dialog opens

- with two machines, at once;
- with three or more, when two of them name the same player;
- with exactly three, also when two of them have named each other for five seconds.

With three or more machines a difference that only one of them finds leaves a report, and the
match goes on.

The master chooses between loading a saved game, continuing, and quitting. Everyone else gets a
waiting dialog, and can quit after ten seconds. Both dialogs list the players: the master is
marked, and each player is shown as in step, as out of sync when their checksum disagreed with
this machine's, or as left. A chat box under the list reaches everyone, and a line typed there
is shown in the message list as well, as [in-game chat](/systems/chat/) is.

No frames are exchanged while the dialog is open, so each machine sends the others a heartbeat
once a second instead. A player silent for twenty-five seconds is listed as left until they are
heard again, and a player who quits is listed as left the moment their sign-off arrives. When
the match goes on it removes both, as it does [any player who leaves](/systems/leaving-a-match/).

With three or more machines nobody waits alone. When the master's dialog has not opened within
ten seconds, the waiting dialog closes and that machine plays on. The master's dialog closes
the same way when nobody else's has opened.

## Continuing

Continue removes the players the master found out of sync and plays on with the others. What
becomes of their bases is settled as for
[any player who leaves](/systems/leaving-a-match/#what-becomes-of-their-base). A machine that
found the master out of sync goes on without the master instead, so the match splits into games
that carry on separately. The players still in step with each other keep playing together, and
a later divergence among them opens the dialog again.

## Loading a saved game

The master can instead pick one of the match's
[saved games](/formats/save-games/#loading-during-a-match). Every machine then shows a
five-second countdown and loads its own copy of the file the master named, keeps the seats it
had, and synchronizes again at the save's frame. A player who has left since the save was
written fights on under the computer. The network timings start as they do in every match, and
the machines compare their checksums again from 256 frames after the load. The same load can be
started from the options menu in a match that has not gone out of sync; the game keeps running
under the list while the master browses it.

A machine that cannot load the file leaves the match with the usual loading error, and the
others carry on without it.

## Quitting

Quit signs this machine off to every seat and ends the game here; for the others it is a
player leaving. On the waiting dialog the button enables after ten seconds, so nobody quits by
reflex.

## The master

Whoever is master decides, and every machine names the same one: the
[host of the match](/formats/spawn-ini/#the-host) while that player holds a seat, and otherwise
the lowest seat still held. When the master leaves during the dialog, the next in line takes
over at once, and its waiting dialog becomes the decision dialog with the chat so far kept.

A recording played back has nobody to decide with, so it keeps the plain "out of sync" box.
