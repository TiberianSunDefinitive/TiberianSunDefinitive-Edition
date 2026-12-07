---
title: Achievements system fixes and expansion to 110 achievements (ACHIEVEMENTS.INI v2)
category: feature
release: 26.12.9
targets:
  - type: system
    id: achievements
    effect: changed
---

Fixes three progression and validation bugs in the achievements engine and expands `ACHIEVEMENTS.INI` from `85` to `110` entries (`[Catalog] Version=2`, `achievements.cpp`, `achievementslogic.h`, `playstats.cpp`, `gamemode.cpp`):

- **Lifetime multiplayer win tracking past 60 matches**: adds persistent `HumanWins` and `HumanDecided` counters to `RECORD.INI` (`PlayStatsTotalsType`) and reconciles live, 60-match history, and lifetime totals monotonically via `Reconcile_Monotonic_Progress` so `ACH_MP_FIFTY_WINS` and multiplayer counters never stall or double-count when `Stats.History` wraps.
- **Offered-mode filtering for `ACH_MODE_TOUR_OF_DUTY`**: validates both stored `[Sets]` entries and `MATCH_END` mode awards against the `16` modes offered in `MODES.INI` (`Offered_Mode_Ids`, `Filter_Offered_Modes`), stripping retired/unoffered mode IDs (`SNIPERARENA`, `MUSICALCHAIRS`, `TACITUSFRAGMENTS`).
- **Strict King of the Hill hold victory check**: evaluates `HillVictory` through `GameModes::Hill_Won_By_Hold()` (`Hill_Victory_Earned`) instead of generic `Hill_Decided()`, preventing elimination wins while occupying the hill from unlocking `ACH_MODE_KOTH_CONTEST`.
- **25 expansion achievements**: adds live hooks and catalog entries for garrison kills and breaches (`GARRISON_KILL`, `GARRISON_BREACH`), Chameleon Spy infiltration and Ion Cannon sabotage (`SPY_INFILTRATE`, `SPY_ION_HIJACK`), Carryall drops (`CARRYALL_DROP`), civilian vehicle commandeering (`VEHICLE_COMMANDEER`), `WEEDGUY` and `ChemicalSpecial` kills, `MinDifficulty` / `IonStorm` / `SuddenDeath` / `OwnedUnit` match conditions, WDT Strike Force / enemy capital / tour victory feats, Horde wave clears, and Orbital Drop all-zone holds, updating `ACH_MAST_FIFTY_PERCENT` (`Goal=54`) and `ACH_MAST_TACITUS_COMPLETE` (`Goal=109`).
