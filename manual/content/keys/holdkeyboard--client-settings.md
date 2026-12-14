---
key: HoldKeyboard
scope: client-settings
label: "Hold the keyboard"
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Options]`. With it on, while the game window is in front, every Ctrl, Alt and function-key combination goes to the game instead of to Windows or to another program's registered hotkey, Windows-key shortcuts do nothing, the Windows key alone does not open Start, and F10, Alt and Alt+Space open no window menu. Ctrl+Esc and Alt+Esc reach the game as Esc. Never held: Ctrl+Alt+Del, Alt+Tab, Ctrl+Shift+Esc, Alt+F4, Win+L, Win+Tab, Win+Space, Win+Alt+B, Win+Ctrl+Shift+B, the accessibility shortcuts (Narrator, Magnifier, on-screen keyboard, Win+U, colour filters), Print Screen, media and volume keys, keys typed into a text field, and the `[Modifiers]` keys the game reads directly. The hold ends at once when the window loses the front, is minimised, stops responding for a second, or the game exits or crashes; it is never active in a benchmark, background or picture run, under a debugger or in the map editor. Nothing is written to the registry or to the accessibility settings, so the sticky, filter and toggle keys prompts still appear. The Controls options row "Hold the keyboard" writes it back to `sun.ini`.
