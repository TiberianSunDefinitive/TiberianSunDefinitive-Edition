---
key: ShakeScreenMinX
scope: aircrafttype
label: "Minimum horizontal destruction shake"
see_also: ["CanShakeScreen", "ShakeScreenMaxX", "ShakeScreen"]
when_omitted:
  kind: value
  value: "-8"
---

```ini title="rules.ini"
[GDIWEAP]
ShakeScreenMinX=-12
ShakeScreenMaxX=12
```

Minimum horizontal pixel offset picked at each destruction screen-shake step (`DestructionShake`) when an object of this type triggers [`Shake_The_Screen`](/keys/shakescreen/). Values are clamped to `[-128, 128]` and swapped with [`ShakeScreenMaxX`](/keys/shakescreenmaxx/) if `ShakeScreenMinX > ShakeScreenMaxX`. Defaults to `-8`.
