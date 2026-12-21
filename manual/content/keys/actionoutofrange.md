---
key: ActionOutOfRange
summary: "Cursor action shown when an EM Pulse super weapon target lies beyond every powered owned cannon."
see_also: ["Action"]
when_omitted:
  kind: computed
  note: "Uses EMPulseRange for EM Pulse super weapons; unused by other super weapon types."
---

Set in a super weapon section of `RULES.INI`. Targets at exact cannon range count as in range and show [`Action`](/keys/action/) (falling back to `ACTION_EMPULSE`). Targets outside range or without a powered owned EMP cannon show `ActionOutOfRange` (falling back to `ACTION_EMPULSE_RANGE`).

Cursor configuration never grants permission to fire out of range; firing validation verifies `Can_Target_EM_Pulse` independently.
