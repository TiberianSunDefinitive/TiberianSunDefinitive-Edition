---
key: HudColours
scope: client-settings
label: "HUD colours"
when_omitted:
  kind: value
  value: "Side"
---

Read from `[Accessibility]` as `Side` or `House`; any other text reads as `Side`. `Side` draws the HUD in the player's side's scheme (GDI amber, Nod red and orange), the same values as the holotable menu; `House` takes the HUD's accent from the player's house colour. Green keeps meaning "fine" in both. It replaces the older `HudColour` key, which is no longer read. The options row "HUD colours" on the Interface page writes it back to `sun.ini`; a change applies at once in a match.
