---
title: Draw achievement badges as plates with the new filled glyphs
category: feature
release: 26.12.14
targets:
- type: system
  id: achievements
  effect: changed
---

Achievement badges use the filled icon style of the HUD: each glyph is a solid shape with cut-out details, chosen in
the achievement icon rounds of December 2026. The medal behind the glyph is now a plate with 45-degree corners in
place of the disc, in the same tier colours. The change applies wherever a badge appears: the achievement cards (on
the holotable and on the flat page), the unlock notice in a match, the "earned this match" panel of the score and
debrief screens, and the menu's list of the latest achievements. Achievements with the MEDAL glyph now show a medal
instead of a plain ring and dot. FACTORY is a factory hall with a chimney, and the 18 glyphs share one hand.

A locked badge is a dark plate with the glyph in grey; it no longer has an outline ring. A sealed (hidden) badge
is a dark plate with a padlock from the same set. The tier legend at the head of the achievements screen draws its
chevrons and star on plates too. The medals of the mission record are unchanged.

The drawing data is generated from the set's file by `tools/ach_icons/make_ach_icons.js` into `code/achicons.h`, so
a later change to one glyph, such as choosing another FACTORY candidate with `--use FACTORY=b`, is a change of data.
Achievement logic, unlock state and the profile files are unchanged.
