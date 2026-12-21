---
key: UseBridgeHealth
scope: global-rules
summary: "Enables cumulative per-cell bridge health counters instead of random rolls against `BridgeStrength`."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, wall-destroying hits reduce each cell's `BridgeHealth` counter (bootstrapped from `BridgeStrength` and scaled by `BridgeArmor`). Reaching `0` triggers one damage step and resets the counter to `BridgeStrength`. Bridge repair clears damaged counters back to full strength. When omitted or `no`, stock random rolls and RNG draws apply unchanged.
