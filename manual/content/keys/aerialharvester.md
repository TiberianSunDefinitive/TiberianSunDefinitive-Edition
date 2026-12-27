---
key: AerialHarvester
summary: Marks a wheeled harvester that lifts off via VTOL flight to unload at an aerial refinery.
when_omitted:
  kind: value
  value: "no"
---

When set to `yes` on a UnitType, the harvester drives across Tiberium fields on the ground to harvest and piggybacks `AirHarvLocomotionClass` to fly back to and perch above a matching `AerialRefinery=yes` building for unloading.
