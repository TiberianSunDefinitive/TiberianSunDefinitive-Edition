---
key: HeldUnitTimeout
summary: Seconds a finished unit of a human player may wait with no free exit before it is cancelled and refunded.
see_also: ["system:production"]
when_omitted:
  kind: value
  value: "60"
---

Under the Definitive rules, a finished vehicle, infantry unit or aircraft of a human player that finds no free exit stays in its factory for this many seconds of game time, counted per factory and queue. It is then cancelled and its cost refunded, as the original game does at once. A right click on its sidebar icon cancels it at any time. `0` waits for ever. A negative value reads as `0`.

The countdown is not saved and starts again after a load. Computer houses and structures are not affected, and the original rules ignore the key. Every machine in a network game reads the value from the same rules, so it cannot differ between players.
