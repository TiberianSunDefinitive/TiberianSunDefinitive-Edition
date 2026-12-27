---
key: AIRepairBaseNodes
scope: global-rules
label: "Global AI repair for newly built campaign structures"
summary: "Whether computer houses automatically repair structures they build during a campaign."
when_omitted:
  kind: value
  value: "no"
---

Read from `[AI]`. With `yes`, computer houses automatically repair structures placed during a campaign, including those outside their base plans. Structures placed when the scenario initializes keep their individual repair settings.

```ini title="rules.ini"
[AI]
AIRepairBaseNodes=yes
```

Outside campaigns, non-passive computer houses always repair newly placed structures regardless of this setting.
