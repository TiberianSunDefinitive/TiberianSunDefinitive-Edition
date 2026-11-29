---
title: New EVA and CABAL announcer lines
category: feature
release: 0.2.0
targets:
- type: system
  id: audio-options
  effect: changed
---

EVA and CABAL speak new lines for events that had only a text message or a
generic line: King of the Hill, Sole Survivor, the truce, Orbital Drop, Tiberium
Spikes, spy infiltration, rival super weapons, the Hunter-Seeker, team beacons,
observers, the World Domination Tour, upgrade slots and cheats. They also
announce garrisoning and abandoning a civilian building, a lost or attacked
garrison, tech structure captures, losses and attacks, a captured or destroyed
construction yard, war factory or refinery, the last structure standing, attacks
on base defenses, power restored, unit promotions, and lost harvesters, MCVs and
engineers. CABAL also gets the "Drop pods available" line the original Firestorm
archives lack. Both announcers use the same plain wording. The lines are
synthetic voices made for this edition, played from `Speech\EVA` and
`Speech\CABAL`; a line without a file stays silent.

The Audio page of the options screen has a New announcer lines toggle in the
Voices group. `ExtendedAnnouncer` in the `[Audio]` section of `SUN.INI` stores it;
without the key it is on. Turned off, the game speaks only its original lines.
