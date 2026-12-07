---
key: TargetLasers
scope: client-settings
label: Targeting lasers
when_omitted:
  kind: value
  value: "no"
---

Read from `[Options]` in `sun.ini`. When disabled (the default), units equipped with `TargetLaser=yes` in `RULES.INI` (such as the GDI Titan, Hover MLRS, and Mammoth Mk. II) do not start `TargetingLaserTimer` or draw the brief red `Draw_Target_Laser()` beam line when acquiring targets. Turning it on in Options (`Interface` -> `Units` -> `Targeting lasers`) restores the laser visual on the next shot, and turning it off clears any active beams immediately. Render-only and does not affect multiplayer sync or saves.
