---
key: ShakeScreenMaxX
scope: aircrafttype
label: "Maximum horizontal destruction shake"
see_also: ["CanShakeScreen", "ShakeScreenMinX", "ShakeScreen"]
when_omitted:
  kind: value
  value: "8"
---

```ini title="rules.ini"
[GDIWEAP]
ShakeScreenMinX=-12
ShakeScreenMaxX=12
```

Maximum horizontal pixel offset picked at each destruction screen-shake step (`DestructionShake`) when an object of this type triggers [`Shake_The_Screen`](/keys/shakescreen/). Values are clamped to `[-128, 128]` and swapped with [`ShakeScreenMinX`](/keys/shakescreenminx/) if `ShakeScreenMinX > ShakeScreenMaxX`. Defaults to `8`.
