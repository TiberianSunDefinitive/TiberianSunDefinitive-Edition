---
title: Environment sounds in the ambient layer
category: feature
release: 0.2.1
targets:
- type: system
  id: audio-options
  effect: changed
---

With Ambient sounds on, the terrain the player has uncovered now makes quiet
positional sound: water laps at shores, rivers and narrow channels flow, large
open water gives a slow bed with surf along a long coast, and waterfalls roar
and carry farthest. Tiberium fields hum, louder as they grow and fuller as they
ripen, with blue Tiberium on its own sample and a little stronger during an ion
storm. Veins bubble, the veinhole gurgles deeper, blossom trees and Tiberium
flora hiss, and crystal and blue mold ground give a faint steam. Nothing is
heard from under the shroud, and ice is silent. The ambient group of the Audio
options page has an Environment slider (`AmbientEnvironment` in `[Audio]` of
`SUN.INI`, 0.5 without the key); the voice counts, levels and grid are tuned in
`[Ambience]` of `SPATIAL.INI` (the `Env*` keys).
