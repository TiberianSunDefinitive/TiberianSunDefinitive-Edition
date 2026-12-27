---
key: Wake
summary: The ripple laid on the water by something moving across it, falling into it or sinking through it.
see_also: [SplashList, IceBreakingWeight, Locomotor]
when_omitted:
  kind: value
  value: none
---

```ini title="rules.ini"
[AudioVisual]
Wake=MYWAKE ; an AnimType registered in [Animations]
```

Three families of path create it.

**Movement.** An object under driven, ship, hover or levitation locomotion that is moving over open water and is not riding a bridge lays one at its own position every tenth frame. Under driven locomotion a vehicle's own [`WakeAnim`](/keys/wakeanim/) takes its place, and [`WakeAnimRate`](/keys/wakeanimrate/) sets the interval.

**Impacts.** [`SplashList`](/keys/splashlist/) covers which of the paths that make a splash lay a ripple down beside it and which do not.

**Ice giving way.** When a heavy vehicle breaks through ice, everything standing on the break cell and the cells beside it gets one: a vehicle that is not amphibious is stunned and starts to sink under it, and an aircraft or infantryman is deleted and leaves it behind.

With the key unset none of the three lays this ripple, and nothing else about them changes. A vehicle under driven locomotion that names its own [`WakeAnim`](/keys/wakeanim/) still trails that one.
