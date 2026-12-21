---
key: MaxPips
scope: global-rules
label: "Global pip row lengths"
summary: "Comma-separated maximum pip row lengths for Ammo, Tiberium, Passengers, Power and Charge."
see_also: ["PipScale", "PipWrap"]
when_omitted:
  kind: value
  value: "5,5,5,10,8"
---

Set in `[AudioVisual]` as up to five integers in order: `Ammo`, `Tiberium`, `Passengers`, `Power`, `Charge`. Short lists leave trailing slots unchanged, negative entries leave their slot unchanged, and non-negative entries are clamped to `0` through `64`. Building `Tiberium` and `Power` rows retain their width-capped capacity/weeder/power lengths unless overridden on the building type itself.
