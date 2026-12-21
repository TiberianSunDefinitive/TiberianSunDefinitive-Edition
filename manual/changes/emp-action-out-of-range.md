---
title: Add ActionOutOfRange cursor setting for EM Pulse super weapons
category: feature
release: 26.12.18
targets:
- type: key
  id: ActionOutOfRange
  effect: added
---

Super weapon sections in `RULES.INI` accept optional `ActionOutOfRange=` for EM Pulse targeting outside powered cannon range. Exact range-limit cells count as in range, and click validation checks `Can_Target_EM_Pulse` so cursor settings never allow out-of-range firing.
