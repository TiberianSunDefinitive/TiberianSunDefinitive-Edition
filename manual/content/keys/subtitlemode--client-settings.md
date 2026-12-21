---
key: SubtitleMode
scope: client-settings
label: EVA announcement subtitle filter
summary: Selects which custom EVA.INI announcement categories display text captions.
when_omitted:
  kind: value
  value: "None"
---

Read from `[Options]` in `SUN.INI`. Accepted values are `None`, `All`, `Scenario`, and `System` (case-insensitive). Announcements display captions only when they define non-empty `Text=` and match the selected filter.

```ini title="SUN.INI"
[Options]
SubtitleMode=Scenario
```
