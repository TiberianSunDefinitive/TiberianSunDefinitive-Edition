---
key: TiberiumStorage
scope: global-rules
summary: "Whether harvested Tiberium requires silo storage capacity before becoming credits."
when_omitted:
  kind: value
  value: "yes"
---

When set to `no`, all harvested Tiberium converts directly into credits for every house in every mode, silo warnings stay silent, and harvesters skip storage waits. Weed storage stays separate.
