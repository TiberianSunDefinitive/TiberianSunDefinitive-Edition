---
title: Play HD MP4 sidebar cutscene rerenders cleanly in the v2 HUD viewport
category: feature
release: 26.12.9
targets:
  - type: system
    id: v2-hud
    effect: changed
  - type: system
    id: rendering
    effect: changed
---

Adds native Media Foundation and DirectSound MP4 playback (`mp4movie.h`, `mp4movie.cpp`, wired through `vqa.cpp`, `movie.cpp`, and `movies.cpp`) for rerendered cutscenes installed under `cutscenes\Rerender\`, falling back to legacy VQA files when absent or when `[Debug] MovieParity` is active. In solo play, the v2 HUD transmission viewport (`Tx_Dress` in `hud.cpp`) scales proportionally with the tactical viewport rather than capping HD clips to `60%` or `1.0x`.
