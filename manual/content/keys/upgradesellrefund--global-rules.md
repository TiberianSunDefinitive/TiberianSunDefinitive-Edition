---
key: UpgradeSellRefund
scope: global-rules
label: "Sell one upgrade refund"
see_also: [UpgradeSell, RefundPercent]
when_omitted:
  kind: value
  value: "25"
---

Read from `[General]`. The percent of an upgrade's cost paid back when it is sold alone with [`UpgradeSell=yes`](/keys/upgradesell/); clamped to `0` to `100`. A normal sale of a whole structure pays [`RefundPercent`](/keys/refundpercent/) as before. It changes the simulation, so every player in a match needs the same rules.
