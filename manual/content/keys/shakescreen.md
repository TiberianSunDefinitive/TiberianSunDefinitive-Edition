---
key: ShakeScreen
summary: Divisor for a shake count that nothing acts on.
see_also: [Cost, Strength]
when_omitted:
  kind: value
  value: "400"
---

```ini title="rules.ini"
[AudioVisual]
ShakeScreen=400
```

A destroyed object divides a figure of its own by this value to get a number of shakes. A structure being torn down divides its house-adjusted [`Cost`](/keys/cost/) by it and shakes that many times if the result is at least one. A vehicle whose type carries at least one explosion animation and whose [`Strength`](/keys/strength/) is above this value divides that strength by half of it, adds three, and caps the result at six. A larger value therefore means fewer objects are worth a shake.

Neither count moves anything unless destruction screen shake is permitted by the unit/structure's [`CanShakeScreen`](/keys/canshakescreen/) flag and the player's Accessibility screen-shake setting (`AccessOptions.ScreenShake`). When permitted, `Shake_The_Screen` schedules `min(shakes * 2, 24)` steps at 45 ms intervals drawing offsets inside [`ShakeScreenMinX`](/keys/shakescreenminx/)..[`ShakeScreenMaxX`](/keys/shakescreenmaxx/) and [`ShakeScreenMinY`](/keys/shakescreenminy/)..[`ShakeScreenMaxY`](/keys/shakescreenmaxy/) (`[-8, 8]` by default) using `NonCriticalRandomNumber`. The separate fixed ten-pixel Ion Cannon blast jolt does not consult this setting.

A structure computes no count when this value is `0` or less. A vehicle computes none when half the value, rounded toward zero, is `0` or less, which includes `1`. Values in that range no longer crash when an object is destroyed.
