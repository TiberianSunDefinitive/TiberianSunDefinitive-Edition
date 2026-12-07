---
title: Archetype vehicle deaths, Option 3A decay husks, HMEC/walker topples, aircraft crashes, and reactive sinking
category: feature
release: 26.12.8
targets:
  - type: key
    id: VehicleDestruction
    effect: changed
  - type: system
    id: destruction-and-debris
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
---

Expands `[Video] VehicleDestruction` (`collapsefx.cpp`, `vehicledeathmath.h`) into archetype-specific, terrain-reactive, render-only destruction sequences:

- **Archetype deaths, turret pop-off, and `SAPC` bypass**: classifies vehicles into light wheeled (moving spin-out/barrel-roll skid or stationary flip), heavy armor (0.25–0.65 s internal cook-off followed by turret/barrel pop-off or multi-chunk hull blowout), hovercraft (cushion failure drop and yawing skid), and subterranean (`SUBTANK` nose-down drill stall vs `SAPC` instant dirt-clod/scrap explosion with no lingering drill hull), layered with elemental warhead effects (`ThermalEnergy`, `FireNapalm`, `ChemTib`, `Sonic`, `EMP`).
- **Option 3A land carcasses and `HMEC`/walker topples**: settled solid-land wrecks remain as smoldering charred carcasses for ~7.5 s before dissolving over 1.2 s (or fast-clearing in 0.35 s if a live object occupies the cell) rather than sinking through solid ground. Multi-layer `HMEC` mechs buckle their legs, slam their torso, and shear off railgun pods, while 2D sprite walkers stagger, shear at the waist, pop turrets (`MMCH`, `JUGG`), and topple sideways.
- **Airborne aircraft crashes and reactive sinking**: crashing aircraft spiral with fire and smoke ribbons and either skid and break up on land or plunge into water or ice. Deaths over water/ice and live `IsSinking` units react to terrain: broken ice sheds radial floes, spray, steam, and bubbles; deep water raises tall plumes, foam collars, expanding oil slicks, and 3.5 s bubble columns; shallow shores settle half-submerged (~46%) with surf rings; and mutated swamps sink slowly in viscous green mire and gas bubbles.
