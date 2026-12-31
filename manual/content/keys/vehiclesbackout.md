---
key: VehiclesBackOut
summary: Lets a vehicle on tracks or wheels back out of a tight place instead of turning on the spot, and back a single cell where that takes clearly less time.
see_also: ["system:movement-and-terrain", Reverse, BlockagePathDelay]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules this decides how a voxel vehicle with the `Drive` or `Wheeled` locomotor sets off when its route begins more than 124° off its hull:

- With room beside it, it comes round in a curve and drives off forwards. One free cell at its side is room enough, and one that stands slanting to the cells needs the one in between as well, whatever is in front of it. Water, rock, a step in the ground, structures, walls, trees and standing vehicles take the room away. Soldiers, vehicles on the move and light posts nobody sees do not, nor do vehicles with orders that are about to leave, as long as the ground beyond them is free.
- With room as well, it backs on a move order to the cell right behind it if that takes at most 55 percent of the time of coming round. Both times are reckoned in game frames from its [`ROT`](/keys/rot/), its speed on that ground, `ReverseSpeed`, how it gathers speed and slows down, and how fast it is going. With the rates of the game only the Disruptor gains that much: 19 frames against 46. Some others do so once a speed crate has made them faster.
- Without that room, a move order whose whole way is one to three cells is driven in reverse, and the vehicle keeps its heading. Once it backs, it does so to the end of such a way.
- Otherwise it backs along its route for up to eight cells, swings its tail into the first free cell beside it and drives on forwards from there. While something on the move holds the only such cell it waits, no longer than [`BlockagePathDelay`](/keys/blockagepathdelay/).
- With no such cell it turns on the spot.

A harvester or weed eater with the `Drive` locomotor that its refinery has called onto the pad comes in tail first. It drives to a cell one or two cells in front of the building, in line with the pad, comes round there and backs in. That cell and the way in have to be free, with room beside them to come round, and the way may take no more than about two cells of driving longer; otherwise it drives onto the pad and turns there, as with `no`.

The route stays the one the pathfinder chose. The vehicle backs at `ReverseSpeed`, and its lights and turret follow as in a reverse order. A type with [`Reverse=no`](/keys/reverse/), a train, a creature, a road traffic vehicle, a vehicle drawn from sprites and one with the `Motorcycle` locomotor never back up by themselves.

`no` turns every vehicle where it stands. The original rules always do and ignore this key. Every machine in a network game reads the value from the same rules.
