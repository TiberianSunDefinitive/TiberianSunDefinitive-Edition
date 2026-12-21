---
key: HasPlayerNormal
scope: global-rules
summary: "Enables a separate `[PlayerNormal]` difficulty section for human players on Normal difficulty."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes` and a `[PlayerNormal]` section is present, human-controlled houses on Normal difficulty use `[PlayerNormal]` modifiers instead of `[Normal]`. AI houses and other difficulties continue using their standard difficulty sections.
