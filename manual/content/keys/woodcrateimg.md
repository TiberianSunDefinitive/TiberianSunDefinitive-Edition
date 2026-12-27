---
key: WoodCrateImg
summary: The OverlayType used for every crate the engine places itself.
see_also: ["system:crates"]
when_omitted:
  kind: value
  value: none
---

Both engine-driven placements use this overlay: the random crates scattered outside a campaign and the crate dropped by a destroyed [`CarriesCrate=yes`](/keys/carriescrate/) vehicle. It is also the second of the two overlays tested when a campaign crate is collected, where it selects [`WoodCrate`](/keys/woodcrate/).

With no OverlayType named here, neither placement puts a crate down.

Naming the same OverlayType here and in [`CrateImg`](/keys/crateimg/) makes [`SilverCrate`](/keys/silvercrate/) unreachable; [Choosing the result](/systems/crates/#in-a-campaign) covers why.
