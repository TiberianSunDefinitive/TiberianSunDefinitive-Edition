---
key: VehiclesKeepDistance
summary: Lets a vehicle, mech or hovercraft behind a slower friend take on its speed instead of running up to it and stopping.
see_also: ["system:movement-and-terrain", BlockagePathDelay, VehiclesBackOut]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules a unit on the `Drive`, `Wheeled`, `Motorcycle`, `Mech` or `Hover` locomotor looks for a vehicle in the cell it is entering and the next two of its route. If that one belongs to its own house or an ally and moves away from it, the unit goes no faster than it needs to stay a little more than one step behind. Behind one that has orders but stands, it rolls gently into the cell it has already reserved.

A unit whose top speed is more than an eighth above that of the one ahead also looks for a way past. Before a step with a free cell diagonally beside it, it asks the pathfinder for a route round the vehicles in its way, at most once per [`PathDelay`](/keys/pathdelay/). Where both sides are closed it stays behind. A unit never stops because of this key alone. Trains, tethered vehicles, road traffic, and vehicles that are crushing something are left out, and enemies, parked vehicles and oncoming ones are not followed.

`no` lets every unit drive up at its full speed and wait in each cell for the next one to come free, as the original rules always do; they ignore this key. Every machine in a network game reads the value from the same rules.
