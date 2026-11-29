---
title: Compatibility and save games
summary: How OpenTS lists and loads save games, and which save games a build accepts.
category: compatibility-migration
source_files:
  - README.md
  - code/loaddlg.cpp
  - code/saveload.cpp
  - code/savever.cpp
related:
  - type: using
    id: project-status
---

OpenTS uses the English Tiberian Sun 2.03 release as its inherited data and behavior baseline.

Every save file's header carries an internal version stamp. The load dialog lists a save when its stamp matches the version the current build expects, or when it is an OpenTS 0.1.0 save (those entries are marked `(old)`). Files with any other stamp do not appear, and the multiplayer network save file is never listed. A save that reaches the engine without passing through the dialog is checked the same way. A listed save that was not made in a campaign is marked with a `*` before its description.

OpenTS 0.1.0 saves load under 0.2.0 by skipping members that were added later.
Vanilla Tiberian Sun saves still do not load, and no converter is provided for them. Development
snapshots within one cycle share a version stamp, so a save from an older
snapshot can appear in the list even though its stored layout may not match the
one the running snapshot reads. Finish or abandon a game in progress before replacing a development
snapshot.

The game is a 64-bit program. It loads saves of its version cycle made by the
earlier 32-bit builds, but a 32-bit build cannot load a save made by the 64-bit
game. The two cannot play together either: every machine in a match must run
the same version on the same architecture.
