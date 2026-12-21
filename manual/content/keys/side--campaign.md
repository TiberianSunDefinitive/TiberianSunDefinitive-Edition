---
key: Side
scope: campaign
label: "Campaign loading screen side"
summary: "Selects the house or side name used to pick a campaign's loading screen independently of CD."
see_also: ["CD", "IntroMovie"]
when_omitted:
  kind: computed
  note: "Falls back to the scenario's Basic Player house, or derives GDI/Nod from CD and the scenario filename."
---

Set in a campaign section of `BATTLE.INI`. Accepts a house name, a side name, or a non-negative numeric index. The value controls only loading screen selection (`[LoadingScreens]`) and leaves the player's country, speech archives, and interface side unchanged.
