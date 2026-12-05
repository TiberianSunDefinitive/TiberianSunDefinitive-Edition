---
key: PlayerAutoCrush
summary: Lets a player's crushers drive over enemy infantry they attack.
see_also: ["Crush", "AutoCrush", "Crusher"]
when_omitted:
  kind: value
  value: "no"
---

At `yes`, a player's vehicle with [`Crusher=yes`](/keys/crusher/) (or the crush ability) that is attacking or attack-moving drives onto a [`Crushable=yes`](/keys/crushable/#scope-aircrafttype) enemy soldier it targets once the soldier is within [`Crush`](/keys/crush/) cells, instead of closing to fire. Allied, neutral-house and civilian infantry are never chosen, and a unit on hold ground or hold fire never does it. The game's rules set it to `yes`.

```ini title="rules.ini"
[CombatDamage]
PlayerAutoCrush=yes
```

A computer house is governed by [`Crush`](/keys/crush/) and [`[IQ] AutoCrush`](/keys/autocrush/#scope-global-rules) instead.
