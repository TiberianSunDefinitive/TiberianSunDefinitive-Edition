---
title: Check credits, power and Tiberium in the live out-of-sync test
category: fix
release: 26.11.12
targets: []
---

The checksum that players exchange during a network game now also covers every house's credits and stored Tiberium, its power output and drain, and the type and growth stage of the Tiberium on the map. A difference in the economy or in the ore is noticed when it happens, not later when it has moved a unit. The out-of-sync window and the sync report name the part that differed first (units, credits, power or ore) when the exchanged checksum can tell. The report also lists a digest of each part for the last 256 frames, and `tools/syncdiff/syncdiff.py` compares two reports on them.

The map's Tiberium is checked one sixty-fourth of the map per frame, so a difference in it shows within 64 frames. Players on a build without this check are refused at the start of the match, because their checksums would never agree.
