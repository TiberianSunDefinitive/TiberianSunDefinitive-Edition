---
key: CurleyShuffle
scope: aircrafttype
label: "Aircraft type curley shuffle"
summary: "Whether this aircraft type picks a fresh firing position between shots, in place of the global setting."
when_omitted:
  kind: context-dependent
  note: "A type that sets neither this key nor ReloadRate uses the value in [General]; the type's own setting overrides it."
---

The type's value replaces the [`[General]` setting](/keys/curleyshuffle/#scope-global-rules) for aircraft of that type only. An explicit [`AttackController=`](/keys/attackcontroller/#scope-aircrafttype) value other than `Auto` overrides this key.
