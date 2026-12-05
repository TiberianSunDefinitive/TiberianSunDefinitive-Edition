---
title: Stop support power aircraft from hanging off the map edge
category: fix
release: 26.12.0
targets:
- type: system
  id: superweapons
  effect: changed
---

A support power's aircraft (the Seed Tiberium Harpy, an air raid) starts one cell beside the cell
where it enters the map. Where the map has little room past the play area, that cell could lie off
the map, and an aircraft there never moved: the seeding run or raid never arrived and the craft
stayed off-screen for the rest of the match. Such an aircraft now starts on the entry cell itself.
