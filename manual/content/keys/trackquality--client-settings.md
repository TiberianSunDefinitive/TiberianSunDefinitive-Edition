---
key: TrackQuality
scope: client-settings
label: "Vehicle tracks"
see_also: ["BurrowTrail"]
when_omitted:
  kind: value
  value: "High"
---

Read from `[Video]` in `sun.ini`. `High` draws tire and tread marks as shaded ruts with tread detail, `Standard` as simple flat bands, and `Off` hides them and keeps footprints. `0`, `1` and `2` stand for `Off`, `Standard` and `High`; any other value counts as `High`. The options row "Vehicle tracks" (Video, World, World and effects) writes it back. It changes only what is drawn.
