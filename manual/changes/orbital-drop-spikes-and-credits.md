---
title: Cap Orbital Drop credits and make its spikes fair and indestructible
category: balance
release: 0.2.1
targets:
- type: system
  id: starting-forces
  effect: changed
- type: system
  id: capture
  effect: changed
- type: system
  id: target-selection
  effect: changed
- type: format
  id: save-games
  effect: changed
---

In Orbital Drop every house, human or computer, now starts with at most 2,500 credits whatever the
lobby's credits setting (`StartCreditsCap=` in `DROPSHIP.INI` `[OrbitalDrop]`, 0 for no cap). The
lobbies show the credits as `2500 CAP` while the mode is selected. A Dropship Bay pays its stipend
only while its owner holds at least one Tiberium Spike (`StipendNeedsSpike=`). A computer that
holds no spike and has no engineer left sends one at the head of its next standard wave.

Each house's starting spikes are now placed close to its bay, on level ground its soldiers can walk
to from the bay apron without crossing a cliff, water, a bridge or a tunnel, the same number for
every house and about the same walk away (`SpikeMinPath=`, `SpikeMaxPath=`, `SpikeSpacing=`). The
contested spikes are placed where the two nearest houses reach them about equally
(`ContestedSpikeSpacing=`). Cramped maps widen the range and may give every house fewer spikes.

A BuildingType with `Indestructible=yes` (code default `no`) cannot be damaged by anything, forced
damage included, still changes hands by capture, and passes to the neutral house when its owner is
defeated instead of blowing up. An engineer captures it in one go even with Multi Engineer on. The
computer's missile and ion cannon strikes pass it over. Orbital Drop's rules give the Tiberium Spike `Indestructible=yes`, `LegalTarget=no` and
`Nominal=yes`, so no unit picks it as a target; Megawealth and the rulesets keep the original spike.
Saves carry the new key; older saves take it, with `LegalTarget=` and `Nominal=` for a type it
makes indestructible, from the rules they were played on.
