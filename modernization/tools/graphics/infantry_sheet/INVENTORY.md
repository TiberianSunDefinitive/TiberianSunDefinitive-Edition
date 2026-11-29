# Infantry inventory for the sheet pipeline

Sources: `rules.ini` and `firestrm.ini` `[InfantryTypes]` (firestrm.ini keys override rules.ini),
the loose `art.ini` plus `ARTFS.INI` (copy extracted from the MIX at
`modernization/tools/batch12/raw/ARTFS.INI`), `YRPARITY.INI`, the SHP files, and `C:/Westwood/SUN/Cameos/manifest.json`.
Checked 2026-11-16. `infantry_lib.unit_info()` reads the same files, so `py -I make_inputs.py <TYPE>`
shows the current values.

## How the game finds the art

- Sprite: `<Image>.SHP`, where `Image=` comes from the rules section only (objtype.cpp
  `ObjectTypeClass::Read_INI`); a loose file in the game folder wins over the MIX (`Retrieve_Or_Loose`).
  `art.ini [WEEDGUY] Image=CHAMSPY` is therefore not used: WEEDGUY draws the loose `WEEDGUY.SHP`.
- Sequence and cameo: the art section named after the image (`Read_Sequence_INI`,
  `TechnoTypeClass::Post_Load`), the cameo falling back to the type's own art section.
- True colour: the engine looks for `<Image>.TC32` beside the SHP and accepts it when the canvas size and
  frame count match the SHP (`TcRegistry::OnShpRetrieved`). One image means one TC32, so types that share
  an image (CIV4 to CIV6, CTECH, HUEY, ELCAD) share the new art.
- `YRPARITY.INI` adds no infantry types. It sets occupier and assaulter keys on E1, E2, E3, CYBORG, MUTANT,
  MWMN, MUTANT3, UMAGON and GHOST, which do not affect art.
- E1 alone has the engine's extended frames: `E1GDI.SHP` / `E1NOD.SHP` with 1544 frames (30-frame run and
  crawl cycles at 292 to 771, infantry.cpp `Render_Shape_Number` and `Get_Image_Data`). Every other type
  keeps the frame count of its original SHP.

## Sequence layouts

Frame numbers are body frames; the second half of every SHP holds the shadows of the first half.
`start, count, jump` as in art.ini: a block of `count` frames per facing, the next facing `jump` frames on;
jump 0 means one block for all facings.

| Layout | SHP frames | Body frames |
|---|---|---|
| E1Sequence | 584 | Ready 0-7 (one per facing; Guard is the same). Walk 8-55 (6 per facing). Idle1 56-70 (15, facing W). Idle2 71-84 (14, facing E). 85 unused. Prone and Crawl 86-133 (6 per facing; Prone is the first crawl frame). Die1 134-148 (15). Die2 149-163 (15, explosion). FireUp 164-211 (6 per facing). FireProne 212-259 (6 per facing). Down 260-275 and Up 276-291 (2 per facing, standing to prone and back). Die3 to Die5 point at frame 0. ARTFS.INI adds Struggle 0,6,0 (webbed), which reuses frames 0-5. |
| MedicSequence | 614 | As E1Sequence, but FireUp and FireProne are both 292-306: the 15-frame heal, one block for every facing. |
| JumpjetSequence | 902 | Ready, Walk 8-55 (Crawl is the same block), FireUp 164-211 (FireProne the same), Idle1 56-70, Idle2 71-85, Die1, Die2, Fly 292-339, Hover 340-387, FireFly 388-435 (6 per facing), Tumble 436-450 (15). Prone, Down and Up point at frame 0; 86-133 and 212-291 are unused. |
| CyborgSequence (CYC2) | 616, canvas 51x69 | Ready 0-7, Walk 8-79 (9 per facing), Idle1 80-94, Idle2 95-109, Prone and Crawl 110-181 (9 per facing), Die1 182-196, Die2 197-211, FireUp 212-259, FireProne 260-307 (6 per facing). Down and Up point at frame 0. |
| DoggieSequence | 238, canvas 67x50 | Ready 0-7, Walk 8-55, FireUp 56-87 (4 per facing), Down 88-90, Up 89, Prone 90, Idle 91-98, Die1 to Die4 99-108, Die5 109-118 (fire). No crawl. |

