---
key: WindEffect
summary: How strongly the prevailing wind carries a particle sideways.
see_also: ["BehavesLike", "Velocity", "WindDirection"]
when_omitted:
  kind: value
  value: "0"
---

The particle takes a wind step in one of eight directions from the current [wind heading](/keys/winddirection/). The setting changes the size or frequency of the step according to [BehavesLike](/keys/behaveslike/#scope-particletype).

- Gas multiplies its wind step by this value each frame. A zero disables its wind step and a negative value carries it upwind.
- Smoke and WeakGas take one step per interval of ten divided by this value, rounded down to a minimum of one frame. Zero and negative values disable their wind step.

These steps are in addition to the particle's own motion.
