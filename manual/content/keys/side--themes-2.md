---
key: Side
scope: themes-2
label: "Theme owning side string"
summary: "Raw side name string inspected before resolving a theme track's owning side."
when_omitted:
  kind: computed
  note: "Leaves the theme track available to every side (Owner = -1)."
---

Set in a theme section of `THEME01.INI`. Empty strings, `none`, and purely numeric values clear `Owner` to `-1` so every side can hear the track; other strings are resolved through `Get_Side` into the track's owning `SideType`.
