---
title: Campaign triggers, Nod Seed Tiberium, RMG previews, and Horde Defence fixes
category: fix
release: 26.12.5
targets:
  - type: system
    id: campaign-progression
    effect: changed
  - type: system
    id: trigger-springing
    effect: changed
  - type: system
    id: tiberium
    effect: changed
  - type: system
    id: map-generation
    effect: changed
  - type: system
    id: target-selection
    effect: changed
---

Fixes map and logic trigger index accounting when tags spring or detach, displays chat notices when campaign cutscenes lock or restore controls, protects engineered structures under `Spares`, and keeps campaign `Guard` and `Hold Ground` stances from auto-attacking unarmed enemy structures. Also keeps `NodSeedTiberium` cargo planes on `MISSION_HARMLESS` outside AI team recruitment, applies owner house palettes to structure animations such as `CTARMR_A`, validates Tiberium overlay placement and ramp variety, corrects edge reinforcement cell selection and RMG preview refresh/mode tracking, and fixes Horde Defence border spawning and initial wave strength.
