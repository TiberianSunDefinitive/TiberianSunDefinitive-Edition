---
key: TextLabelOutline
summary: "Whether native message-list text labels and the active edit line draw an outline shadow."
see_also: ["TextLabelBackgroundTransparency"]
when_omitted:
  kind: value
  value: "yes"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/). When set to `no`, native message lines and the edit cursor strip every shadow flag and draw with `TPF_NOSHADOW`. Chat routing, message visibility and RmlUi overlays are unaffected.
