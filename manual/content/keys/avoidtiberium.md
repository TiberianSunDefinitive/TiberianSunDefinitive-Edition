---
key: AvoidTiberium
summary: Makes infantry that Tiberium hurts route around Tiberium and step off it when idle.
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, an infantry unit that Tiberium damages (not `TiberiumProof`, not a Tiberium healer) pays [`TiberiumPathCost`](/keys/tiberiumpathcost/) times the usual for every Tiberium cell on its route, and steps off a Tiberium cell it idles on. The soldier looks for the nearest free cell without Tiberium within three cells and goes there once; a soldier on area guard moves its guard point there with it. It stays put on Hold Ground, while guarding an area around another point or a unit, while holding a King of the Hill hill, in combat, in a team, while loading or garrisoning, on a capture or sabotage order, and while a move order is still running. `no` leaves soldiers to stand and walk in Tiberium as the original game does.

The original rules always ignore this key. Every machine in a network game reads the value from the same rules.
