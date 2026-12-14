---
title: The mission record, cutscene archive and load list open on the holotable
category: feature
release: 26.12.14
targets:
- type: key
  id: HoloShell
  effect: changed
---

When the main menu is a holotable, the pages opened from its campaign page open on it too, in the same style as Options and the skirmish setup: the mission record of a campaign, the campaign cutscene archive and the list of saved games to load. The menu crossfades into each page and back. Layouts, controls, key bindings and functions are unchanged. The mission record wears the colours and emblem of its side, and the cutscene archive those of the campaign tab in view. The selected mission, cutscene, save and tab wear the same focus mark as on the menu: a dark row tinted toward the scheme's accent (GDI green, Nod orange) with an accent bar on its left edge, its label in white and its code, key and small value in the accent. Mission, place and save names too long for their place shrink, then scroll, instead of being cut with an ellipsis. A cutscene played from the archive still plays full screen, and the archive comes back on the holotable when it ends. Loading a game hands over from the holotable as starting any other game does.

On the menu's top bar, the W3N news box is now exactly as tall as the status box beside it, with its progress line on its bottom edge, and keeps the same gap to that box whatever the profile name.

With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, the pages are drawn flat as before. Only drawing changes: settings, missions, saves and replays are not affected.
