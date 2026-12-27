---
title: Compatibility and save games
summary: How OpenTS lists and loads save games, and which save games a build accepts.
category: compatibility-migration
source_files:
  - README.md
  - code/loaddlg.cpp
  - code/runidentity.h
  - code/saveload.cpp
  - code/savestamps.h
  - code/savever.cpp
related:
  - type: using
    id: project-status
---

OpenTS uses the English Tiberian Sun 2.03 release as its inherited data and behavior baseline.

Every save file's header carries the stamp of its save format. The game loads the saves of every OpenTS release from 0.1.0 up to its own; the load dialog marks one in an earlier format with `(old)`, and what that format does not hold takes its default. A save in a newer format does not appear in the list, and neither does one of the original Tiberian Sun; no converter is provided for them. The saves of a multiplayer match have a list of their own. A save that a [launch file](/formats/spawn-ini/#resuming-a-saved-game) resumes, or that is loaded during a match against other machines, has to be in the game's own format. A listed save that was not made in a campaign is marked with a `*` before its description.

While a mission or a skirmish is being played, the lists show only the saves of its [playthrough](/formats/save-games/#saves-of-one-playthrough). Saves made by 26.12.19 or an earlier release belong to none, so they are listed from the main menu only.

Development snapshots between two releases can share a stamp although their
layouts differ. Finish or abandon a game in progress before replacing a
development snapshot.

The game is a 64-bit program. It loads saves made by the earlier 32-bit builds,
but a 32-bit build cannot load a save made by the 64-bit game. The two cannot
play together either: every machine in a match must run the same version on the
same architecture.
