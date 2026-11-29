# Garrison clearing by flame and chemicals

Option 3 of `_triage/research-garrison-clearing.md`, approved by the user on 2026-11-19. Built in 0.2.15, not run.

## Rule

`GarrisonDamage=` on a warhead (percent, default 0, range 0 to 1000%). When a hit by such a warhead reaches a garrisoned building through `BuildingClass::Take_Damage` (not forced, damage above 0), each occupant also takes the raw damage of the hit times `GarrisonDamage`, after:

- the warhead's `Verses` against the occupant's own armour (`Modify_Damage`, distance 0),
- the occupant's house armour bias and its own armour bias,
- the veteran armour bonus when the occupant has it.

The result is rounded half up with a minimum of 1 point, so small particle hits (the flame stream's `Damage=2`) still count. An occupant brought to 0 is detached from the building, removed from its team, credited to the attacker (`Record_The_Kill`) and deleted, as an assault kill is (`TechnoClass::Kill_Cargo`). A building emptied this way reverts to neutral (`Eject_Garrison(true)`). The building takes its own damage as before; at 25 percent the survivors are thrown out as before.

A warhead that also has `TiberiumFriendlyHeal=` heals an occupant that Tiberium heals or cannot hurt (`Is_Tiberium_Friendly`) by the same share times the heal percent, up to full strength. With the Definitive values the chem spray therefore clears GDI garrisons but heals Nod Cyborgs, mutants and Umagon inside; only flame clears those.

The hit is skipped while one of the building's occupants is taking its shot (`Garrison_Fire_AI` holds a pointer to it).

What spares an object on the map spares an occupant: a game mode's truce between the attacker and the building's house, an occupant type with `Immune=yes`, and the god mode cheat. A warhead with `DamageSplit=` hands occupants the share divided by the split, as it does to objects on the map.

Code: `BuildingClass::Hurt_Garrison` (building.cpp), called from `BuildingClass::Take_Damage` before the base class applies the damage.

## Values (YRPARITY.INI, Definitive only)

| Warhead | `GarrisonDamage=` | Used by |
|---|---|---|
| `Fire` | 20% | Flame stream particles of the Devil's Tongue and Flame Tank (`FireballLauncher`) |
| `Chemical` | 50% | Chem Spray Infantry (`ChemSpray`) |
| `SonicWarhead`, `ARTYHE` | 0 (default) | Left for a play-test |

The `[Fire]` section in YRPARITY.INI repeats `Verses=600%,148%,59%,6%,2%`, because a warhead section without `Verses` reads as 100% on every armour. The dead `[FlameSeeker]`, `[ChemStream]` and `[SonicWave]` projectile sections with `SubjectToTrenches=no` are removed; no Tiberian Sun weapon used them.

Worked from the rules: a Chem Spray shot does 45 x 150% x 50% = 34 to an unarmoured occupant, so Light Infantry (125) die in 4 shots, about 8 seconds. The flame figure depends on how many particles land on the building's cells and is not measured; 20% is the research note's starting value.

## Kill credit

Flame particles passed no attacker to `Take_Damage`. In `ParticleClass::Fire_Behavior_AI` a particle whose warhead has `GarrisonDamage` above 0 now passes its particle system's source object when it is a unit or building, so its kills inside and outside garrisons are credited, give experience, and the victims know their attacker. Other warheads still pass none, so Classic and CnCNet are unchanged.

## Unchanged

The Disc Thrower and Ghost Stalker assault (kill every occupant on entry) is unchanged. Sonic waves and artillery do not reach occupants.

## Determinism and saves

The share uses the same double arithmetic as the original armour code, occupants go in their fixed cargo order, and no random number is drawn. `GarrisonDamage` is in the warhead CRC and saved from format `0x00022F` (`SaveFormat_GarrisonDamage`); an older save takes it from the ruleset it was played on.

## Garrison look: house colour, sandbag ring and sound

Display and sound only, both the GPU world view and the classic view (both draw the same shapes). Built in lane B4c (0.2.19+) and reworked in lane B4d after the user's review ("barricading colors matching is a good idea, sandbags no, the actually structure neither"; the Red Alert 2 reference shows colour on the roof parapet and rooftop fixtures only). Not run. Like the rest of the garrison look it exists only where structures can be garrisoned (`CanBeOccupied=`, set by the Definitive overlay only), so Classic and CnCNet are unchanged. No option.

What carries the holder's colour, and only while a non-neutral house holds the structure:

- **Window barricades** (`Garrison_Barricade_House_Shape`, used by `Draw_Garrison_Barricades`). The plate metal of every GARBARR.SHP frame is moved onto the house ramp: a pixel whose palette colour has saturation at most 8 and luma at least 60 (0..255) takes the ramp entry for brightness 51 + (luma - 60) x 192 / 120 (clamped), so each plate keeps its own shading. The darker plate rim, the firing slit, the soldier's helmet and the small sandbags at the foot keep their colours. One recoloured copy of the file is made per unit palette (the remap ramp is left out of the key) and registered for the GARBARR material maps; same frames, same layout.
- **Roof** (`Draw_Garrison_Accent`, `Garrison_Roof_Shape`, table `GarrisonRoofs` in building.cpp). Per art frame, a designed outline of the roof and polygons round the rooftop fixtures, in pixels from the draw point:
  - The parapet is one continuous band along the outline: every pixel of the art within 1.6 px inside the outline, and within 2.2 px below a front edge (the parapet's outer face). An edge marked `!` in the table (where a taller block hides the roof) is not painted. Each pixel's brightness is its own luma mixed half and half with the median luma of its edge's band, so each face reads as one strip, then x 420/256 onto the house ramp (16 brightest .. 31 darkest).
  - A fixture (roof hut, water tank) is filled: every art pixel inside its polygon takes the ramp entry for its luma x 360/256.
  - The mask is built once per art frame and palette (cache keyed by art, frame and palette checksum), kept for the session as a one-frame shape and drawn after the body through the holder's scheme converter for the cell's tint, at the body's brightness, without a depth write. Nothing is random; the same frame always gives the same pixels.
  - A cap (pitched roofs, glass modules, stepped or multi-block outlines) is a fixture over the top 3 rows of the art's silhouette between two columns: the ridge and the eaves seen from the camera. The tool simplifies the silhouette to at most 19 points and writes it out as an ordinary fixture polygon.
  - A row may name one theatre (`'T'` temperate, `'A'` snow, 0 both). The CA types use different art per theatre; a cap whose silhouette differs between the two gets one row each (CA0001 and CA0003 normal and damaged, CA0002 and CA0010 normal).
  - Every garrisonable type has a design since j22 (0.2.21). Parapet bands: CITY01, CITY02 (with its stair hut), CITY03, CITY04, CITY05, CITY07, CITY09, CITY10, CITY15, CITY16, CITY17, CITY18, ABAN04, ABAN08, ABAN10, ABAN11, ABAN13, ABAN14, ABAN15, CA0004, CA0005, CA0006, CA0015, CA0016. Round roofs: CITY11 (both towers), CITY12, CITY13 (both towers), CITY14. Caps: CITY06, CITY08, CITY22, ABAN01, ABAN02 (roofs, not the domes), ABAN03, ABAN05, ABAN06, ABAN07, ABAN09, ABAN12, CA0001, CA0002, CA0003, CA0010 (module and hall, not the mast). Damaged art with a row: CITY01, CITY02, CITY08, CITY22, CA0001, CA0003, CA0004, CA0005, CA0015; every other damaged frame (ruins) has no roof colour, and the barricades and the flag carry it there.
- **Flag**: unchanged, in the holder's colour.

Not coloured: the walls, cornices and window sills (the B4c facade paint is removed) and the sandbags (the B4c rim is removed; GTSAND.SHP has no remap pixels, so the ring shows its natural colour).

Visibility and clearing: the roof accent and the barricades are shown exactly when the flag is (`Garrison_Sandbags_Shown`: garrisoned, not under construction, not shrouded, not fogged); the roof accent is also hidden while the structure is cloaked and for a neutral or special holder. The garrison signature (holder, count, damaged look) dirties the area on change, so the cached background loses the colour when the structure empties.

Sandbag ring (`Garrison_Wall_Bags`, `Draw_Garrison_Sandbags`), unchanged from B4c apart from the rim and the j22 outlines:

- The ring follows the ground contact of the habitable body. For most types that is the barricade walls. Where the walls are a yard or an annex, `GarrisonRingTable` (twin of `RING` and `RING_BACK` in accent.py) gives the body's front corners, and back corners where completing the parallelogram would take in empty ground:
  - CA0002: the habitat module on its stilts, not the courtyard in front of it (the user: "ca0002 is sandbagging the courtyard more than the habitat module").
  - ABAN02: the whole church, not only the right-hand annex.
  - ABAN03: the house's left wall, not the lamp post beside it.
  - CITY15: the shop, not the planted forecourt under the canopy.
  - CA0010: the module and the hall behind it, with explicit back corners so the ring does not enclose empty ground behind the hall.
  - The barricades keep their walls: their slots are also the shot origins (`Turret_Coord`), which are simulation. On CA0002 the barricades therefore stay on the courtyard walls, in front of the ring.
- The ring is closed: corners are the wall ends (or the table's front corners) from left to right plus a back corner where a "/" run up from the left end meets a "\" run up from the right end (the parallelogram completed from the front walls). Every edge moves out 4 pixels (6 for a face-on wall); the corners are where the moved edges meet. Each edge holds a segment at its start corner and then one segment per 24 pixels at most, joined to its neighbours with the wall connection frames, so corners join and the bags never leave gaps.
- The two back runs and the back corner are drawn before the body, depth-written like the old cell ring; the front runs and the left and right corners (which stand beside the body) after it. The ends of the back runs show past the building's sides.
- Depth of the front runs in the GPU world view (mm22-zfight, after 0.2.34). Each segment is depth-tested and written with an upright plane through its image's bottom row. The body is keyed by the shared `BUILDNGZ` wedge, anchored on the footprint's front corner, while most types' walls stand inside the footprint, so the body was nearer than the bags over its lower walls and hid many of them (measured on frame 0: CA0002 924 of 1125 front-bag pixels over the body, CITY15 443, CITY01 236), and a fringe changed with the 3-row rounding phase of the stepped key after a radar jump. Now `Draw_It` tags the front ring with the body's record (`GpuSprite_Set_Body_Front`, only when the body draw returned its key): on every pixel the body's image covers, a segment keys no deeper than the body's key there less 1, so the whole front run shows over the walls; over open ground it keeps its own plane, so units in front of it are judged as before. The light pass never takes those pixels for the body (their key is one off the body's). The classic view keeps the cut.
- Left to the user: infantry standing at the centre of a cell right in front of a type whose walls stand on the footprint edge (CITY10, parts of CITY15) stand within 1 to 3 rows of the front bags' plane and can be cut by them. A depth change cannot fix that without sinking the bags' lower rows into the ground; drawing the ring a few rows further in on those types would, and changes the approved look.
- No entry gap. Every segment sits at the height of the structure's own cell.

Garrison sound (`Garrison_Sound_AI`, called from `BuildingClass::AI`):

- When the occupant count or holder of a garrisonable structure changes between two of its logic frames, one sound plays at the structure through the normal positional path (`Sound_Effect` with a context, so SPATIAL.INI `[WorldSwap]` can give each cue its own samples):
  - `GarrisonEnterSound` when it is taken: the first occupant, or occupants of a new holder (an assaulter's breach).
  - `GarrisonJoinSound` for each further occupant of the same holder.
  - `GarrisonLeaveSound` when occupants leave (evacuation, red health) or are killed inside (assault, flame, chemicals).
- The keys are `[AudioVisual]` entries read from the active rules when the sound plays; a missing key is silent, so Classic and CnCNet stay silent. Heard only where the local player sees the structure (not shrouded, not fogged), the flag's rule. The first look at a structure only records it, and the record is dropped whenever the frame count does not continue (a new or loaded game), so nothing sounds on a game's first frame.
- Values in YRPARITY.INI and SPATIAL.INI:

| Cue | YRPARITY.INI key (stock sound, played if the swap is removed) | SPATIAL.INI `[WorldSwap]` | Level |
|---|---|---|---|
| Taken | `GarrisonEnterSound=GATEUP1` | `GATEUP1@GarrisonEnter` = `Ambient\amb_slam1.wav` (door slam, 2.7 s) | 0.55 |
| Joined | `GarrisonJoinSound=SANDBAG1` | `SANDBAG1@GarrisonJoin` = `Ambient\metal_thunk_01.wav`, `metal_thunk_02.wav` (a plate set in a window, 0.6 s) | 0.45 |
| Left or cleared | `GarrisonLeaveSound=GATEDWN1` | `GATEDWN1@GarrisonLeave` = `Ambient\elev_doortech1.wav` (door, 1.1 s) | 0.45 |

To change a cue, edit the `[WorldSwap]` line (any samples in `C:\Westwood\SUN\Ambient`), or point the YRPARITY.INI key at another stock sound and delete the swap line. Candidates considered are listed in `_triage/done/c22-garrison-colour.md`.

Proof images: `modernization/graphics/garrison_accent/proof/*.png` from `modernization/tools/garrison_accent/accent.py` (the Python twin of the roof mask, the barricade recolour and the ring; `accent.py emit` writes the C++ table, `accent.py overlay` draws the outlines over the art for tuning). Each sheet holds two Red Alert 2 reference crops, the plain look, five house colours and the damaged art. The j22 sheets (`j22_<type>.png`, `accent.py compare`) hold, per theatre, the 0.2.20 look, the new look in red, blue and green, and the damaged art where it has a row.

## Captured tech structures (structs-1128; built, not run)

Flag. A tech structure's flag now stands on the ground at the right corner of the foundation (`Flag_Anchor` in `building.cpp`): the occupied cell furthest right on the screen (x - y, the lowest of a tie), its right corner moved 48 leptons inward, so the cloth flies away from the building. It was on the top edge of the art, over the middle of the foundation, which put it on the Civilian Array's dish. Foundations: Tech Hospital 3x4, Tech Mech Bay (CITY19, ABAN16) 2x2, Mutant Hovel (CA0008) 2x3, Civilian Array (CAARAY, CASENSOR) 2x2; any other tech type uses its own occupy list. A garrisoned building keeps the roof flag.

Colour. A tech structure held by a player (not a neutral or civilian house) gets the garrison's roof accent in its owner's colour, so ownership reads without the flag: same code (`Draw_Garrison_Accent`, `Garrison_Roof_Shape`), same table rows, shown when `Tech_Flag_Shown`. Rows added to `GarrisonRoofs` (art frame 0 and the damaged frame 1; the rubble frame has none): CAHOSP, one outline round each of the two roof tiers, per theatre; CITY19 (the temperate mech bay), the roof outline; CA0008, the hull; CAARAY, the front edges of the pad (back edges unpainted). Outlines are the convex hulls of each roof's pixels, found by palette index (hospital cream 64 to 68 with the whites, mech bay tan 19 to 24, 48 to 51, 130 and 131, pad greys 43 to 51), and written into `ROOFS` in `accent.py` (`TECH_ROOFS`; `accent.py emit` writes the table). The `ABAN16` snow mech bay and other tech types have no art in the extracted set here, so they get the flag only. A capture dirties the structure's area (`Garrison_Sandbag_Change_Check` now also runs for tech types, with the owner in its signature). Render only.

## What to look at in game

- Definitive skirmish: garrison CITY01, CITY10 and CITY18 in a few house colours and look at normal zoom: the roof parapet is one coloured band, the roof hut or water tank is coloured, the barricade plates are in the house colour, walls and sandbags keep their own colours, bags go all round. Garrison CA0002: the bags go round the glass module, not the courtyard, and the module's top edge is coloured. Garrison a snow house (ABAN05, ABAN12): ridge and eaves coloured. Let it empty: the colour goes. Snow map: same with GASAND bags.
- Garrison sound: the first soldier in gives a door slam, each further soldier a short metal thunk, evacuating or clearing the building a door sound. An enemy garrison under shroud or fog makes no sound.
- Definitive skirmish: garrison a civilian building with Light Infantry, attack it with Chem Spray Infantry: the occupant pips drop one by one in about 8 seconds; the building turns neutral when empty; the kills show on the attacker's score.
- Same with a Devil's Tongue: occupants die over several seconds; Cyborgs last about 1.5 times as long.
- Garrison Cyborgs and spray them: they are not hurt.
- Classic or CnCNet ruleset: flame and chem do nothing to occupants.
