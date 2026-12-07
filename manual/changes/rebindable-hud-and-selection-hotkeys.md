---
title: Rebindable HUD shortcuts, selection commands, and modifier keys
category: feature
release: 26.12.5
targets:
  - type: command
    id: SidebarTab1
    effect: added
  - type: command
    id: SidebarTab2
    effect: added
  - type: command
    id: SidebarTab3
    effect: added
  - type: command
    id: SidebarTab4
    effect: added
  - type: command
    id: VisualMode
    effect: added
  - type: command
    id: ToggleScoreboard
    effect: added
  - type: command
    id: HarvestObject
    effect: added
  - type: command
    id: RepairObject
    effect: added
  - type: command
    id: SellObject
    effect: added
  - type: command
    id: PrimaryObject
    effect: added
  - type: command
    id: PowerObject
    effect: added
  - type: command
    id: fixed:options-menu
    effect: removed
  - type: command
    id: fixed:map-zoom
    effect: removed
  - type: command
    id: fixed:sidebar-tabs
    effect: removed
  - type: command
    id: fixed:waypoint-mode
    effect: removed
  - type: command
    id: fixed:visual-mode
    effect: removed
  - type: system
    id: sidebar
    effect: changed
  - type: system
    id: v2-hud
    effect: changed
  - type: format
    id: keyboard-ini
    effect: changed
---

Previously hardcoded shortcuts for opening the options menu, switching sidebar tabs (`Q`, `W`, `E`, `R`), toggling waypoint mode (`Z`), toggling Modern HD/Classic visual mode (`F11`), and toggling radar/scoreboard (`Tab`) are now registered hotkey commands (`SidebarTab1`–`SidebarTab4`, `WaypointMode`, `VisualMode`, `ToggleScoreboard`, and `Options` keeping its forced `Escape` binding, freeing `Space`). Five new selection commands (`HarvestObject` on `I`, `RepairObject` on `Y`, `SellObject` on `U`, `PrimaryObject` on `P`, and `PowerObject` on `O`) and the `[Modifiers]` keys (`ForceMove`, `ForceAttack`, `Select`, `QueueMove`) can also be rebound in the Hotkey options screen, and commands saved unbound (`=0`) in `KEYBOARD.INI` stay unbound instead of reverting to defaults on reload.
