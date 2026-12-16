---
key: Dropship
scope: orbital-drop
label: Orbital Drop
summary: The transport that brings a side's waves in.
see_also: [Bay, FlightBase, SurfaceFrames]
when_omitted:
  kind: value
  value: "DSHP"
  note: For the Nod side, `MNTK`.
---

Read from `[OrbitalDrop]` in the mode's rules file. The Nod side reads its own from `[OrbitalDropNod]`. It names an aircraft or a vehicle, and a vehicle here should be able to tunnel: it comes up at the landing place instead of flying in. A name no type has falls back to GDI's transport.
