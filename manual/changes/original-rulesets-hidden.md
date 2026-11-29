---
title: Play every new match on the Definitive rules and hide the Classic and CnCNet rulesets
category: feature
release: 0.2.34
breaking: true
migration:
- A client that writes `Ruleset=Classic` or `Ruleset=CnCNet` under `[Settings]` in `SPAWN.INI` now starts a Definitive match. Leave the key out or write `Ruleset=Definitive`.
- To play the original balance or the CnCNet balance patch in a new match, use release 0.2.32 or earlier.
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

The Classic and CnCNet rulesets are no longer offered. Every new skirmish, local network and CnCNet match is played on the Definitive rules, as the campaign and the World Domination Tour already were.

- The skirmish setup has no **Ruleset** line, and its description line names only the mode.
- A local network room has no **Rules** field beside the mode; the mode picker takes the whole row.
- A CnCNet room has no **Ruleset** line.
- A stored choice is not read: `Ruleset` under `[Setup]` in the skirmish profile and under `[HostGame]` in the settings start Definitive, and both are written back as `Definitive`.
- A guest on a local network room reads the host's ruleset field as Definitive.
- A CnCNet room that a host on an earlier version set to Classic or CnCNet, whose mode in the game list ends in `[Classic]` or `[CnCNet]`, cannot be joined: a guest who readies is told the room is set to rules this version no longer plays.
- `Ruleset=` in `SPAWN.INI` is read as Definitive whatever it names, on every machine alike, and the debug log notes the request.

A save made on the Classic or CnCNet rules still loads and plays on the rules it was made on. The next match set up after it is Definitive. The original rules and `CNCNET.INI` stay installed for those saves.

The descriptions of the attack-move, reverse-move, hold-ground, prone and scout commands no longer end with "Definitive rules only".
