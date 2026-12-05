---
title: The weather moves to the game clock side of the HUD clock
category: fix
release: 26.12.3
targets:
- type: system
  id: v2-hud
  effect: changed
---

The weather word no longer sits above the local time, where it read as the weather on this computer's clock. On the
game clock the word DAY or NIGHT is gone: the sun or moon picture stays, and the weather (clear, blizzard, an
environment's own event, and so on) is written where DAY or NIGHT stood, above the game time. The local time stands
alone on the right. With the match timer showing, the face is labelled MATCH as before, and the weather and its
forecast are in the timer's tooltip. The forecast (the next change and how far off it is) and the moon phase are in
the tooltip of either face.
