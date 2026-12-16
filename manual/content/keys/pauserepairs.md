---
key: PauseRepairs
summary: Keeps a structure's repair waiting for credits instead of switching it off.
see_also: [RepairRate, RepairPercent, "system:repair"]
when_omitted:
  kind: value
  value: "yes"
---

```ini title="rules.ini"
[General]
PauseRepairs=yes
```

Under the Definitive rules, a human player's structure that comes to a repair step its house cannot pay for keeps its repair on and tries again at the next step. While it waits, the owner and allies see its wrench stand still and blink. `no` switches the repair off at that step, as the original game does.

Computer houses always have the repair switched off. The original rules ignore this key.
