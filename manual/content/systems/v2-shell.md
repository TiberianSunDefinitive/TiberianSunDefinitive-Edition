---
title: Menu screens
summary: "The full-screen menus the game opens on, their options pages, and the settings the options screen keeps in SUN.INI."
category: interface-controls
keys: []
related:
  - type: system
    id: cncnet-lobby
  - type: system
    id: achievements
  - type: system
    id: player-statistics
  - type: system
    id: credits-screen
  - type: system
    id: world-domination
---

The holotable groups Campaigns, World Domination Tour, Skirmish, Multiplayer and Options above Saves, Statistics and Achievements. Select a row to see its shortcuts and current information. The classic menu calls Saves the Archive. Both menus include Quit. World Domination Tour is available only when Firestorm is installed. A Join a friend entry appears while a Discord invitation is waiting. The Skirmish and room setups choose the game a match is played as: Tiberian Sun or Firestorm. A host's choice reaches the guests with the room's other rules, and each place remembers its own last choice. House colour seats in Skirmish, CnCNet, and LAN rooms open a colour-swatch dropdown overlay (closed with `Esc` or selecting a colour), and shell screens sit over a slowly scrolling 2:1 isometric diamond grid with edge-vignette attenuation and UI navigation sounds (`ui_select.wav`, `ui_rollover.wav`, `ui_back.wav`, `ui_toggle.wav`).

## Options pages

The options screen, opened from the main menu or over a match, groups each setting on one page: Game, Video, Audio, Interface, Controls, Accessibility, Online and Developer. The Game page holds game speed, automatic placement of upgrades, saving and the cheats. Cheats are set before a match; a match takes them once when it starts, and the in-game options screen shows them read only. The Video page spans two pages (`PAGE 1 / 2` / `PAGE 2 / 2`): Page 1 holds Display (with the frame rate cap), High Dynamic Range, Shroud and World and Effects, and Page 2 holds Animation and Destruction. Resting the pointer on a row shows what it changes, in a box under the row's column or, where the column is full, at the foot of the page. The Interface page includes the `DISCORD` group (`Discord status`, `Discord invites`, Discord account connect/disconnect and bridge status when installed, and any Windows compatibility shim warning blocking the Discord overlay). The Developer page (enabled with `[Debug] Developer=yes`) holds render-only visual scales, diagnostic toggles, `HTOL demo` (testing the `HTOL.INI` skirmish overlay), and the `TEST & NET BENCHMARK` group (`Net profile` selector, `RUN SUITE`, and `VIEW REPORT` opening a scrollable benchmark report modal and writing `Debug\DEVBENCH_REPORT.TXT`).

## Accessibility page

The Accessibility page keeps its settings in `SUN.INI` under `[Accessibility]`. They change only what the local player sees and presses; none of them reaches a save, a recording or the network. They cover the reduction of lightning flashes, screen shake, the health bar display, the colour and keys of the build grid, menu video static, and the caption and chat speech settings. Screen shake defaults to off. With cutscene captions on, a movie that has a caption file shows its text over the picture. With announcer captions on, each line spoken by EVA, CABAL or a scripted mission voice also shows as text at the bottom centre of the battlefield, with the speaker's name. Chat speech reads the chat lines other players send, and chooses its voice by language.

## Menu video

The video behind the main menu's pages plays muted stretches taken from random places in the cutscene files in the game's `cutscenes` folder. The EVA and CABAL logo in the header shows the side's colour at its left edge while it speaks.

## Vehicle idle animations

A vehicle that has stood idle in view for 12 seconds now and then moves on the spot: subtle motions every 30 to 45 seconds, and a character piece every 3 to 5 minutes, one at a time on screen. The motions are drawn only, so the game plays the same with them on or off. `[Video] VehicleIdleAnimations=` chooses `All`, `Subtle` or `Off`, and the Animation group of the Video page has a row for it. `IDLEANIM.INI` in the game folder sets the rates and which unit types play which motions; without it a built-in table applies.
