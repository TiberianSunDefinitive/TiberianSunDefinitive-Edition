---
title: Brief a campaign mission while it loads, and wait for the player
category: feature
release: 0.2.0
targets:
- type: system
  id: campaign-progression
  effect: changed
---

A campaign mission now plays its intro and briefing movies first and then opens the v2 mission briefing, which loads the mission behind it. The briefing shows the mission's name over a still from its briefing movie, the objectives, a preview of the map, the player's tech level and the difficulty, and a gameplay tip. Once loading is done, it waits for **Begin mission** or Enter, and **Replay** shows the briefing movie again. It replaces the objectives page that came up when a mission had no briefing movie.

The still is the clearest frame of the movie as it plays. It is kept in `Cache\Stills`, so a mission played again shows it even if its movie is skipped. The map preview is drawn from the loaded map and kept with the other previews.
