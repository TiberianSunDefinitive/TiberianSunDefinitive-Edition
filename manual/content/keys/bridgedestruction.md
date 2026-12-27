---
key: BridgeDestruction
summary: Starting state of the destroyable-bridges option for a multiplayer or skirmish match.
see_also: [DestroyableBridges, BridgeStrength]
when_omitted:
  kind: value
  value: "yes"
---

The value seeds the match's bridge option as the rules are read, and the setup screen then writes over it. The resulting option replaces the scenario's own [`DestroyableBridges`](/keys/destroyablebridges/) flag once the map has been read, and that flag is the first half of the test a blast makes when it reaches a span — [`BridgeStrength`](/keys/bridgestrength/) covers the roll that follows. A campaign game never consults the option and takes the flag from the map instead.
