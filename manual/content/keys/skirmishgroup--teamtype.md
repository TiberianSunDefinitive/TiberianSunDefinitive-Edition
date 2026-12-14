---
key: SkirmishGroup
scope: teamtype
label: "Team recruitment group outside the campaign"
see_also: [Group, "system:ai-team-production"]
when_omitted:
  kind: computed
  note: The team keeps the group its Group key gave it.
---

When a TeamType section names this key, its value replaces [`Group`](/keys/group/#scope-teamtype) in every game that is not a campaign mission: skirmish, multiplayer and the other game modes. In a campaign mission the key is ignored and `Group` stands. Without the key the team takes `Group` everywhere, as before. Every player in a match needs the same `AI.INI`.
