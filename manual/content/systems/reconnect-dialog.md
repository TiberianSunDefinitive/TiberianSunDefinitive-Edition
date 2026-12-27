---
title: Reconnect dialog
summary: "Opens when a network game has waited on a player's frames, shows who has gone quiet and for how long, takes votes to remove a player, and leaves the decision to the host when the wait runs out."
category: multiplayer-networking
keys: []
related:
  - type: system
    id: leaving-a-match
  - type: system
    id: out-of-sync-recovery
  - type: system
    id: network-packet-validation
---

A network game advances a frame only when every machine's events for it have arrived. When one machine's are missing, the game halts and waits. The reconnect dialog opens once that wait has lasted seven seconds, or three times the measured round trip when that is longer. At the barrier that starts a match, and at the one that follows a [multiplayer load](/systems/out-of-sync-recovery/#loading-a-saved-game), it opens after fifteen seconds instead. When the host still hears a player whose packets have stopped reaching this machine, it [passes them on](/systems/leaving-a-match/#when-two-players-lose-each-other), and the wait ends before the dialog opens.

The dialog is drawn in the shell style over the dimmed match and is redrawn on every pass of the wait, so its numbers move while the network is being serviced. If the shell cannot draw, the older Windows dialog with a bar beside each name is used instead and offers the same choices.

## What it shows

The headline names who is holding the game up, with a colour swatch beside each name in the list. In a running game it names every player who has been silent for four seconds or more, or, when all are still heard, the player who holds this machine up. It says your own connection is not responding when there are two or more other players and none of them answers. At a starting barrier it names the players who have not answered yet.

Every player has a row with their name, a host or observer tag, a state, the time since their last frame message and a signal meter of four bars. Your own row is always full. Another player reads OK for up to four seconds of silence, SLOW up to eight and NO ANSWER after that, the colours the old bars used; the meter empties at twenty seconds. At a starting barrier a player reads READY or WAITING. The row of the player the host is to decide about is marked `MAY BE DROPPED`.

A bar and a line of seconds count down the wait itself, forty seconds unless a [launch file](/formats/spawn-ini/#a-game-against-other-machines) sets `ReconnectTimeout` otherwise. The line below the bar says what happens at zero. When no other player is heard at all, a further line says that your own connection may be the one that dropped.

## When the countdown reaches zero

In a running game the player who holds this machine up is put to the host's decision, and the wait starts over. A player who is silent comes first, then one whose orders are missing, then the one furthest behind. [Whom the host removes](/systems/leaving-a-match/#whom-the-host-removes) owns that decision; a player the host still hears stays at first. The screen names the player and says what becomes of their base when they go: the computer takes it over or it is destroyed, as the [departure policy](/systems/leaving-a-match/#what-becomes-of-their-base) says, and an observer simply leaves. At a starting barrier the match is given up and the other system is reported as not responding.

## Kicking a player

The Remove button beside a player proposes a kick. The proposal goes to every machine, each records it as your vote, and a player has one vote against any given target. The list shows how many votes a player has out of the number needed, and who cast them; votes against you are counted on your own row. A player voted against by every other player is removed at once; if that player is you, you leave the match. The host acts on the votes it has counted, and a host who is voted out is left behind by every other machine. In a match of two the other player's vote alone does not make you leave. At a starting barrier only the machine of the player voted out acts on the votes. As the dialog opens, votes from before are cleared unless one came in within the last fifteen seconds. You cannot propose removing yourself, and a tournament game offers no votes. The [packet checks](/systems/network-packet-validation/) refuse a proposal from outside the seated roster.

## Leaving

Leave the match returns you to the menu. In a running game the others are told at once, so the host takes you out without waiting any longer. The screen also takes the keyboard: Tab, Up and Down move between the buttons, Enter or Space presses the one in focus, and Escape moves to Leave without pressing it. The dialog closes by itself when the missing frames arrive, when a [multiplayer load](/systems/out-of-sync-recovery/#loading-a-saved-game) is requested, since the load resynchronizes every machine, and when the [out-of-sync dialog](/systems/out-of-sync-recovery/) opens.
