---
key: StopSound
scope: voxelanimtype
label: "Voxel debris stop sound"
see_also: ["ExpireSound", "BounceSound", "StartSound"]
when_omitted:
  kind: value
  value: none
---

A sound registered in the sound list that plays once at the voxel animation's center when the animation is removed, whether it expires over land, a bridge or water or is removed explicitly. Unlike [`ExpireSound`](/keys/expiresound/#scope-voxelanimtype), it also plays on water expiry and explicit removal.

Scenario teardown, save loading and failed creation remain silent. A value naming no registered sound leaves the prior setting in place. It is separate from [`StopSound`](/keys/stopsound/#scope-animtype) on animations and [`StopSound`](/keys/stopsound/#scope-global-rules) for the stop command.
