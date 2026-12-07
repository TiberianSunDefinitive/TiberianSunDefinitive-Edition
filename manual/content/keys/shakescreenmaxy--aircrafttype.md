---
key: ShakeScreenMaxY
scope: aircrafttype
label: "Maximum vertical destruction shake"
see_also: ["CanShakeScreen", "ShakeScreenMinY", "ShakeScreen"]
when_omitted:
  kind: value
  value: "8"
---

```ini title="rules.ini"
[GDIWEAP]
ShakeScreenMinY=-10
ShakeScreenMaxY=10
```

Maximum vertical pixel offset picked at each destruction screen-shake step (`DestructionShake`) when an object of this type triggers [`Shake_The_Screen`](/keys/shakescreen/). Values are clamped to `[-128, 128]` and swapped with [`ShakeScreenMinY`](/keys/shakescreenminy/) if `ShakeScreenMinY > ShakeScreenMaxY`. Defaults to `8`.
