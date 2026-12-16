---
key: Catalog
scope: orbital-drop
label: Orbital Drop
summary: The units a side can buy into its transports, in the order the bay panel lists them.
see_also: [Bay, Dropship]
when_omitted:
  kind: value
  value: "E1,E2,MEDIC,ENGINEER,JUMPJET,GHOST,SMECH,LIMPET,APC,LPST,MMCH,HVR,JUGG,MOBILEMP,SONIC,HMEC"
  note: For the Nod side, `E1,E3,ENGINEER,CYBORG,CYC2,BGGY,BIKE,LIMPET,SAPC,TTNK,SUBTANK,ART2,REPAIR,REAPER,STNK`.
---

Read from `[OrbitalDrop]` in the mode's rules file. The Nod side reads its own from `[OrbitalDropNod]`. The list names infantry and vehicle types, separated by commas. A name the rules do not have is left out, as is a repeated one.
