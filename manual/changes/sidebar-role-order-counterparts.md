---
title: Build list sorted by role, other-side duplicates hidden
category: feature
release: 0.2.10
targets:
- type: system
  id: sidebar
  effect: changed
---

Each sidebar tab lists its items by role (units: infantry, support, scouts, main battle,
artillery, special, aircraft, naval; structures: power, production, economy, tech, support;
defences: walls, defences, sensors and cloaking, superweapons), then by tech level, cost and rules
order, and re-sorts when a factory is gained or lost. Under the Definitive rules,
`[SidebarCounterparts]` pairs a GDI type with the Nod type that fills the same role
(`GAWEAP=NAWEAP`); a house holding the other side's yard or factories does not list the other
side's member while its own is buildable, except a structure it owns none of that another type
names as a prerequisite. `[SidebarGroups]` (`JUGG=Artillery`) moves a type to
another group. Both are display only.
