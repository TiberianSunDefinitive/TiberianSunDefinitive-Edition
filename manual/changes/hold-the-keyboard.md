---
title: The game holds the keyboard while it is in front
category: feature
release: 26.12.13
targets:
- type: key
  id: HoldKeyboard
  effect: added
---

While the game window is in front, its Ctrl, Alt and function-key combinations go to the game instead of to Windows or to hotkeys other programs registered, Windows-key shortcuts and the Windows key alone do nothing, and F10, Alt and Alt+Space no longer open the window menu. Alt+Tab, Ctrl+Alt+Del, Ctrl+Shift+Esc, Alt+F4, Win+L, Win+Tab, input language, HDR and the accessibility shortcuts still work, and so does typing into a text field. The Controls options page has a row for it (`HoldKeyboard` in `[Options]` of `SUN.INI`, on without the key). The hold ends as soon as the game loses the front, and nothing is changed in the system's settings.
