---
title: The Chat button opens a chat panel that also works in Skirmish
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-hud
  effect: changed
---

The Chat button on the v2 command bar opens a panel with the log of everything said and announced this game and a line at the foot to type in. Enter sends, Escape or a click outside closes, and the wheel and Page Up and Down scroll. In Skirmish and the campaign the line is added to the log as your own message; in network games it is sent to everyone, or with Tab to your team, and observers reach only other observers. The ChatLog command (Ctrl+L by default) opens and closes the same panel, and the chat hotkeys open it where there is no network game.
