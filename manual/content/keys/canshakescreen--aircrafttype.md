---
key: CanShakeScreen
scope: aircrafttype
label: "Allow destruction screen shake"
see_also: ["ShakeScreen", "ShakeScreenMinX", "ShakeScreenMaxX", "ShakeScreenMinY", "ShakeScreenMaxY"]
when_omitted:
  kind: value
  value: "yes"
---

```ini title="rules.ini"
[MAMK]
CanShakeScreen=no
```

Controls whether destroying an object of this type triggers a destruction screen shake when `[AudioVisual] ShakeScreen=` computes a positive shake count (`DestructionShake::Trigger`). Defaults to `yes`. Set `CanShakeScreen=no` to suppress screen shake when a specific structure or heavy vehicle is destroyed; playback respects the player's Accessibility screen-shake toggle and runs outside simulation sync (`NonCriticalRandomNumber`).
