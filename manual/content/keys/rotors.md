---
key: Rotors
summary: Marks an aircraft for rotor animation unless it takes off horizontally.
see_also: ["CustomRotor"]
when_omitted:
  kind: value
  value: "no"
---

An aircraft with `Rotors=yes` uses the rotor drawing path unless it takes off horizontally. Some aircraft, including carryalls, also use that path without this flag. When a 3D model supplies rotating blades, the engine skips the separate rotor overlay.

Under Definitive rules, the voxel versions of `HELI` and `HIND` use separate main and tail rotors. `TRAN` has two counter-rotating main rotors. Leave the blades out of these voxel bodies so the moving blades appear only once.
