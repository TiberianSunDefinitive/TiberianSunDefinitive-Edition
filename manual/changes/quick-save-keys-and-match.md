---
title: Quick save and quick load bound by default and tied to the match
category: feature
release: 26.12.13
targets:
- type: command
  id: QuickSave
  effect: changed
- type: command
  id: QuickLoad
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
---

Quick Save is bound to F2 and Quick Load to F4 unless those keys or commands are already
bound; both can be changed on the hotkeys screen. Quick Load now restores only the quick save made
in the running match. A quick save left by another match or an earlier launch is not loaded, and
the message list says no quick save was made in this match. Starting a mission, restarting it,
starting a skirmish or loading any other save begins a new match; loading the quick save keeps the
match it belongs to, so it can be loaded again. Both still act only in single-player games.
