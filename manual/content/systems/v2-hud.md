---
title: Command bar and heads-up display
summary: "The new in-match command bar, its chat panel, and the dropship bay panel Orbital Drop adds."
category: interface-controls
keys: []
related:
  - type: system
    id: chat
  - type: system
    id: sidebar
  - type: system
    id: starting-forces
---

## Chat panel

The Chat button on the command bar opens a panel with the log of everything said and announced this game and a line at the foot to type in. Enter sends, Escape or a click outside closes, and the wheel and Page Up and Down scroll. In a skirmish or a campaign the line is added to the log as your own message. In a network game it is sent to everyone, or to your team with Tab, and observers reach only other observers. The `ChatLog` command opens and closes the same panel.

## Dropship bay

In Orbital Drop each player chooses what their dropships carry. The bay panel shows two ships of eight seats and eight tons each and a catalog of GDI units with their weight and price. Clicking a unit buys it into the chosen ship at once, and clicking a seat unloads it for a full refund. Heavier units unlock with later waves, presets fill a ship in one click, and a wave's cargo is fixed for the last 10 seconds before it launches. Hold keeps a due wave at the bay. With Standard Waves on, an empty bay sends the wave's standard manifest.

Before the first wave the bay opens in the middle of the battlefield and the match waits until every player has launched; a network game launches anyway after 45 seconds. During the match the bay is a drawer at the left edge, opened with its tab or the `DropshipBay` command, and the game keeps running. The catalog, unlock waves, limits, presets, lock time and countdown are set in `DROPSHIP.INI`.

## Opening truce timer

In game modes with an opening ceasefire (such as Siege), the top-edge strip in the hill-tracker slot shows `CEASEFIRE` alongside the remaining `M:SS` countdown and a progress bar (turning amber at `1:00` or below and flashing red/white inside the final 10 seconds), then flashes `WEAPONS FREE` for 8 seconds after the truce ends before hiding.
