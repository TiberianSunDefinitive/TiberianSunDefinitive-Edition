---
key: Flickers
scope: terraintype
summary: "Lets the night lamp of a terrain object fail for a moment now and then."
when_omitted:
  kind: value
  value: "no"
---

With `yes`, a terrain object that lights the night ([`IsLightEnabled`](/keys/islightenabled/)) goes out for 0.05 to 0.4 seconds about every nine seconds, often a second time right after. Its light on the ground and the glow of its picture fail together, and no two cells do so at the same time.

It shows in the GPU world view while the object is drawn from an HD picture, and is drawing alone. With `ReduceFlashes=Reduced` in the `[Accessibility]` section of `sun.ini` the lamp stays on.
