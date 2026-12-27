---
key: SuspensionBridgeShare
scope: tile-controls
label: Suspension bridge share
when_omitted:
  kind: value
  value: "0"
---

In the Pacific Northwest theater, the random map generator can try a suspension bridge at eligible two-lane crossings. Set `SuspensionBridgeShare=50` under `[General]` to try that design at roughly half of those sites. If it does not fit, the generator tries the ordinary bridge. Set the value to `0` to skip suspension bridges.
