---
key: Bay
scope: orbital-drop
label: Orbital Drop
summary: The structure each player's waves are sent from.
see_also: [Dropship, Catalog]
when_omitted:
  kind: value
  value: "GADROP"
  note: For the Nod side, `NATUNL`.
---

Read from `[OrbitalDrop]` in the mode's rules file. The Nod side reads its own from `[OrbitalDropNod]`. A name no structure type has falls back to GDI's bay. The bay a player captures serves them whichever side it belongs to.
