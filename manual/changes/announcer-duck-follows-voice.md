---
title: The announcer duck follows the voice, with a Duck amount setting
category: feature
release: 26.12.13
targets:
- type: system
  id: audio-options
  effect: changed
- type: key
  id: AnnouncerDuckAmount
  effect: added
- type: key
  id: SpeechDuck
  effect: removed
---

The dip in music, effects and ambient sound under an EVA or CABAL line now follows what you hear. It starts as the voice becomes audible and lets go as soon as the voice stops, instead of starting the moment a line is queued and lasting through the second of waiting before it, the silence at the start and end of each recording, and a hold after it. A line that is queued but not yet playing, or that has no recording, no longer dips anything. The drop takes 0.08 seconds and the level comes back over 0.4 seconds; it stays down between two lines when the second is already waiting and its voice follows within a second, and pauses of up to a second between words or sentences inside a line do not let it go. The mission briefing voice on the map screen is followed the same way.

A new Duck amount slider beside Duck for announcer in the audio options sets how far the level dips, from none to the full 8 dB (the default, as before; unit voices dip by 3 dB at the full setting). It is stored as `AnnouncerDuckAmount` (0 to 1) under `[Audio]` in SUN.INI.

With Duck for announcer off, nothing dips at all. The ambient layer used to drop to half its level whenever EVA or CABAL spoke when the option was off; that dip is gone, and the `SpeechDuck` key of `SPATIAL.INI` is no longer read.

The two settings also govern the dip while an incoming transmission or a radar movie plays, which used to halve the game's sound (music, EVA and effects, about 6 dB) whatever the options said. With Duck for announcer off, a transmission or a radar movie lowers nothing. With it on, Duck amount sets the depth of that dip the way it sets the announcer duck, in decibels: at the full setting it is the half level of before, at half the setting about 3 dB, at none nothing. When the dip starts and ends is unchanged.
