---
title: Unused original announcer lines speak at their events
category: feature
release: 26.12.3
targets:
- type: system
  id: audio-options
  effect: changed
---

Four original EVA and CABAL recordings that the game shipped but never spoke now
play at the events they describe. A player who surrenders hears "You have
resigned." instead of "You have lost.", and the other players hear "Player has
resigned." instead of "Player was defeated."; a player who drops out or is
defeated still hears the defeat lines. When low power switches off a base
defense, such as an Obelisk or a SAM site, "Base defenses offline." follows
"Low power." once per spell of low power. Outside the campaign, a Tiberium
lifeform (a visceroid) that comes into clear view brings "Tiberium lifeform
detected.", at most once every three minutes; campaign maps keep speaking their
own lifeform lines from their triggers. EVA and CABAL each speak their own
recording; a line with no recording in the side's speech archive is skipped.

The lines follow the New announcer lines toggle on the Audio page and play only
under the Definitive rules. They change only what is heard.
