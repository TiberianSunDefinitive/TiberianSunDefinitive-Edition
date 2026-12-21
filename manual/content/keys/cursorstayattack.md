---
key: CursorStayAttack
summary: "Action name whose normal cursor represents an in-range attack by a single selected attacker."
see_also: ["CursorAttack"]
when_omitted:
  kind: value
  value: "Attack"
---

Set in a weapon type's `RULES.INI` section. Names an action registered in [`ACTION.INI`](/formats/action-ini/). Applies when a single attacker is in range of the hovered target (using `What_Weapon_Should_I_Use` and `In_Range`) and the pointer is not over empty shroud. A value of `Attack` resolves to the `StayAttack` cursor. Invalid or omitted names fall back to `StayAttack`. Selection eligibility and issued click orders stay unchanged.
