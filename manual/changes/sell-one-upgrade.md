---
title: One Upgrade Center plug or Component Tower weapon can be sold alone
category: feature
release: 26.12.14
targets:
- type: key
  id: UpgradeSell
  effect: added
- type: key
  id: UpgradeSellRefund
  effect: added
- type: key
  id: UpgradeSellable
  effect: added
---

Under the Definitive rules, in sell mode, the plug-in or weapon under the cursor on your own Upgrade Center or Component
Tower rises a few pixels off its place in a slow pulse and, in the GPU world view, turns partly see-through (down to
about half), so the bare socket shows through it; in Classic 1999 it only rises. A click on it sells just that upgrade and keeps the structure, for a quarter of the upgrade's cost
(a normal sale pays back half). A click anywhere else on the structure sells it with all its upgrades, as before.
The freed slot can be built into again, so an upgrade can be changed by selling it and building another. When an
Upgrade Center's older plug is sold, the newer one moves into the freed socket and is lowered into it. A superweapon
whose plug is sold is lost with its charge unless another plug still grants it; a Threat Rating Node sold is gone for
the match. The power plant's turbines are still sold only with the plant. Rules keys: `[General] UpgradeSell=`,
`UpgradeSellRefund=` and `UpgradeSellable=` on the host type.
