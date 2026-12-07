---
key: HTOL
summary: Marks an AircraftType as a horizontal takeoff and landing fixed-wing aircraft.
see_also: ["system:aircraft-operations"]
when_omitted:
  kind: value
  value: "no"
---

An `HTOL=yes` aircraft is treated as fixed-wing rather than a rotorcraft (`Is_Rotorcraft()` returns `false`). It performs a horizontal ground roll along its [`Airstrip=yes`](/keys/airstrip/) building before climbing out, executes strafing attack runs when armed with a non-homing visible projectile (`Is_Strafe()`), approaches airstrips on a glide-slope pattern ending in a ground rollout, and orbits safely overhead instead of picking an open-ground landing zone (`New_LZ` / `Good_LZ`) when idle or waiting for an open airstrip. Its build limit shares the airstrip slot pool rather than the helipad slot pool.
