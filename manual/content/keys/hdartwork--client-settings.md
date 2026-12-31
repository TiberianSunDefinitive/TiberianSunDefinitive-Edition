---
key: HdArtwork
scope: client-settings
label: "HD artwork"
summary: Deprecated HD artwork toggle; true-colour HD terrain, sprites and models are always active.
no_effect: true
see_also: ["GarrisonArt", "ZoomDetail", "SmoothStructureAnims"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini` and ignored. Objects with HD artwork are always drawn from it: structures, vehicles and animals with a `.TC32` file, the Obelisk of Light's visor and the Nod SAM site's launcher with files of their own (`NTOBEL_AHD`, `NTSAM_AHD`), the Nod Laser Turret's lift and gun (`NTLASRUP`, `LASERGUN`), soldiers with a sheet of their own (`E1GDI.SHP`, `E2HD.SHP`), the burning and the webbed soldier, the bodies that dead soldiers leave, and civilian structures with a garrison drawing. "Fortified buildings" ([`GarrisonArt`](/keys/garrisonart/#scope-client-settings)) and "Full detail when zoomed" ([`ZoomDetail`](/keys/zoomdetail/#scope-client-settings)) remain independent Video settings.

The GPU world view always uses the art of the `HD` folder where present: terrain tiles from the folder of the map's theatre, `.TC32` sprites from `HD\Sprites\` and the theatre's `Items\` folder, and `.VXL` models from `HD\Voxels\`. Each tile, sprite or model without a file there keeps its original art.

The folder of a theatre is `HD\Terrain\<suffix>\`, named after the file extension of its tiles: `TEM`, `SNO` or `PNW`. Its tiles lie in `terrain.hdp`. A theatre that builds on another one, as Pacific Northwest does on Temperate, takes HD tiles from its own folder only: a tile whose 8-bit file is Temperate's keeps its 8-bit picture.

A folder that also holds `ground.hdg` gives its theatre continuous ground: the ground comes from the pictures of that file, one or more for each kind of ground, and the tiles' pictures in `terrain.hdp` lie over it. The two files are used together or not at all. If one is missing or damaged, or the graphics card has too little free video memory for them, the theatre draws its 8-bit tiles and the log says why. They take up to 880 MB of video memory, and the log gives the amount. When the pictures in view need more than that, all of them are drawn at half the detail until they fit again.

Sand and rough ground that touch a shore, a dry bank or a sea cliff run on under its tiles, and the pieces that lie on a beach count as sand. Past the end of the beach that ground gives way to the usual one over one to two cells.

On continuous ground, Tiberium turns what it stands on: clear, green, rough, mossy and packed earth ground and the ground of fields goes over into the glowing growth of that file. The richer the crop, the more of it shows, and it ends about one cell beyond the field. A Tiberium tree counts as the richest crop. A cell under the fog of war keeps what was last seen there.

What glows on continuous ground, such as that growth, liquid Tiberium and crystals, keeps 70 percent of its light at night. The glow swells and fades by a twelfth every six to ten seconds, in patches about nine cells wide.

A folder with continuous ground may hold two lists of the mouths from which Tiberium growth coughs up gas: `mouths.txt` for the pictures in `terrain.hdp` and `mouths_things.txt` for terrain objects. Each line is one mouth: the name of the picture or of the TerrainType, the cell of the tile, x and y in that cell, the height in levels, the radius in pixels, the way it blows as x and y on the screen, how far it opens to the viewer from 0 to 1, its color (0 green, 1 teal, 2 amber) and the number of its cluster. A line that cannot be read is skipped, and the log says how many were. `puff.hdp` holds the pictures of the gas; without it the gas is drawn plainer. The gas is drawing alone, and with [`DetailLevel`](/keys/detaillevel/#scope-client-settings) at `0` there is none.

A theatre's HD folder may hold two files of light that shows at night: `glow.hdp` for the pictures in `terrain.hdp` and `glow_things.hdp` for terrain objects and the roofs of tunnels, each with one map for every picture that shines. The light is whole at full night, fades out toward morning, and shows by up to 35 percent in a dark ion storm. Where a picture has such a map, the glow of its own colors is not added as well. The light swells with the mouths that `motion.hdp` moves. Lamps in the lit tunnels of the Pacific Northwest burn steadily: there, light with at least as much red as green does not swell. A terrain object uses the map of the frame it shows, or else that of its first frame. Without these files the ground is drawn as before.

With `glow.hdp`, sea foam near the shore glows blue-green at night, strongest beside an algae bloom, and rivers do not. In fair weather up to 60 small lights drift over the pictures that shine. With [`DetailLevel`](/keys/detaillevel/#scope-client-settings) at `0` neither the foam nor such lights shine.

For a sprite the first of these files that exists is drawn: `HD\Terrain\<suffix>\Items\<name>.TC32`, `HD\Sprites\<name>.<suffix>.TC32`, the same two of the theatre it builds on unless the 8-bit file is the theatre's own, and `HD\Sprites\<name>.TC32`. It must have the canvas size and the number of frames of the 8-bit file, else the log names it and the next one is tried. Tiberium that is another type's art file in other colours, such as the blue `TIB2_01` drawn from `TIB01`, takes HD art by its own name.

A terrain object whose HD file carries the theatre's suffix can have up to seven more pictures beside it, `<name>~B.<suffix>.TC32` to `<name>~H.<suffix>.TC32`, lettered without a gap. Each needs the canvas size and the number of frames of the 8-bit file, else the row ends before it and the log names it. The cell decides which picture stands there, so a place always shows the same one; from four pictures on, two neighbors of one kind never show the same. A plant that Tiberium changes keeps the number of its picture through all its stages. A material map pack names such a picture `<name>~B.<suffix>`.

A terrain object is drawn from a 3D model where one exists, and from its picture otherwise. The first of these files is used: `HD\Terrain\<suffix>\Meshes\<name>.TSM`, `HD\Terrain\Meshes\<name>.TSM` for art that all theaters share, and the file of the theater that the map's own one takes the picture from. `<name>_LO.TSM` beside it is the model for the far view, and `<name>~B.TSM` to `<name>~H.TSM` belong to the further pictures. A model has a single part named `ROOT`, whose origin is the point of the ground the object stands on. Traffic signals stay pictures, since their lamps are frames of the picture.

At night an HD sprite takes the light of lamps, headlights and shots on its relief, as the 8-bit frame it stands for does; the relief is that of the material map of that frame, or of the picture itself where a pack names one. The glow plane of the file holds what shines by itself. The glow of a structure goes out with its power, as its 8-bit windows do.

In a file whose header has the flag 16, the glow plane of each frame with the flag 64 marks lit window panes. Such art shows the glass dark, as it is by day. At night, while the structure's windows are lit, a marked pane is drawn in warm lamplight, stronger the higher the plane's value and darker on the bars of the window. A bright pixel in a marked place is a lamp and keeps its color.

The alpha of a shadow frame is the strength of the shadow, so it can have a soft rim. A file made for Temperate's or Snow's palettes, whose header names `ISOTEM.PAL`, `UNITTEM.PAL`, `ISOSNO.PAL` or `UNITSNO.PAL`, has whole shadows instead: every pixel of theirs above zero is drawn at full strength.

In the morning and the evening the shadow of an HD picture grows by as many pixels as that of the 8-bit frame it stands for. While the game draws soft shadows, a whole shadow gets the soft rim of the 8-bit ones at every hour. A shadow with a rim of its own keeps it; one whose rim is hardly wider than a pixel is drawn as the art shows it at noon and gets softer the longer it grows.

HD sprites are read with the map, and playing a map of another theatre frees the memory of those no longer needed.
