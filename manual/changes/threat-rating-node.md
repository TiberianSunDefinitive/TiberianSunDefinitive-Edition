---
title: The Threat Rating Node returns as a once-per-match threat sensor
category: feature
release: 0.2.0
targets:
- type: system
  id: map-visibility
  effect: changed
---

A BuildingType with `ThreatNode=yes` (code default `no`, read only on the Definitive rules) is an
upgrade plug that each house may place once per match. After it is placed its sidebar card stays,
greyed, marked "Built", and the simulation refuses another. With the threat sensor keys
(`ThreatSensor=` and its companions, see the Civilian Array record) it is its owner's threat sensor
while the structure it is plugged into works. An enemy spy entering that structure, or that
structure being destroyed, sold or captured, or the plug being sold off it, ends the node for good:
the card then reads "Lost" and the owner gets a message. A captor never gets the node.

The Definitive rules restore the cut GDI Threat Rating Node (`GAPLUG1`, a GDI Upgrade Center plug,
500 credits, 20 power) with `TechLevel=10`, `ThreatNode=yes`, `AIBuildThis=no` and the Civilian
Array's threat sensor values, with `ThreatSensorNeedsPower=yes`. The Classic and CnCNet rulesets
leave it unbuildable.
