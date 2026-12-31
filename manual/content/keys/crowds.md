---
key: Crowds
summary: Overrides urban pedestrian crowd density for a scenario.
see_also: [CrowdDensity, Birds]
when_omitted:
  kind: value
  value: "Auto"
---

Read from `[Weather]` (with `[Basic]` fallback) in a map file. Accepts `Auto`, `None` (`Off`/`No`), `Sparse` (`Low`), or `Rich` (`High`/`Dense`/`Full`). Controls render-only urban pedestrian density for the scenario.
