---
title: Debrief a campaign mission on a v2 screen, won or lost
category: feature
release: 0.2.0
targets:
- type: system
  id: campaign-progression
  effect: changed
---

A finished campaign mission now ends on the v2 debrief at the play resolution, dressed for the player's side like the mission briefing: GDI gets the **Mission debrief** from EVA in amber, and Nod gets the **Mission report** to CABAL in red. It shows whether the mission was accomplished or failed, the mission's number and name, the difficulty and the mission time. Below that are the old score screen's figures: the efficiency rating with the forces preserved and funds retained that make it up, the credits left, and losses on each side. The debrief adds starting funds, credits harvested and spent, and new units, kills and structures for the player's side and for hostile forces. Beside them are the army value graph and key moments from the skirmish score screen, and the best scores list.

A won mission goes on with **Continue** or Enter to map selection or the next mission, as before. A won mission's rating still goes into the best scores (`HALLFAME.DAT`), now under the player's profile name, so the old prompt for a name is gone. A lost mission offers **Retry mission** (Enter) or **Main menu** (Esc) in place of the old "replay?" question. A mission set to skip the score screen still skips it. The old 640 by 400 score screen and the replay question are still used when the v2 screens cannot draw.

"New units" and "new structures" count everything a side gained after the mission began, including reinforcements as well as what it built. Kills and losses are counted for every house, with neutral houses on the hostile side, as the old casualty graphs counted them.
