---
title: ImmuneToEMP can make a core defender vulnerable
category: feature
release: 26.11.3
targets:
- type: key
  id: ImmuneToEMP
  effect: changed
- type: key
  id: IsCoreDefender
  scope: buildingtype
  effect: changed
- type: key
  id: IsCoreDefender
  scope: unittype
  effect: changed
- type: system
  id: emp-pulse
  effect: changed
- type: format
  id: save-games
  effect: changed
credit: [ZivDero, Rampastring]
---

`ImmuneToEMP=` is now unset, `yes` or `no`. Unset, a structure or vehicle follows `IsCoreDefender=`, as before, and any other type is not immune. `ImmuneToEMP=no` on a core defender makes it vulnerable to EM pulses; before, a core defender was immune whatever the key said. No rules shipped with OpenTS write the key. The setting is saved with save stamp 0x000237; an older save loads `yes` as `yes` and `no` as unset.

Rampastring is credited for the Vinifera feature this follows.
