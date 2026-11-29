---
title: Multiplayer score screen
summary: "Ranks the houses that played a skirmish or network match and shows what each lost, killed, built and scored."
category: multiplayer-networking
keys:
  - MultiplayPassive
  - SkipScore
related:
  - type: system
    id: observers
  - type: format
    id: spawn-ini
---

A skirmish or network match ends at this screen rather than at the campaign one. It appears once the match is decided, to the winner and the loser alike, and the match is over when the player dismisses it: a game the menu started returns to the menu, and one [a client launched](/formats/spawn-ini/) exits. A recorded game being played back never reaches it.

## Who is listed

One row per house that played. A house whose country is [`MultiplayPassive`](/keys/multiplaypassive/) is left out, and so is an [observer](/systems/observers/). A defeated player keeps its row, so a match of four ends with four rows however it went. Computer players are listed like anyone else, under the name the match gave them. A map that sets `MultiplayPassive=no` for the `Neutral` or `Special` country lists that house too. A table holds at most eight houses, so a ninth is left off.

Rows are ranked by rounds won and then by the round's score, so the winner heads the list. Each row is tinted with the house's own colour, and two houses sharing a colour are drawn alike.

## What each column holds

| Column | What it counts |
| --- | --- |
| Losses | The house's own units and structures that were destroyed. |
| Kills | The units and structures the house destroyed, whoever owned them. |
| Economy | What the house spent, as a percentage of what the house that spent most spent. The biggest spender reads 100. |
| Score | The points the house earned, and for a house left undefeated a bonus of half its opponents' average points, or 100, whichever is larger. |

The three bar columns grow together and the score counts up at the end; every figure finishes at its exact value. A score that would rank below the row beneath it is raised above it before the columns are drawn, so the score column always descends.

The four tallies come from the counts each house keeps for the whole match, and a [saved game](/formats/save-games/) carries all four, so a resumed match is scored on the whole of it rather than on the part played since the load.

## Passing over the screen

A client that keeps its own record of a match writes [`SkipScoreScreen=yes`](/formats/spawn-ini/#what-a-player-is-shown), and the match then ends without the screen: the round is still counted, and an ending movie [the file asked for](/formats/spawn-ini/) still plays. The map's [`SkipScore`](/keys/skipscore/) is a campaign setting and does not reach this screen.

## Ping on the in-match score card

The score card that Tab opens during a network match has a PING column. Skirmish games against computers and the campaign have no such column. Each remote human player's row shows a four-bar signal meter, the round trip to that player in milliseconds, `PK` and the worst round trip of the last 30 seconds, and a `LOSS` or `RETRY` mark when packets to or from that player had to be sent again. Computer players and players with no connection show a dash. An observer sees the figure for every player; the figures are always measured from the viewer's own machine.

The round trip is the connection's running mean of how long each acknowledged packet took to be answered, read once a second and averaged over the last four readings. The meter lights four bars below 80 ms, two bars from 80 to 159 ms and one bar from 160 ms; a row leaves a band for a better one only when it is 8 ms clear of the edge. The connection clock ticks 60 times a second, so a value under 17 ms reads `<17 MS`. Only packets that carry orders are timed, so a player who has given no orders lately keeps the figure from their last orders. Packets that were sent again count their whole wait, so loss raises the figure.

The local player's row shows the input delay (`MaxAhead`) instead, in frames and in milliseconds at the game's frame rate. Every player runs with the same input delay, which the host sets from the worst round trip among all players; it is not a ping. The card's footer explains both and, when the match is routed through a CnCNet relay, says so, because the figures are then the round trip through the relay.

The column only reads counters the connections already keep. It sends no packets and changes no timing.
