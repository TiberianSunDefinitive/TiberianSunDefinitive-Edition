---
title: Animate the HUD radar switching on and off
category: feature
release: 26.11.12
targets:
- type: system
  id: sidebar
  effect: changed
---

The radar pane of the HUD no longer jumps between the map and the offline face. When the radar comes online, a bright scan line sweeps down the pane in about 0.8 seconds, the static giving way to a dark scope behind it, and the map then appears. When it goes offline the scope closes to a line in about half a second and drops to static. The radar sound plays as before.

The offline face now says why the radar is down under NO SIGNAL: NO RADAR BUILDING, LOW POWER, or JAMMED (an ion storm or a spy's blackout). It says nothing more when none of these applies.

With **Reduce flashes** set to Reduced in the Accessibility page, the pane changes at once, as before. The radar's own frame animation is no longer stepped through with the HUD, so the radar is ready as soon as it is switched on. Only what the local player sees changes; the animation runs on game time in a checksum run and touches no simulation state.
