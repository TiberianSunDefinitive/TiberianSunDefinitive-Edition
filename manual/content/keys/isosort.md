---
key: IsoSort
summary: "Whether ground-layer objects are drawn in screen-depth order."
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the GPU world view. With it on, a vehicle lower and to the right of another is drawn in front of it, and a click that lands almost equally close to two units picks the one drawn on top. The game's own object order is unchanged. With `no` the original draw order returns. It has no options row; set it in `sun.ini`.
