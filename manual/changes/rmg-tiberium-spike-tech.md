---
title: Place the Tiberium Spike on generated maps
category: feature
release: 0.2.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Under the Definitive rules the Tiberium Spike (`TSPIKE.INI`) is loaded on every match, not only in Megawealth
and Orbital Drop, and the random map generator offers it as a tech structure. It shares one role with any other
income type (`ProduceCashAmount=` above 0) and stands beside a Tiberium field, clear of settlements, or anywhere in
the open on a map without Tiberium. The generator's pool takes every capturable tech type the rules define, so a
new one needs only its rule keys. Maps from an existing seed differ from before. Classic and CnCNet are unchanged.
