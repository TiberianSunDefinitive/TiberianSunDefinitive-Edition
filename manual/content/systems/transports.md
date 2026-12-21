---
title: Transports
summary: "How transports admit passengers, take them aboard, and let them out, and what happens to passengers when a transport is destroyed."
category: units-movement
keys:
  - Passengers
  - Size
  - SizeLimit
  - IsVehicleTransport
  - EnterTransportSound
  - LeaveTransportSound
  - PipScale
  - Pip
  - Loadable
  - CrewEscape
---

A vehicle or aircraft with a [`Passengers`](/keys/passengers/) budget above zero is a transport. A player can order infantry aboard either kind, and vehicles aboard a vehicle transport that sets [`IsVehicleTransport=yes`](/keys/isvehicletransport/).

```ini title="rules.ini"
[MYAPC]                  ; a UnitType registered in [VehicleTypes]
Passengers=5             ; hold space shared by every passenger aboard
SizeLimit=2              ; the largest Size admitted to that hold
IsVehicleTransport=yes   ; lets a vehicle board; infantry never needs it
PipScale=Passengers      ; draws one pip per unit of space in the hold
```

## Being admitted

When a player points infantry or a vehicle at an allied transport, the result is the first of these that applies:

1. The passenger is a vehicle, and the transport is an aircraft or does not set `IsVehicleTransport=yes`. No enter order is offered, and the cursor shows what it would over any other allied object.
2. The transport is moving, or it is on a team whose type does not set [`Loadable=yes`](/keys/loadable/). The passenger gets the cannot-enter cursor.
3. The passenger does not fit. Its [`Size`](/keys/size/) must be no larger than the transport's [`SizeLimit`](/keys/sizelimit/), and no larger than the space left in the hold. The space left is `Passengers` minus the `Size` of everyone already aboard. A passenger that fails either test gets the cannot-enter cursor.
4. The transport is a vehicle standing on a water or shore cell. The passenger gets the cannot-enter cursor. An aircraft transport skips this test, but refuses in the same way while it is tethered to another object or in contact with a structure.
5. Otherwise, the passenger can board.

A vehicle with a repair weapon, pointed at a damaged transport, offers to repair it instead.

A computer team loading onto a transport with `IsVehicleTransport=yes` has each of its vehicles put through the size tests. At any other transport, the team's vehicles are handled as they were before these keys existed: neither `IsVehicleTransport` nor the size tests apply to them. The team's infantry are size tested at every transport.

Some ways into a hold skip every test above, so a hold can carry more than its `Passengers`:

- A carryall lifting a vehicle takes it regardless of the transport keys.
- A reinforcement group that includes a transport is created with its passengers already aboard one transport. When the group has an aircraft transport, every member that is not an aircraft transport rides in it, vehicle transports included. Otherwise every member that is not a vehicle transport rides in one vehicle transport. The number and sizes of the passengers are not checked against `Passengers` or `SizeLimit`.
- A transport that a game mode or a support power sends in arrives with its passengers already aboard.
- A soldier who commandeers a vehicle rides in its hold, whether or not the vehicle is a transport.

## Boarding

An ordered passenger moves onto the cell the transport stands on and is tested again when it arrives. A vehicle repeats the size tests. An infantry passenger repeats the ally and size tests, and at a vehicle transport also the water-or-shore test.

A vehicle ordered onto a transport that another passenger is boarding moves to a free cell near the transport and waits there. When the transport is free, the vehicle repeats the admission tests above. A vehicle that passes drives onto the transport; one that fails stops where it is. A vehicle stops waiting for a transport that a carryall lifts or that boards another transport.

Several passengers can be sent to a transport that has room for only one of them. Only those that still fit when they arrive get in.

A passenger that passes is taken off the map into the hold, and the transport plays its [`EnterTransportSound`](/keys/entertransportsound/). A passenger that is refused on arrival moves off the transport's cell and stands guard.

## Unloading

A vehicle transport unloads when it deploys, and an aircraft transport lands before it unloads. The [`Passengers`](/keys/passengers/) page gives when a vehicle can deploy and which bridge positions block it.

A vehicle transport first turns toward the side it unloads on. If it finds no cell to unload toward, it does not unload.

Passengers then leave one at a time. Each passenger tries the eight neighboring cells in turn, starting behind the transport, and takes the first cell it could drive or walk into. Cells under a bridge are never taken. Each time a passenger gets out onto the map, the transport plays its [`LeaveTransportSound`](/keys/leavetransportsound/).

Where in the cell a passenger is placed depends on what it is and on the transport:

- Infantry take one of the spots that let several soldiers share a cell.
- A vehicle leaving a transport with `IsVehicleTransport=yes` is placed at the center of the cell.
- A vehicle leaving any other transport, which it can only have boarded by one of the ways that skip the admission tests, is placed on one of the infantry spots.

If the transport is on a team, each passenger that gets out joins that team.

If a passenger finds no cell, it goes back aboard and the transport stops unloading. Everyone still aboard stays there. A transport sent in by a support power tries again a second later instead.

A player can also disembark an individual occupant directly from the [passenger roster strip](/systems/v2-hud/#passenger-roster) shown above the command bar whenever a loaded transport, commandeered vehicle, or occupied civilian structure is selected: clicking a card unloads that exact passenger onto the first legal exit cell (avoiding the forward cell of a moving ground transport), and `Shift`-clicking unloads every ready passenger of that unit type.

## Losing the transport

When a vehicle transport is destroyed, each passenger that can get out is put on the transport's cell and scatters. Which passengers can get out depends on the transport:

- From a transport with `IsVehicleTransport=yes`, any passenger gets out if it could enter the cell. A vehicle passenger that already got out and is driving off the cell does not block the passengers after it. Each one faces the way the transport faced. A computer player's passenger then joins the transport's team, or hunts if the transport was on no team.
- From any other transport, only infantry get out, and only if they could enter the cell. Vehicle passengers are destroyed with it.

Passengers that cannot get out are killed with the transport, so a transport destroyed over water kills every passenger that cannot enter water.

Every passenger is killed when the killing damage was forced or the vehicle fell from a height.

An aircraft transport's passengers die with it.

Each passenger killed with a vehicle transport, or with an aircraft transport shot down in the air, counts as a kill for the attacker and can earn it [experience](/systems/veterancy/#earning-experience).

Any vehicle with `Passengers` above zero produces no escaping crew when it is destroyed, whether or not it carries anyone. [`CrewEscape`](/keys/crewescape/) covers that exclusion. A transport taken by a vehicle thief still [releases the thief](/systems/capture/#stealing-a-vehicle).

## Showing the hold

A transport's pip row shows the hold: one pip for each unit of space. An infantry passenger's pips take the color its [`Pip`](/keys/pip/) sets, and every other passenger's pips are green. A passenger fills as many pips as its `Size`, so a `Size=3` passenger shows three.

[`PipScale`](/keys/pipscale/) sets how many pips the row has. When the hold has more space than the row has pips, the passengers beyond the last pip are not drawn.
