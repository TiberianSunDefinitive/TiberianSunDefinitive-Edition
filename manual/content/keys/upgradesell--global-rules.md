---
key: UpgradeSell
scope: global-rules
label: "Sell one upgrade"
see_also: [UpgradeSellRefund, UpgradeSellable]
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]`. With `yes`, in sell mode, a click on one installed upgrade of your own host whose type has [`UpgradeSellable=yes`](/keys/upgradesellable/) sells just that upgrade and keeps the host; a click anywhere else on the host sells it with all its upgrades, as before. The freed slot can be built into again. `no` keeps the original behaviour: only the whole host is sold. The Definitive rules set `yes`. It changes the simulation, so every player in a match needs the same rules.
