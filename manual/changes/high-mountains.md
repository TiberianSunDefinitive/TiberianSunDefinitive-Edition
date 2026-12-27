---
title: Add Pacific Northwest high mountains and glaciers engine support
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Adds engine support for the Pacific Northwest high mountain massifs and glaciers (`PMount49..114`, wave 8400):

- Raises the upper `MapBounds::SCENERY_REACH` constant to `540 px` while clamping legacy `<= 16`-cell upper margins strictly to `312 px` so existing maps keep their exact view bounds.
- Passes each map's actual upper scenery reach into `RMGEdge::Is_Seen` so non-massif map edge woods do not change.
- Reads `[Mountains]` keys `PeakChance` (default `0`), `PeakCascadesWeight` (`40`), `PeakOlympicsWeight` (`35`), and `PeakGaribaldiWeight` (`25`) from the theater control file.
- Adds `RMGMountain::Kind::PEAK` and `code/rmgpeaks.h` covering the 41 populated tiles across `cascades` (13 tiles), `olympics` (14 tiles), and `garibaldi` (14 tiles), cleanly handling the 25 sparse gaps inside `49..114`.
- Selects at most one massif on non-symmetric Pacific Northwest random maps (`Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT`) using its own deterministic RNG stream, raising the upper margin to `25` cells only when wanted and a family's required tiles are loaded.
- Places the selected massif across the upper edge with its summit 14 rows beyond the first playable row on uniform bare ground (`summit + ground <= 35`), without displacing water, keeping 14 cells from starts, 8 from Tiberium fields, and 6 from ways/other ranges, verifying start connectivity, keeping at most 2 legacy giants beside it and none in front, and suppressing map trees (undergrowth only) in columns `-39..39` beyond the upper edge.
- Assigns unused terrain surface kind `30` (`GpuGroundLook::PEAK_STRIP_KIND`) to raised extra strips of `MountainSet` places `>= 49` so `fs_gputerrain.sc` skips `Face_Frame` and `Sun_Face_Cover`/`Sun_Fall_Cast` on their painted lighting, leaving ground diamonds and `PMount1..48` unchanged.
- Bumps `RMG_OUTPUT_REVISION` from `26` to `27`.
