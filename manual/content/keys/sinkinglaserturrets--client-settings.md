---
key: SinkingLaserTurrets
scope: client-settings
label: Sinking laser turrets
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]`, in the modern visual mode. With it on, a Nod Laser Turret that has had no enemy near it and no target for six seconds lowers into its base: its turret retracts into the pylon, then the pylon goes down into its plate by its build-up animation played backward. An enemy unit inside its sight or two cells past its weapon's reach raises it again; a target raises it faster, and a turret at yellow health or worse stays up. A turret without power, or being sold, stays where it is. Only the picture changes: targeting, firing, range, armour, health and power are the same with it on or off, and every player in a match may set it differently. The options screen row "Sinking laser turrets" writes it back to `sun.ini`.
