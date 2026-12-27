---
title: Live ambient trains on Definitive skirmish and multiplayer railways
category: feature
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Definitive skirmish and multiplayer matches now dispatch Neutral-owned freight, passenger, and mixed-supply trains along continuous map railways when the **Ambient trains** match option is enabled (on by default). Campaign missions, World Domination Tour battles, and Classic/CnCNet rulesets are unaffected.

The `RailTraffic` director discovers border-to-border mainlines, closed loops, rail bridges, rail tunnels, and grade crossings directly from map tiles without altering the `.map` format. Mainlines feed multi-car consists sequentially through off-map portals on a dedicated deterministic RNG stream, closed loops cruise continuously without braking at waypoints, and mirrored symmetric lines dispatch together.

Under the default **Crush** policy, approaching trains activate crossing warnings and nudge idle crushable units clear before applying standard train collision damage; theaters or maps can opt into `[RailTraffic] BrakeForHeavy=yes` to halt and yield for non-crushable heavy units or structures. Blown rail bridges suspend traffic until repaired via a repair hut, orphaned cars from a destroyed locomotive remain raidable for 60 seconds before clearing, and destroyed `CARGOCAR` units drop crates under a per-match cap (4 crates for 1–2 players, 6 for 3+ players) when crates are enabled.
