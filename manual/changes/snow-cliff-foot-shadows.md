---
title: East-facing snow cliffs and bridge heads avoid dark foot wedges
category: fix
release: 26.12.4
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), snow-theatre terrain no longer stacks foot darkening, ambient darkening, and cliff-cast shade at the base of cliffs, eliminating heavy blackened stripes along bright snow ledges. Grazing east-facing (`+X`) cliff walls widen and attenuate their cast shadow smoothly as wall alignment fades near corners instead of cutting razor wedges or abrupt corner tips, and elevated bridge-head abutments ease smoothly down onto lower ground at their feet. With the option off nothing changes; saves, replays, and network matches are unchanged.
