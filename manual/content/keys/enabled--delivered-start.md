---
key: Enabled
scope: delivered-start
label: Delivered start
summary: Brings each player's starting units in by transport instead of placing them on the map.
see_also: [GDITransport, NodTransport, TouchDown]
when_omitted:
  kind: unchanged
  note: Starts as `no` when the game starts. An omitted assignment keeps whatever the rules files read before it left.
---

Read from `[StartDelivery]`. With `yes`, a skirmish or network match under the Definitive rules opens with a transport for each player, and nobody can give orders until every starting unit is in place. A campaign mission, Capture the Flag, Land Rush, Disc Arena, Horde Defence and Orbital Drop keep their own starts. The other keys of the section do nothing while this one is `no`.
