---
title: Firestorm mission maps restore original Westwood text briefings without custom voice-overs
category: feature
release: 26.12.3
targets:
- type: system
  id: campaign-progression
  effect: changed
---

When Firestorm shows the Earth mission selection map between campaign missions, it now restores the
bottom briefing panel using Westwood's original cut `[GDIBRIEF02]`–`[GDIBRIEF09]` and
`[NODBRIEF02]`–`[NODBRIEF09]` briefings from `MAPSEL01.INI`, expanding the briefing box when a text
wraps past three lines. Custom `FSMAP_*.wav` voice-overs remain disabled (`VoiceOver=` entries are
removed from `MAPSEL01.INI` and blocked in the loader), while base-game Tiberian Sun briefings and
voices are unchanged. Saves are unchanged.
