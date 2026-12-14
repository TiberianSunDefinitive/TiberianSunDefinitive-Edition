---
title: Unused building animations wired (Firestorm hood, Dropship Bay, NAPOST_AD, GATECH_AD)
category: feature
release: 26.12.15
targets:
  - type: system
    id: building-animations
    effect: changed
  - type: key
    id: SpecialAnim
    effect: changed
---

Four unused or broken stock building animations were wired up:

1. **Firestorm Generator (`GAFIRE_A`)**: `[GAFIRE]` now sets [`SpecialAnim=`](/keys/specialanim/)`GAFIRE_A`, `SpecialAnimZAdjust=-100`, and `SpecialAnimPowered=false` in `SUNFIRST/art.ini`, with a `[GAFIRE_A]` one-shot definition (`Start=0`, `End=19`, `LoopCount=1`, `Rate=300`, `Normalized=no`, `Surface=yes`, `NewTheater=yes`). `BuildingClass` holds the hood closed on frame 0 while Firestorm Defense is inactive (suppressing `ActiveAnimTwo=GAFIRE_B`), lifts it (`0..19`) when `House->FirestormDefenseActivated` turns on, hands off to `GAFIRE_B` on completion, and reverses `GAFIRE_A` (`19..0`) back to closed when Firestorm Defense turns off.
2. **Dropship Bay (`GADROP`)**: `EXPAND99/DROPSHIP.INI` registers `[Animations]` `727=GADROP_A`, `728=GADROP_B`, `729=GADROP_BD`, wires `Buildup=GADROPMK`, `ActiveAnim=GADROP_A`, `ActiveAnimTwo=GADROP_B`, and `ActiveAnimTwoDamaged=GADROP_BD` on `[GADROP]`, and defines `[GADROP_A]`, `[GADROP_B]`, `[GADROP_BD]` referencing the temperate-only `GTDROP_A` / `GTDROP_B` SHPs with `NewTheater=no`.
3. **Nod Laser Fence Post (`NAPOST_AD`)**: Fixed the commented-out typo `;ActiveAnimDestroyed=NAPOST_AD` to `ActiveAnimDamaged=NAPOST_AD` on `[NAPOST]` and uncommented `NewTheater=yes` on `[NAPOST_AD]` in `SUNFIRST/art.ini`.
4. **GDI Tech Center (`GATECH_AD`)**: Fixed the `LoopStart=80` typo to `LoopStart=8` and uncommented `NewTheater=yes` on `[GATECH_AD]` in `SUNFIRST/art.ini`.
