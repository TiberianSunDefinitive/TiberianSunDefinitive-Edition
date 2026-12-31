---
key: Birds
summary: Overrides ambient and reactive bird density for a scenario.
see_also: [Crowds]
when_omitted:
  kind: value
  value: "Auto"
---

Read from `[Weather]` in a map file. Accepts `Auto`, `None` (`Off`/`No`), `Sparse` (`Low`), or `Rich` (`High`/`Full`). Controls render-only flocks in the GPU world view without affecting simulation state.
