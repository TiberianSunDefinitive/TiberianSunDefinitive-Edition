---
title: Leaving a match
summary: "Ends a player's part in a network game, whether they quit or the host removes them, and decides whether their base is destroyed or handed to the computer."
category: multiplayer-networking
keys: []
related:
  - type: format
    id: spawn-ini
  - type: system
    id: reconnect-dialog
  - type: system
    id: out-of-sync-recovery
  - type: system
    id: observers
---

A player leaves on purpose, through the options menu, the close button, the
[reconnect dialog](/systems/reconnect-dialog/#leaving) or the out-of-sync dialog's Quit, or is removed by the [host](/formats/spawn-ini/#the-host) of the match. Every
machine takes the player out at the same frame and after the same last order. A player who
quits goes at the frame the exit order runs. The others read `Connection to <name> lost!`
when nothing more comes from the player's machine, and `<name> has left the game.` otherwise.

## Whom the host removes

The host decides by what reaches its own machine. It removes a player who

- left while the match was waiting, so that their exit order could not run;
- was voted out in the [reconnect dialog](/systems/reconnect-dialog/#kicking-a-player);
- was found [out of sync](/systems/out-of-sync-recovery/#continuing) when the match goes on;
- gave an order that reached the host after the frame it was meant for;
- is silent when the host's wait of `ReconnectTimeout` runs out;
- still answers, but holds the host up for that whole wait for the third time.

When the wait runs out on another machine, that machine asks the host. A player the host still
hears stays in the match. A machine that learns of its own removal leaves the match.
Its player reads `Connection to the other players lost.` first, unless they were quitting or
were voted out by everybody else.

When the host itself is silent, the lowest seat still held takes over. That happens about
twelve seconds after the wait has run out, and the old host is removed first. In a match of
two the machine that waits decides by itself. A host who quits while another player holds the
match up leaves when the wait runs out, and the next seat removes both.

## When two players lose each other

When the packets of one player stop reaching another and the host still hears both, the host
passes them on. The match stands still for about three seconds, and nobody is removed. Orders
then take effect a little later for everybody, until the two have heard each other without a
gap for thirty seconds. Each further break doubles that time, up to four minutes.

## On the loading screen

The loading screen stops waiting once no machine that is still loading has sent a report for
`ConnTimeout`. A slow machine that goes on reporting is waited for, also while its bar stands still
because it lays out a random map again.
The match then starts without the missing players, and the host removes them about two seconds
later unless their machines answer after all.

## What becomes of their base

The [launch file](/formats/spawn-ini/#the-options-every-house-plays-under) settles it with
`AutoSurrender`. Left as it comes, the departed player's buildings and units are destroyed
where they stand. Written as `No`, the computer takes the base over and plays it out. A
tournament game destroys it whatever the file says.

A match from a CnCNet or local network room starts from a launch file without the key, so the
base is destroyed. A match from the
[classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) has no launch file, and
the computer takes the base over.

The seat keeps the player's name either way, in the radar list, in chat and in the statistics
the match reports, so a later report still says who was where.

## When the match ends

A match ends once no person is left playing it, except one every seat of which is
[watching](/systems/observers/) rather than playing: with nobody to lose it, that one runs
until one side remains.

A destroyed base leaves its house with nothing, so it is beaten at once and the other players
are told. A base the computer took over is beaten only when it loses.

## The close button

Closing the window during a match, or pressing Alt and F4, resigns the way the options menu's
abort does: the other machines are told, the statistics are reported, and the game ends
itself rather than the window being torn out from under it. Outside a match the button does
nothing.
