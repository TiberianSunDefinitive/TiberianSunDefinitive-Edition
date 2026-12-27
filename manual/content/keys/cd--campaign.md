---
key: CD
scope: campaign
label: Campaign disc
see_also: ["Scenario", "FinalMovie", "RequiredAddon"]
when_omitted:
  kind: value
  value: "-1"
---

`0` names the GDI disc, `1` the Nod disc and `2` the Firestorm disc, while `-1` names no disc in particular. No disc is ever asked for, so the number survives only as the side the campaign is treated as belonging to.

Two decisions read it. The opening cinematic plays ahead of the first mission's briefing only while the value is below `2`. The loading screen reads it only where the campaign sets no [`Side`](/keys/side/#scope-campaign) and the mission's [`Player`](/keys/player/#scope-scenarios) names no registered house. `0` or a negative number then picks the GDI pictures and `1` the Nod ones, and anything above `1` falls back to searching the campaign's opening scenario file name for `GDI`, taking the GDI pictures when it is found and the Nod ones when it is not.
