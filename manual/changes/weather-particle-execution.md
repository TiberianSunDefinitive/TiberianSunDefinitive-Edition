---
title: Draw weather particles as small soft flakes, wisps and streaks
category: fix
release: 26.11.24
targets:
- type: system
  id: ion-storms
  effect: changed
---

Weather particles are drawn at the scale of the world instead of as large hard-edged blocks. Snow and blizzard flakes are small soft flakes whose blur trails along the way they really move, so wind-driven snow reads as fast streaks. Whiteouts and wet snow are dense fields of many small flakes. Near flakes are larger, faster and stronger and far ones smaller, slower and fainter. Dust is made of soft ragged wisps, rain of thin streaks, and spores, motes and ice glints of small soft points. The dust devil is a column made of many small dust wisps that turn together: dense and dark at the foot, thinning and paler towards the top. Mist and gas banks have ragged outlines instead of perfect ovals.

Sizes are in the pixels of the map view, so a snowflake or a grain of dust is a few pixels next to an infantryman at any screen resolution, and a camera zoom enlarges both together. The weather colours, grades, fog, events and schedule are unchanged, and the dusting keeps about the same number of particles. The denser fields use more, smaller particles. The streak shape used by the rain and snow of the weather cycle has a soft cross-section too. It changes only what is drawn.