CYBORG uses E1Sequence on a 740-frame SHP: frames 292-369 (burning and exploding deaths) are never
referenced, so the pipeline leaves them as they are. `[WeedSequence]` exists in art.ini but no type uses it now.

## Types

Side is `Owner=`. HD cameo: installed in `C:/Westwood/SUN/Cameos` (manifest.json). Build: how close the
body is to the light infantry. Route: rules = can be derived from the finished light infantry frames by
pixel rules, as `build_nod_e1.py` made the Nod set; drawn = needs drawn art through this pipeline.

| Type | Name | Image (sprite source) | Side | Weapon | Layout | Cameo | HD | Build | Route |
|---|---|---|---|---|---|---|---|---|---|
| E1 | Light Infantry | E1 / E1GDI, E1NOD (parked) | GDI, Nod | Minigun | E1Sequence | E1ICON | yes | the base | done, parked |
| E2 | Disc Thrower | E2 (MIX) | GDI | Grenade (disc) | E1Sequence | E2ICON | no (generated, not installed) | soldier with an arm launcher; overarm throw | drawn, with a second fire key (frame 3 of the throw) |
| E3 | Rocket Infantry | E3 (MIX) | Nod | BAZOOKA | E1Sequence | E4ICON | no | soldier with large gear (shoulder launcher) | drawn |
| MEDIC | Medic | MEDIC (MIX) | GDI | Heal | MedicSequence | MEDIICON | yes | soldier body, medical kit; kneeling heal | drawn, heal row from the original sprite |
| WEEDGUY | Chem Spray Infantry | WEEDGUY (loose; per art.ini comment the FS Elite Cadre sprite) | Nod | ChemSpray | E1Sequence | WEATICON | no | soldier with large gear (sprayer, tanks) | drawn |
| ENGINEER | Engineer | ENGINEER (MIX) | GDI, Nod | none | E1Sequence | ENGNICON | no | soldier body, case, no weapon | drawn (the light infantry's rifle cannot be removed by rules); one design for both sides, house colour on the accents |
| MUTANT | Mutant | MUTANT (MIX) | GDI, Nod | Vulcan | E1Sequence | MUTCICON | no | different body (mutant, mixed clothing) | drawn |
| MWMN | Mutant Soldier | MWMN (MIX) | GDI, Nod | Vulcan | E1Sequence | MUTCICON | no | different body (mutant woman) | drawn |
| MUTANT3 | Mutant Sergeant | MUTANT3 (MIX) | GDI, Nod | Vulcan | E1Sequence | MUTCICON | no | different body (mutant) | drawn |
| CIV1, CIV4 | Civilian | CIV1 (MIX) | neutral | none | E1Sequence | none | - | different body (civilian) | drawn, no cameo |
| CIV2, CIV5 | Civilian | CIV2 (MIX) | neutral | none | E1Sequence | none | - | different body (civilian) | drawn, no cameo |
| CIV3, CIV6, CTECH | Civilian, Technician | CIV3 (MIX) | neutral | none; CTECH Pistola | E1Sequence | none | - | different body (civilian) | drawn, no cameo; fire rows kept for CTECH's pistol |
| JUMPJET | Jumpjet Infantry | JUMPJET (MIX) | GDI | JumpCannon | JumpjetSequence | JJETICON | yes | soldier with large gear (jet pack, wings) | drawn; fly, hover, fire-in-flight and tumble rows from the original sprite |
| DOGGIE | Tiberian Fiend | DOGGIE (MIX) | neutral | FiendShard | DoggieSequence | none | - | not a person | not for this pipeline: needs its own base sheet |
| CYC2 | Cyborg Commando | CYC2 (MIX) | Nod | CyCannon | CyborgSequence | CYBCICON | no | different body (large cyborg, own canvas) | drawn |
| UMAGON | Umagon | UMAGON (MIX) | GDI | Sniper | E1Sequence | UMAGICON | no (the user objected to the HD attempt) | different body (woman, long rifle) | drawn |
| GHOST | Ghost Stalker | GHOST (MIX) | GDI | LtRail | E1Sequence | GOSTICON | yes | different body (large, railgun) | drawn, with a second fire key (frame 4) |
| MHIJACK | Mutant Hijacker | MHIJACK (MIX) | Nod | none | E1Sequence | CHAMICON | no | different body (mutant), no weapon | drawn |
| SLAV, ELCAD | Slavick, Elite Cadre | SLAV (MIX) | Nod (ELCAD) | none (SLAV); Vulcan3 (ELCAD) | E1Sequence | WEATICON | no | soldier body (white helmet, light armour) | drawn. A pixel-rule copy of the Nod set would keep the light infantry's rifle, but the SLAV sprite fires a long orange stream from its own weapon (FireUp), so rules alone would break the weapon rule; at most a stopgap |
| CHAMSPY | Chameleon Spy | CHAMSPY (loose, dated 2026-11-14) | Nod | none | E1Sequence | CHAMICON | no | soldier body in camouflage, no weapon (the loose sprite's fire frames are empty) | drawn, 2 sheets. A recolour of the Nod set would give the spy the light infantry's rifle, which the brief rules out (a unit without a weapon carries none) |
| TRATOS | Tratos | TRATOS (MIX) | neutral | none | E1Sequence | none | - | different body (old man) | drawn, no cameo |
| CYBORG, HUEY | Cyborg, Huey | CYBORG (MIX) | Nod | Vulcan3 | E1Sequence (740-frame SHP) | CYBIICON | yes | different body (cyborg) | drawn |
| OXANNA | Oxanna | none | neutral | Vulcan | E1Sequence | none | - | - | no OXANNA.SHP on this machine (not in the MIX extraction, not loose); nothing to redraw |

Cameo note: the loose cameo SHPs `WEATICON`, `UMAGICON`, `UMAGICOM`, `GHSTICON`, `MWMNICON`, `MUTMICON` and
`GMUTICON` in the game folder (3104 bytes each, 2026-11-06) show only a red grid with `CAMEO.PAL`. The tools
use the MIX copies, which show the real pictures.

## Totals

- 29 infantry types (24 in rules.ini, 5 added by firestrm.ini) on 23 images. Without E1: 28 types on 22
  images; 21 of those images have a sprite (OXANNA has none).
- By rules alone: none. The builder first named SLAV (with ELCAD) and CHAMSPY; the independent check
  (2026-11-16) moved both to drawn art, because a pixel-rule copy keeps the light infantry's rifle while the
  SLAV sprite fires a long orange stream from its own weapon and the spy carries no weapon. Either could still be made by rules as an
  explicit stopgap if the user asks for one.
- Drawn art through this pipeline: 20 images (E2, E3, MEDIC, WEEDGUY, ENGINEER, MUTANT, MWMN, MUTANT3, CIV1,
  CIV2, CIV3, JUMPJET, CYC2, UMAGON, GHOST, MHIJACK, SLAV, CHAMSPY, TRATOS, CYBORG), 26 types counting the
  shared images.
- DOGGIE needs drawn art with its own base sheet; OXANNA needs a sprite first.
- By build: soldier body like the light infantry: E2, MEDIC, ENGINEER, SLAV, CHAMSPY. Soldier with large gear:
  E3, WEEDGUY, JUMPJET. Different body: MUTANT, MWMN, MUTANT3, CIV1 to CIV3, CYC2, UMAGON, GHOST, MHIJACK,
  TRATOS, CYBORG, DOGGIE.

## Recommended order

1. Pilot: MEDIC and E3. Together they cover both base sets (GDI and Nod), an installed HD cameo and an
   original cameo, a soldier body and large gear, and a sequence block the light infantry lacks (the heal).
2. Buildable units with an HD cameo: JUMPJET, CYBORG (with HUEY), GHOST.
3. Other buildable units: E2, ENGINEER, WEEDGUY, CYC2, MHIJACK, UMAGON.
4. Forgotten, built from the mutant hovel: MUTANT, MWMN, MUTANT3.
5. SLAV with ELCAD and CHAMSPY, drawn (a pixel-rule stopgap only if the user asks for one).
6. Civilians and named characters: CIV1, CIV2, CIV3 (with CTECH), TRATOS.
7. DOGGIE with a base sheet of its own; OXANNA only if a sprite turns up.

Each image costs 4 generated sheets (2 for units without a weapon: ENGINEER, MHIJACK, CHAMSPY, CIV1,
CIV2, TRATOS), so all 21 images with a sprite take 72 generated sheets.
