---
title: Organize mixed unit groups by combat role on open-ground move orders
category: feature
release: 26.12.4
targets:
- type: key
  id: GroupMoveFormation
  effect: changed
- type: key
  id: MovePreview
  effect: changed
---

With `GroupMoveFormation=yes`, ordering two or more units to open ground ranks them deterministically into
four tiers from the clicked cell back toward the group's direction of approach: heavy assault units in front,
skirmishers, infantry, and light recon behind them, long-range fire support (`Category=LRFS`, long minimum
range, or long primary weapon range) in the third band, and utility or unarmed units in the rear. Within each
tier, units are ordered left-to-right perpendicular to travel so tracks do not cross, only identical tiers fold
into tight stacks, and `MovePreview` shows the exact formation cells that releasing the button issues.
Saves and network matches remain deterministic.
