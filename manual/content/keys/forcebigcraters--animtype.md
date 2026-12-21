---
key: ForceBigCraters
scope: animtype
summary: "Forces crater-forming animations to spawn large multi-cell craters."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, crater-forming animations pass `300, 300, large=true` to `SmudgeTypeClass::Crater_The_Ground` at Middle events under the existing ground-height check.
