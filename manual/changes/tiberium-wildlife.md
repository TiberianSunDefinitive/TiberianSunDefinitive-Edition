---
title: Seven kinds of wild animals on the map
category: feature
release: 26.12.20
targets:
- type: system
  id: tiberium-wildlife
  effect: added
- type: system
  id: ion-storms
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
- type: key
  id: WildBehavior
  effect: added
- type: key
  id: WildFlee
  effect: added
- type: key
  id: WildGas
  effect: added
- type: key
  id: WildGlow
  effect: added
- type: key
  id: WildGlowPower
  effect: added
- type: key
  id: WildGlowReach
  effect: added
- type: key
  id: WildGlowStorm
  effect: added
- type: key
  id: WildGrowAge
  effect: added
- type: key
  id: WildGrowMax
  effect: added
- type: key
  id: WildGrowsInto
  effect: added
- type: key
  id: WildHeal
  effect: added
- type: key
  id: WildHeight
  effect: added
- type: key
  id: WildHunts
  effect: added
- type: key
  id: WildlifeCells
  effect: added
- type: key
  id: WildlifeMax
  effect: added
- type: key
  id: WildlifePack
  effect: added
- type: key
  id: WildQuiet
  effect: added
- type: key
  id: WildRodRange
  effect: added
- type: key
  id: WildRodStrikes
  effect: added
- type: key
  id: WildSeedChance
  effect: added
- type: key
  id: WildSense
  effect: added
- type: key
  id: WildSlow
  effect: added
- type: key
  id: WildSlowTime
  effect: added
---

Skirmish and multiplayer maps are home to seven new Tiberium animals: Young Floater, Cascade Siphon, Dredge Amalgam, Silt Visceroid, Storm Cyst, Ion Kite and Mole Hound. Each lives on one kind of ground, such as open water, swamps, cliff rims or towns, and never leaves it. None lives in the Snow theater.

On generated maps the existing "Tiberium life" setting turns them on and off. Campaign missions, Onslaught, Sole Survivor, Meat Grinder, Tiberium Spike and the disc arena never get them by themselves; a map can place them anywhere.

Some of them glow faintly at night, and the Storm Cyst and the Ion Kite during ion storms. True-color pictures of the Tiberium Floater, the Tiberium Fiend and the visceroids, where installed, glow the same way and show their full detail when zoomed in. The Floater and the Fiend can come in several looks, one for each animal.

Modders can give any vehicle or infantry type a behavior with `WildBehavior=` and a light of its own with `WildGlow=`. More than one true-color picture beside an SHP (`NAME.TC32`, `NAME_2.TC32` and so on) gives a type several looks. The Young Floater, Cascade Siphon and Ion Kite honor weapon-specific sound replacements. Each species can also have a separate death sound. See the Tiberium creatures page.
