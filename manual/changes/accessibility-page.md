---
title: Add an Accessibility page to the options screen
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The options screen has a new ACCESSIBILITY section, in the game's settings as well as the main menu's. Its settings are kept in `SUN.INI` under `[Accessibility]`, apart from the gameplay options, and change only what the local player sees and presses; none of them reaches a save, a recording or the network.

- **Cursor size** (Auto, 1x to 4x), **Message text background** (off or black), **Menu video scanlines** and **Menu video static** (Full, Reduced, Off) are rows for settings that existed only as `SUN.INI` keys (`[Video] CursorScale`, `[Options] TextBackgroundColor`, `MenuScanlines`, `MenuNoise`).
- **HUD colour** (House or Faction, `[Accessibility] HudColour`) and **Build grid keys** (`HudGridKeys`) replace the keys the HUD used to read once from `[Options]`. The old keys are still read when the new ones are absent, and the HUD now follows the rows at once.
- **Reduce flashes** (Full or Reduced, `ReduceFlashes`): Reduced draws lightning flashes at half the brightness with a slower rise and a longer fade. The storm, the thunder and the timing are unchanged.
- **Screen shake** (`ScreenShake`): off stops the ion cannon's jolt being drawn.
- **Health bars** (Default, Damaged, All visible, `HealthBars`): Damaged also shows bars on wounded own and allied vehicles, aircraft and buildings. All visible shows a bar on every visible object on the surface, enemies and full health included, in multiplayer as well; a unit travelling underground shows none. It changes only what is drawn on this machine.
- **Menu video static** `Reduced` (`MenuStatic=Reduced`) replaces the static burst between feed stretches with a short dim and fade. In every mode the static shown while the next stretch is still loading now stops after 1.5 seconds.

When the page fills a column it continues on a second screenful, reached with the PAGE button in the footer.
