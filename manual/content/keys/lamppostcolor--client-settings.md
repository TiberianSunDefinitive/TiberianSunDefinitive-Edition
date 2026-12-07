---
key: LampPostColor
scope: client-settings
label: Lamp post color
when_omitted:
  kind: value
  value: "0"
---

Read from `[Video]` in `sun.ini`. Sets a local default color preset (`0` = Default, `1` = Cool White, `2` = Amber, `3` = Red, `4` = Green, `5` = Blue, `6` = Cyan, `7` = Purple, `8` = Faction) for visible `GALITE` lamp post pools and panel flares in the GPU world view. Any per-post color preset (`1..7`) chosen directly by clicking or pressing Deploy on a specific owned lamp post overrides this setting for that post while `Default` (`0`) leaves each post at its rules tint. Render-only: changing this setting never alters simulation checksums or saved games.
