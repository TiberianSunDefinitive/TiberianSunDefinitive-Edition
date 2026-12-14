---
title: Radar scan opens the shroud behind a travelling wave
category: feature
release: 26.12.13
targets:
- type: key
  id: RevealWaveSeconds
  effect: added
- type: key
  id: RevealWaveFrames
  effect: added
- type: key
  id: RevealWaveLook
  effect: added
---

A radar scan no longer opens its whole disc in one frame. When the scan lands, a wave runs out from the target to the edge of the scan's area and the shroud opens behind its front; when the wave is over, the same cells are open as before. The wave takes about one second at every game speed. It is drawn over the shroud in the player's colour, as a bright front with a fading band behind it, for the player who fired the scan, that player's allies and observers. With the classic CPU world view the shroud still opens gradually, but no front is drawn.

Super weapon types with `Type=RadarScan` take three new keys. `RevealWaveSeconds=` sets the wave's length in seconds (0 to 3, default 1; 0 opens the disc at once as before). When the scan lands, the length becomes a number of game frames at the game speed in force on that frame, and that wave keeps it if the speed changes. `RevealWaveFrames=` gives the wave a fixed number of game frames instead (0 to 300), so its time on screen follows the game speed; it is not set by default. `RevealWaveLook=` picks the front: `Field`, the default, or `Ring` for a thin ring only. A scan in flight is kept in saved games.
