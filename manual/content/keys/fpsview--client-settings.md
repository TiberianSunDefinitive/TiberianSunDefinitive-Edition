---
key: FpsView
scope: client-settings
label: "First-person view prototype"
when_omitted:
  kind: value
  value: "no"
---

Set `FpsView=yes` in the `[Developer]` section of `sun.ini` while `[Debug] Developer=yes` to enable the experimental first-person perspective camera prototype (`ToggleFpsView`, default `\`). When omitted or set to `no`, or when `Developer=no`, the toggle and camera mode stay disabled and the hotkey is hidden. This option only changes presentation.
