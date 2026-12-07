---
title: Targeting lasers options toggle
category: feature
release: 26.12.4
targets:
- type: key
  id: TargetLasers
  effect: added
---

Added the `Targeting lasers` switch (`[Options] TargetLasers`, off by default) under Interface -> Units to control whether units with `TargetLaser=yes` draw brief red `Draw_Target_Laser()` beams when firing. Turning it off suppresses the beam locally and clears active lasers immediately without affecting simulation sync or saved games.
