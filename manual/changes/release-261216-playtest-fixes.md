---
title: Fix 26.12.15 HUD, rendering, map bounds, AI, depot, and shell regressions
category: fix
release: 26.12.16
targets:
  - type: system
    id: v2-hud
    effect: changed
  - type: system
    id: chat
    effect: changed
  - type: system
    id: observers
    effect: changed
  - type: system
    id: superweapons
    effect: changed
  - type: system
    id: ai-team-production
    effect: changed
  - type: system
    id: repair
    effect: changed
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: system
    id: cloaking
    effect: changed
  - type: system
    id: veins
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: map-visibility
    effect: changed
  - type: system
    id: audio-options
    effect: changed
  - type: system
    id: v2-shell
    effect: changed
  - type: system
    id: campaign-progression
    effect: changed
  - type: key
    id: HudPopupBackground
    effect: added
  - type: key
    id: SoundVolume
    effect: changed
  - type: key
    id: VoiceVolume
    effect: changed
  - type: key
    id: IsScoreShuffle
    effect: changed
  - type: key
    id: IsAmbient
    effect: changed
---

- Restored player and AI house colors on in-game chat sender names, stabilized superweapon countdown sorting when timers match, added a configurable semi-transparent HUD popup backdrop slider (`[Accessibility] HudPopupBackground=75` by default, `0%` to `100%` in `5%` steps), enforced neutral grey observer HUD styling with an observer emblem, and colored superweapon radar scan rings by the activating house.
- Fixed hovercraft cliff-leap handoffs so jumping down cliffs no longer fights `Move_To` into repeat teleport loops.
- Enforced strict AI factory/faction/tech-building ownership gating, removed skirmish commander selection UI and stature subtext while assigning commanders randomly per match, and hardened service depot repair queuing, low-power tolerance, allied docking, and deterministic audio cooldowns.
- Retired the veinmonster animated wave/sheen while keeping tending trails and growth wipes active, fixed cloaked building occlusion sampling the terrain-only world buffer instead of the unit-composited scene texture and matched cloaked building optical refraction/blend to cloaked vehicles, prevented wet pavement reflection brightening over dirt/snow clear edges, prevented Obelisk and laser spires from depth-occluding their own southward beams, and clamped shroud/camera reveals strictly to the map playable bounds.
- Prevented conventional and energy `Tiberium=yes` warheads (`HE`, `ARTYHE`, `TankOGas`, and Obelisk `Super` lasers) from triggering corrosive green chemical death puddles, dropped hovercraft destroyed over water or ice onto the waterline so they sink reactively instead of hovering as land carcasses, and stopped drawing a red reverse chevron on `VeteranLevel=0` reinforcement units (matching the empty stock `PIPS.SHP` frame).
- Silenced unsolicited enemy radar-scan alerts, aligned default `[Audio]` volumes and switches to the reference playtest profile, removed redundant main menu status chips, reshaped the main menu W3N bar into a single-line `CONTEXT - headline` layout without item totals, enabled silent looping Firestorm/2-hop/`Action=` briefing video previews in Mission Selection, and eliminated brightness dips during holotable page crossfades.
- Restored Frame-0 `[Cheats]` (`Options.CheatFlags`) activation in single-player campaign scenarios (`GAME_NORMAL`) alongside local skirmish (`GAME_SKIRMISH`), while keeping multiplayer, launched/spawner games, observers, and AI blocked.
