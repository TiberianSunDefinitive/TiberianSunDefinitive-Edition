---
key: HudPopupBackground
scope: client-settings
label: "Pop-up background"
when_omitted:
  kind: value
  value: "75"
---

Read from `[Accessibility]` in `sun.ini` and clamped to `0` to `100`. Sets the opacity percentage of the dark backdrop plate drawn behind in-game chat and notification popups, behind the superweapon countdown watch box, and behind the taunt and quick reply arches and the beacon ring (`0` is off, `75` is the default semi-transparent plate, `100` is solid). The options slider "Pop-up background" (Game, Interface) adjusts it from `0%` to `100%` in `5%` steps and writes it back to `sun.ini`.
