---
key: SurfaceFrames
scope: delivered-start
label: Delivered start
summary: How long before touch down a tunnelling transport starts to surface.
see_also: [TouchDown, NodTransport]
when_omitted:
  kind: unchanged
  note: Starts as `140` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`, in frames, held between 0 and 900. A tunnelling transport is sent this long before the frame [`TouchDown`](/keys/touchdown/) sets. A value shorter than the vehicle takes to come up leaves it still rising on that frame; the units leave on time all the same.
