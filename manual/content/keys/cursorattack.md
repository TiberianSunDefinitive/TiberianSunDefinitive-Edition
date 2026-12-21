---
key: CursorAttack
summary: "Action name whose normal cursor represents an out-of-range attack with this weapon."
see_also: ["CursorStayAttack"]
when_omitted:
  kind: value
  value: "Attack"
---

Set in a weapon type's `RULES.INI` section. Names an action registered in [`ACTION.INI`](/formats/action-ini/) (including custom display-only actions). When the target is not over empty shroud and the attack is out of range or multiple objects are selected, `Mouse_Left_Up` displays that action's normal cursor. Invalid or omitted names fall back to the `Attack` action's normal cursor (`CanAttack` by default). Selection eligibility and issued click orders stay unchanged.
