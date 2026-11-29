---
title: The Civilian Array shows enemy attacks and approaches on your structures
category: feature
release: 0.2.0
targets:
- type: system
  id: capture
  effect: changed
- type: system
  id: map-visibility
  effect: changed
---

A BuildingType with `ThreatSensor=yes` (code default `no`) is a threat sensor. While the local
player, or in skirmish and multiplayer an allied player, owns one that is alive and not under EMP,
each enemy vehicle, aircraft, soldier or armed structure (a deployed artillery piece is one)
attacking one of that side's structures draws a dotted line in its owner's colour from itself to
the target, through shroud and fog, with the dots marching toward the target. The radar marks both
ends while the radar is on. `ThreatSensorRadius=` (cells, code default `24`, `0` for the whole
map) limits it to attackers that near the sensor.
`ThreatSensorNeedsPower=yes` turns it off while its owner is short of power.
`ThreatSensorSeesCloaked=` (code default `no`) decides whether a cloaked or buried attacker the
player cannot see gets a line; without it the target only blinks a box. A buried attacker under a
cell the player's own sensor arrays cover counts as seen, as the game already shows it there.
`ThreatSensorApproachRange=` (cells, code default `0`, off) also shows each enemy vehicle, soldier
or aircraft within the radius that has been ordered to a destination that close to one of the
side's structures: a fainter line of longer dashes to a small diamond on the destination, and a
dot and a small x on the radar. The destination is the far end of a planned route, and the
deployed form of a vehicle or mine does not count as a structure here. A loaded transport or a carrier stands for its load. A mover the
player cannot see shows only the diamond, blinking. Attacks take up to 12 lines, 4 on one
structure, nearest attackers first; approaches fill up to 16 in all, 3 to one cell, nearest to
their destination first. Observers already see every attack line and get nothing extra. The
display changes nothing in the game.

The Definitive rules give the Civilian Array (`CAARAY`) `ThreatSensor=yes`,
`ThreatSensorRadius=0` and `ThreatSensorApproachRange=8`. An Engineer captures it in skirmish and
multiplayer only. The Classic and CnCNet rulesets do not set the keys, so nothing changes there.
