---
key: ReloadRate
scope: aircrafttype
label: "Aircraft type reload rate"
summary: "The interval between ammunition points a landing pad hands this aircraft type, in place of the global rate."
when_omitted:
  kind: context-dependent
  note: "A type that does not set the key uses the global rate in [General]."
---

The value is a fraction of a minute, as the [global rate](/keys/reloadrate/#scope-global-rules) is. It applies while a landing pad reloads an aircraft of the type.
