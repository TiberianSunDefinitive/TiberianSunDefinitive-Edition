---
key: HoloShell
scope: client-settings
label: "Holotable menu"
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Options]`. `yes` draws the main menu and the World Domination Tour on the GPU holotable; `no` brings back the flat menu of 26.12.13. The flat menu is also used when the GPU holotable pass cannot load, whatever the setting. It changes only how the menu is drawn; games, saves and replays are not affected. The options row "Holotable menu" on the Interface page writes it back to `sun.ini`.
