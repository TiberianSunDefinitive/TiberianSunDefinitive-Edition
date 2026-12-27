---
key: GarrisonArt
scope: client-settings
label: "Fortified buildings"
see_also: ["GrassBlades"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini`. With `yes`, a civilian structure that holds soldiers is drawn from its own garrison drawing where one exists for its art, the theatre and its health state: the building with sandbags, crates and a banner in the holder's color. GDI's banner carries the ringed eagle in a box border, Nod's the scorpion tail between double bands, and any other holder's is plain cloth. With `no`, and wherever a drawing is missing, the structure shows the sandbag ring, window plates and roof band instead. The options row "Fortified buildings" (Video, Lights and structures) writes it back. It changes only what is drawn.

The drawing of art `NAME` is `NAME_GT.SHP` in the temperate and Pacific Northwest theatres and `NAME_GA.SHP` in the snow theatre, with a true-color twin of the same name ending in `.TC32`, loose beside the game or in a MIX file. The file has ten frames on a canvas centered on the structure's draw point: the body, the damaged body, then the banner marks over each (GDI black, GDI white, Nod black, Nod white). An empty frame counts as missing.
