---
title: Keep a medal for every campaign mission won, and replay any of them from the campaign page
category: feature
release: 0.2.0
targets:
- type: system
  id: campaign-progression
  effect: changed
---

Each campaign on the v2 campaign page now has a mission record. A strip below the campaign's entry shows how many of its missions have been won and the medals held, and clicking the strip, the M key or the right arrow opens the record: the campaign's missions in order, with number, name, place, medal, difficulty and best time. Every mission the player has reached is listed and can be played; anything further on stays classified. A campaign never played has reached its first mission.

A mission's medal is the hardest difficulty it has been won on: gold for hard, silver for normal, bronze for easy. A medal is a plain disc in its metal with a dark mark (a star, two chevrons, one chevron) and is always named beside it, so the rank never depends on colour. Winning a mission again can raise its medal and never lowers it. The rank is kept per player profile in CAMPAIGN.INI, as BestDifficulty in the mission's section. A mission won before medals were kept takes the difficulty of its last recorded win; where even that is missing it is shown as completed, without a medal.

Any mission won can be played again from the record, on a difficulty picked there, starting at the one it was last won on. A replay goes through the mission's movies and briefing as usual, but it is a one-off: won, lost or abandoned, it ends back on the campaign's mission record. It does not lead on to the next mission, does not show the map selection, and leaves the point the campaign is to be resumed from alone. The player's own difficulty setting is not changed by it. A game saved during a replay is still a replay when it is loaded. Replaying a campaign's last mission does not play the campaign's ending again.

A mission reached but not won is listed as not completed, without a medal, and can be started too. The one the campaign has got to is the campaign itself, picked up there: winning it leads on to the map selection and the next mission as usual. Where a mission can be reached by more than one path, the campaign carries on from the first place on the campaign map that leads to it. A mission the campaign went past without winning, such as the other branch of a choice, is played as a one-off like a replay.

However a mission is started from the record, it opens on the movies that lead into it in the campaign: the ones the mission before it plays after its score and ahead of the map selection, then its own introduction and briefing movies, and for the first mission of a Tiberian Sun campaign its side's introduction. The win movie of the mission before is not played. The briefing screen that follows loops the last of them and plays them all again on Replay, as it does when the campaign reaches the mission in turn. The record shows a still from that movie beside the mission once the movie has been watched.

The rows of the mission list are taller and take a click anywhere across them, with no gaps between; the list scrolls when a campaign has more missions than fit. The strip under each campaign's entry is taller too.
