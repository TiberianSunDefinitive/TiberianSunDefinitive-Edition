---
command_id: StopObject
---

Stops each selected object that can move or fire. It drops the object's destination, its target and any waypoints still queued. Under the Definitive rules, unless [`StopGuardsInPlace=no`](/keys/stopguardsinplace/) is set, it also puts every selected vehicle and infantry unit that is not a harvester on guard where it stands, whatever order it had: a unit on area guard no longer walks back to its guard spot, a hunting unit stops looking for targets across the map, and a transport that is unloading keeps the passengers still aboard. Aircraft and structures keep their order. A harvester follows the original rule: it is put on guard only while in its harvest mission, which includes driving home to a refinery.

Under the original rules, and with the key off, a stopped object keeps its order, except that a harvester that was harvesting is put on guard. A harvester on any other order, such as one heading for a refinery, keeps it under every ruleset and resumes its trip.

Three kinds of object ignore the command: an object docked at a structure, such as a harvester unloading at a refinery; a structure being built or sold; and an object off a bridge or ramp whose cell is hidden on screen behind higher ground in front of it.

Under the Definitive rules Stop also returns a vehicle or soldier to the guard stance, ending hold ground, aggressive and hold fire.
