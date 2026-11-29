---
title: Friendly fire
summary: "Lets the host of a skirmish or multiplayer match turn off damage that comes from the victim's own house or an ally."
category: multiplayer-networking
keys: []
related:
  - type: format
    id: spawn-ini
  - type: format
    id: save-games
  - type: system
    id: warheads
  - type: system
    id: superweapons
---

The lobby row "Friendly fire" is on by default, which is the original game: a shot, a blast or a crush hurts whatever it reaches, whoever owns it. With the row off, damage whose source belongs to the victim's own house, or to a house allied with the victim's at that moment, does nothing. The row is in the skirmish setup and in the LAN and CnCNet rooms. An XWIS room carries no rules rows and always plays with it on. A campaign mission never offers it and always plays with it on.

## The rule

One check decides every hit, and it needs three things: the damage, the object that caused it and the object hit.

- A hit is turned away only when the source is a known object whose house is the victim's house or an ally of it.
- Damage with no source is not turned away. Tiberium, veins, ion storms, the ion cannon beam, crushing and most of the engine's own forced kills name no source, so they land as before. A weapon, a mine, a laser fence segment or a demolition charge does name its source.
- Healing and repair (a negative amount) are never turned away, and neither is a chem spray that heals an object Tiberium is kind to.
- A source that is the victim itself is never turned away, so an object that destroys itself on purpose still dies.
- Alliances are read at the moment of the hit. A player who breaks an alliance can hurt the former ally from the next hit on.
- A turned-away hit does nothing at all: no damage, no retaliation, no alert and no experience.

The check sits at the start of each `Take_Damage`, ahead of the armor, veterancy and trigger handling, so everything that reaches an object by that call is covered when it names a source: shots, the splash of a blast, beams and waves, mines, laser fences and C4 or engineer damage. Splash around an enemy still hurts the enemy and spares an ally standing beside it. A computer player or a unit ordered to fire on an ally still fires; its hits do nothing.

Not damage, so not covered: an electromagnetic pulse ([EMP](/systems/emp-pulse/)) still disables an allied object, capture and infiltration are unchanged, and crushing and Tiberium damage have no source.

## How the match carries it

The row travels with the other match rules, so every machine plays the same match. The host sends it with the other lobby options; `spawn.ini` carries it as `FriendlyFire=` in `[Settings]` (CnCNet and XWIS start the match this way, and an XWIS room writes `FriendlyFire=Yes`); it is part of the identity machines compare when a match starts, so a machine that has it on cannot start with one that has it off; and saves carry it from save format 0x00023C. An older save loads with friendly fire on. The check reads only values the simulation holds, so it adds nothing a machine could compute differently.

A game mode can fix the row with `Force.FriendlyFire=` in its section of `MODES.INI`.

## What a turned-away hit leaves in the log

A match with the row off logs `FriendlyFire: hit N turned away` for the first twenty hits and every hundredth after. Every machine of a match logs the same lines at the same frames.
