---
title: Restore the Cyborg Commando ambush in Firestorm GDI 06
category: fix
release: 26.12.4
targets: []
---

In Firestorm GDI mission 06 ("Escape from CABAL", `FSGDI06.MAP`), attacking the CABAL Core (`0B21EA00` / `0B21EF70` "Commando Raid") starts enabled instead of dormant behind `Out of Base`, wakes the dormant Cyborg Commando (`Group=0`) if it has not woken yet, assembles the `Commando` team (`0B21CDD0`, `Max=1`) in `Ambush` (`11,13`, wait until discovered), and displays tutorial line `316` ("Cyborg Commando online. Retaliation protocols initiated."). Once discovered by player forces, `TMISSION_DO` keeps the Cyborg Commando on `Hunt` rather than reverting it back into `Ambush` when idle.
