---
title: The random map generator panel reports what it does and keeps your setup
category: fix
release: 26.12.14
targets:
- type: system
  id: map-generation
  effect: changed
---

The skirmish screen's map generator says "GENERATING MAP" under its progress
ring and in its status line alike, then "DRAWING PREVIEW" for the last stretch,
and the ring now reaches 100 % instead of stopping at 95 %. The map on show
stays, dimmed, under the ring while the next one is built. Clicks and keys made
during a build are dropped instead of landing wherever the cursor is
afterwards, and the Up and Down keys no longer change the map hidden behind the
generator. A preview build no longer closes computer seats: the seats are
fitted to the map when the generator closes, and PLAY refuses a map with too
few starts as before. GENERATE is greyed while the map on show already matches
the settings (unless the size is too slow for live preview). Saved, deleted
and loaded messages, a refused PLAY, and a map whose starts could not be placed
("ONLY k OF n STARTS FIT - TRY ANOTHER SEED") now show in the generator's
own status line only, and none is left at the foot of the screen after CLOSE;
SAVE and DELETE say why when greyed. The Veinholes slider shows
OFF on Tundra and Taiga, where it does nothing. The seed can be typed: click
the number, type 0 to 65535 and press Enter; the mouse wheel turns it the same
way as the other pickers, and no preview is built while a seed is being typed. The generator's settings are kept in the skirmish
profile and come back after a restart. A map saved under a name another saved
map has is numbered, and the suggested name includes the player count.
Closing the generator picks the map you had before again unless a map was
built that you asked for (GENERATE, PLAY, a load) or that was built live after
you changed a setting, or you saved one; changing a setting and closing before
any build also gives the earlier map back. The symmetry label warns when an odd player
count leaves one start without a mirrored twin, and the preview's footer shows a
generated map's seed instead of its working file name.
