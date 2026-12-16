---
key: CliffLeap
scope: unittype
label: Vehicle cliff leaps
see_also: ["CliffLeapUp", "CliffLeapLevels"]
when_omitted:
  kind: value
  value: "no"
  note: The vehicle never leaps; a cliff is a wall to it, as to every stock unit.
---

Read as `no`, `down`, `both`, or a yes/no value. Only a vehicle on the Drive locomotor leaps. With `down` it may jump from the top of a cliff to the ground below when that is on its way, and never leaps up: at the foot of a cliff the top does not count as reachable, so an order up the cliff sends it to the nearest cell it can reach instead. With `both` it leaps up and down. `yes` means `both` unless `CliffLeapUp=no` is also set. With `down` the vehicle runs up over its take-off cell first; with `both` it crouches in place for 15 game ticks and springs. Under the Definitive rules a vehicle with `down` drives on from its landing at 30% of its speed and recovers at its own acceleration. A leap starts from open land next to the cliff and lands on open land at most three cells away, never on water, ice, rock, a bridge or a tunnel. It lands without damage and raises a dust ring. The Definitive rules give the Nod Attack Cycle `CliffLeap=down` and the Cyborg Reaper `CliffLeap=both`.
