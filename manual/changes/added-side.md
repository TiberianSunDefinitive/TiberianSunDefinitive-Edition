---
title: Campaign loading screen Side override
category: feature
release: 26.12.18
targets:
  - type: key
    id: Side
    scope: campaign
    effect: added
---

Campaign sections in `BATTLE.INI` accept a presentation-only `Side` key that selects loading screen art independently of `CD`. Campaigns that omit `Side` keep using the scenario's `Player` house or `CD`-derived fallback, and player country, speech, and interface side stay unchanged.
