---
title: Rotating autosave controls, launch warning override, trigger sound cleanup, loose speech WAVs, and scoreboard colors
category: feature
release: 26.12.6
targets:
  - type: key
    id: AutoSaveCount
    effect: added
  - type: key
    id: AutoSaveInSkirmish
    effect: added
  - type: key
    id: MissileLaunchedVoice
    effect: added
  - type: system
    id: superweapons
    effect: changed
  - type: system
    id: audio-options
    effect: changed
  - type: system
    id: multiplayer-score-screen
    effect: changed
---

Adds autosave customization, moddable audio/voice hooks, scenario conveniences, and multiplayer UI fixes (`SaveStamps::Wave_2000`, `0x000244`):

- **Autosaves**: adds `[Options] AutoSaveCount` (clamped `0..9`, default `5`; `0` turns off single-player rotating autosave rings) and `AutoSaveInSkirmish` (default `yes`).
- **Audio & speech**: adds `[SuperWeaponType] MissileLaunchedVoice` (default `00-I150` / `VOX_MISSILE_LAUNCH_DETECTED`), enables loose `.WAV` speech overrides with dynamic speech slot buffers and generic `SPEECH.MIX` fallback, makes missing side archives non-fatal on startup, and tracks `PLAY_SOUND_AT` trigger sounds (`TrigSound`) so sounds attached to destroyed structures/terrain or finished scenarios stop cleanly.
- **Scenarios & multiplayer**: adds case-sensitive `TUTORIAL.INI` + scenario tutorial string overrides (`TActionClass::TextKey`), per-scenario `[Basic] ScorePlayerColor` and `ScoreEnemyColor` overrides on classic and v2 debrief scoreboards, immediate defeat marking for multiplayer `WIN`/`LOSE` triggers, preserves in-progress team beacon chat edits, and guards focus/mouse-wheel/input state during multiplayer loading.
