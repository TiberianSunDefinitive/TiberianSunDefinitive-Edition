---
key: Overlay
scope: tiberium
summary: "First overlay type used to draw this Tiberium type."
when_omitted:
  kind: inherited
  note: "Uses the overlay selected by the Image= preset."
---

Overrides the base overlay chosen by `Image=` and allows configuring Tiberium art without an `Image=` preset. Validated against `OverlayTypes.Count()`; out-of-range base indices clear the overlay pointer safely.
