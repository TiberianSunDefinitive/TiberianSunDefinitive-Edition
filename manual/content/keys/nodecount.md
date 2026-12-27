---
key: NodeCount
summary: The number of base node entries read from the house's section.
see_also: ["system:ai-base-building"]
when_omitted:
  kind: value
  value: "0"
---

Entries are read in order from the zero-padded three-digit keys `000` upward until this count is reached: a `NodeCount` of `4` reads `000` through `003` and ignores `004` and everything after it. The list ends at the first key that is absent, however large the count is. An entry needs three fields, the structure and the cell's X and Y; one with fewer is skipped, and the debug log names it. An entry whose first field is a number below `-3` is skipped as well. A first field matching no BuildingType ID is not reported as a problem; it produces a node of type `-1`, which is the base-defense placeholder the planner fills in itself. [Where the plan comes from](/systems/ai-base-building/#where-the-plan-comes-from) covers the entry format and what a supplied list suppresses. Outside a campaign the count is read from a [spawn house](/formats/scenario-objects/#spawn-houses) section, `[Spawn1]` through `[Spawn8]`, only on a map that sets [`UseMPAIBaseNodes=yes`](/keys/usempaibasenodes/).
