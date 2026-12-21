---
title: Animation ForceBigCraters option
category: feature
release: 26.12.18
targets:
  - type: key
    id: ForceBigCraters
    effect: added
---

When set to `yes`, crater-forming animations pass `300, 300, large=true` to `SmudgeTypeClass::Crater_The_Ground` at Middle events under the existing ground-height check.
