---
key: IronCurtainRechargeTime
scope: global-rules
summary: "Iron Curtain recharge time in minutes between activations for each house."
when_omitted:
  kind: value
  value: "11"
---

Parsed as minutes and multiplied by `900` frames per minute (default `9900` frames). A value of `0` grants instant recharge. Negative or non-finite values are ignored and leave the previous setting intact; very large values clamp to `INT_MAX`.
