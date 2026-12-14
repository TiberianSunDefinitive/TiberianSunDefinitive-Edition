---
title: The service record, achievements, credits, key editor and the menu's windows open on the holotable
category: feature
release: 26.12.14
targets:
- type: key
  id: HoloShell
  effect: changed
---

When the main menu is a holotable, the service record, the achievements, the credits and the hotkey editor (opened from Options) open on it too, in the same style as Options and the skirmish setup. The menu crossfades into each page and back. Layouts, controls, key bindings and functions are unchanged. The selected tab, roll, pace, category, command and profile wear the same focus mark as on the menu: a dark row tinted toward the scheme's accent (GDI green, Nod orange) with an accent bar on its left edge, its label in white and its code, key and small value in the accent.

The windows that open over the holotable menu (the profile list, the version box and the message boxes) take the holotable's colours too, and stand on a solid fill so the menu does not show through them. The version box now opens over the menu instead of leaving it. A message box over one of these pages, including one opened from another page (the key editor's reset question), opens over the holotable the same way. The credits that roll after a campaign's last mission stay the flat page.

On these pages and windows, text too long for its place shrinks, then scrolls, instead of being cut with an ellipsis; so do button labels and an achievement description too long for its card (its last line scrolls). A name being typed shrinks to fit its field, then shows its end. Numbers that tick (the music player's time, the display-mode countdown, relay pings, the credits progress) keep their digits in fixed cells so they do not shift.

With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, the pages and windows are drawn flat as before. Only drawing changes: settings, records, profiles, missions, saves and replays are not affected.
