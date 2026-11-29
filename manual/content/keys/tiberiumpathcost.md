---
key: TiberiumPathCost
summary: Sets how many times more a Tiberium cell costs a soldier that Tiberium hurts when the path finder plans a route.
when_omitted:
  kind: value
  value: "3.0"
---

Under the Definitive rules with [`AvoidTiberium`](/keys/avoidtiberium/) on, each step into a Tiberium cell costs an infantry unit that Tiberium hurts this many times the usual step. Values below 1 count as 1 and values above 20 as 20. A destination inside a field stays reachable; the soldier only prefers the clear way round.
