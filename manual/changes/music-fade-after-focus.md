---
title: Music fades are kept when you switch away from the game
category: fix
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
---

Switching to another window and back while a score was fading in, for example during the fade between two tracks, brought the new score back at full volume at once; it now comes back at the level it had reached and finishes the fade. A score that was fading out when you switched away came back at full volume and played to its end; it is now left out and the next score, or the silence that was replacing it, follows. The same applies when low power pauses the music. The dip under an announcer line that was cut by the switch is released at once, so the music never returns lowered for a line that is no longer playing.
