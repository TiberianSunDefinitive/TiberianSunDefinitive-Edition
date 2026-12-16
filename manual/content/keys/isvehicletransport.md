---
key: IsVehicleTransport
summary: Lets vehicles board this vehicle transport, not just infantry.
see_also: [Passengers, Size, SizeLimit, "system:transports"]
when_omitted:
  kind: value
  value: "no"
---

```ini title="rules.ini"
[MYAPC] ; a UnitType registered in [VehicleTypes]
Passengers=5
SizeLimit=3
IsVehicleTransport=yes
```

Without the flag, a player cannot order a vehicle aboard the transport. Over the transport the player gets no enter order and the cursor does not change, exactly as over an allied object that carries nobody. Infantry can board either way.

The flag takes effect on a vehicle type only. An aircraft transport takes no vehicle aboard as a passenger, whatever its type sets; a carryall lifts vehicles by its own rules.

With the flag set, a vehicle is admitted the way infantry are. A moving transport, or one on a team whose [`Loadable`](/keys/loadable/) is off, shows it the cannot-enter cursor, and so does a transport it does not fit in.

With the flag set and nothing else changed, a vehicle takes one space in the hold, the same as an infantryman. Raise its [`Size`](/keys/size/) to make it take more, and use the transport's [`SizeLimit`](/keys/sizelimit/) to cap the largest passenger it admits.

The flag also changes how the transport treats the vehicles it carries:

- A vehicle it unloads is placed at the center of its cell.
- When it is destroyed, its vehicle passengers can get out as its infantry can.
- A computer team loading onto it has each of its vehicles tested for size, as a player's vehicle is.

[Transports](/systems/transports/) gives each of these in full, and what a transport without the flag does instead.

The engine does not stop a transport vehicle, loaded or not, from boarding another transport that admits vehicles. Keep the carried transport's `Size` above the carrier's `SizeLimit` to rule this out.
