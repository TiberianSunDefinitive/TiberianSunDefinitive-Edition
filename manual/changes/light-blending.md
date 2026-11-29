---
title: Add a Light blending option for GPU lights and glows
category: feature
release: 0.2.38
targets:
- type: key
  id: LightBlending
  effect: added
---

The GPU world view blends its new lights and glows by the `[Video] LightBlending=`
key, set by the Light blending row on the video options page. `Overlay` (the
default) lights the scene the way the light tower does: the light multiplies the
scene colour, so hue and relief stay, with a soft shoulder so stacked fires do not
clip to white and a small additive core where the light is hot. `Light map` is the
same model at full share. `Additive` is the classic screen add. Vehicle lamps are
brighter and more saturated in the GPU view.
