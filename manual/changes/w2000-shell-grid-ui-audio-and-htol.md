---
title: Shell backdrop grid, UI feedback sounds, color dropdowns, HTOL demo toggle, PNG screenshots, and HD cameos
category: feature
release: 26.12.6
targets:
  - type: key
    id: HtolDemo
    effect: added
  - type: system
    id: v2-shell
    effect: changed
  - type: system
    id: developer-mode
    effect: changed
---

Polishes the Definitive Edition v2 shell, developer tools, and visual/audio presentation:

- Draws a subtle 2:1 isometric diamond backdrop grid behind shell menus and adds UI navigation feedback sounds (`ui_select.wav`, `ui_rollover.wav`, `ui_back.wav`, `ui_toggle.wav` from `EXPAND99.MIX`).
- Replaces cycling seat color controls with a color-swatch dropdown overlay across Skirmish, CnCNet, and LAN rooms (`Esc` closes open dropdowns), lets observers cycle bot factions, and permits launching solo 1-human skirmishes (`TotalPlayers >= 1` when not observing).
- Adds `[Developer] HtolDemo` (`no` by default) to the Developer options page so `HTOL.INI` fixed-wing/airstrip demo rules can be toggled interactively in Skirmish matches alongside `-HTOL` benchmark runs.
- Writes screenshots (`Screenshots/SCRNnnnn.png`) directly in PNG format, adds `ArtINI` `NodCameo=` overrides with PNG/PCX cameo fallback lookup by stem, installs Wave 2000 HD cameos (`GATEICON`, `GAT2ICON`, `CSPYICON`, `ELCDICON`), and pairs Juggernaut `Jugg90mm` spatial audio (`jugger2.wav`).
