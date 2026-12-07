---
title: Achievements
summary: "Awards medals from what a profile does in the campaign, skirmish, the World Domination Tour and network matches, and shows them on one screen."
category: interface-controls
keys: []
related:
  - type: system
    id: player-statistics
  - type: system
    id: v2-shell
---

`ACHIEVEMENTS.INI` (v2, `110` achievements), beside the game, lists the achievements with their names, descriptions, tiers and conditions. Each profile keeps what it has earned in `ACHIEVE.INI` in its own folder. A missing or damaged catalog or progress file leaves the screen empty or reset, never broken.

Achievements are awarded as they are earned, in the campaign, skirmish, the World Domination Tour and LAN and online matches: wins by mode and side (with `Tour of Duty` filtering strictly to the `16` modes offered in `MODES.INI` and lifetime multiplayer totals persisting past the 60-match history ring buffer via `RECORD.INI`), campaign missions, kills, garrison combat and breaches, spy infiltrations and Ion Cannon hijacks, Carryall airlifts, civilian vehicle commandeering, captures, superweapon strikes, crates, King of the Hill (requiring a genuine hold-timer victory rather than elimination), Sole Survivor, Megawealth, Horde Defence, Orbital Drop, and the other mode feats. Each shows a notice at the top centre of the battlefield, one at a time, and the score and debrief screens list what the match earned. Nothing is awarded to an observer, in a replay, or in a match that used cheats. The judging only watches the game and never changes it, so multiplayer games stay in step. Achievements that a profile's campaign record, statistics and World Domination Tour board already prove are unlocked silently the first time the profile is seen.

The Achievements screen opens from the main menu or the Statistics screen. It shows the achievements by category in two rows of tabs, with a filter for unlocked and locked ones and one summary strip of the total, the percentage and the tier tallies. Every card has an emblem, a name, a description and one status line with the tier, the date earned, the count or LOCKED. A progress bar appears only on achievements that count something and are not yet earned. A hidden achievement shows neither its name nor its tier until it is earned.
