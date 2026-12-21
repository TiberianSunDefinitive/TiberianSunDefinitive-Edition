---
key: TiberiumModernQueues
scope: global-rules
label: Modern recyclable Tiberium priority queues
summary: Enables randomized 0..10000 rebuild priorities, Frame..Frame+49 requeue pacing, dead-entry skipping, and recyclable per-cell queue slots.
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]` in `RULES.INI`. When `yes`, Tiberium spread and growth queue rebuilds assign scenario-RNG priorities in `0..10000`, requeued cells receive priorities in `Frame..Frame+49`, dead growth and spread entries consume zero picks, and per-cell queue slots recycle in place without mid-game capacity rebuilds. When `no`, Classic, CnCNet, and Definitive default passes and random draws stay unchanged.

```ini title="rules.ini"
[General]
TiberiumModernQueues=yes
```
