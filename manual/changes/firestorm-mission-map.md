---
title: Firestorm campaigns show the mission selection map
category: feature
release: 26.11.8
targets:
- type: system
  id: campaign-progression
  effect: changed
---

After a won Firestorm mission the campaign now shows the mission selection map, as the Tiberian Sun
campaigns do, instead of going straight to the next mission's briefing. Every Firestorm map sets
`SkipMapSelect=yes`; the new options row "Firestorm mission map" (Gameplay,
`[Options] FirestormMissionMap=`, on by default) overrides that for Firestorm only. With the row off
the campaign goes directly to the next mission as before. The base game's own skips (Chem Lab, GDI 9B)
are unchanged. Both Firestorm campaigns are linear, so the map offers one mission and lists the ones
already won. Each mission has a short briefing of two to four sentences, typed on the map. The GDI
briefings and Nod briefings 2 to 4 are also read aloud by EVA and CABAL from `Speech\EVA\FSMAP_GDI<nn>.wav`
and `Speech\CABAL\FSMAP_NOD<nn>.wav` when "New announcer lines" is on. CABAL turns on the Brotherhood in
Nod mission 5, so from that map on the Nod screen is headed "Field relay" and its briefings have text
only. The briefings are the `Description=` and `VoiceOver=` keys of a loose `MAPSEL01.INI` in the game
folder, which takes the place of the one inside `EXPAND01.MIX`. If the shell cannot draw the map, the
campaign advances to the single mission offered. Saves are unchanged.
