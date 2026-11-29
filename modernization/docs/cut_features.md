# Tiberian Sun / Firestorm: catalogue of cut and unfinished content

> The file-level sweep of abandoned assets (2026-11-19), with corrections to B2, B4, A5 and section 4, is in [abandoned_assets.md](abandoned_assets.md).

Status: research only. No game or engine files were changed. Prepared 2026-11-08 for the request "Restore cut features from the game". It follows the standing constraint that stock factions and build trees stay as they are for now.

## 0. Method and how to read this

**Data audited:** the shipped 2.03 MIX archives in `C:\Westwood\SUN`. Those are `TIBSUN.MIX` with its nested LOCAL, CACHE, CONQUER, SIDEC01/02, SIDENC01/02, SPEECH01/02, SOUNDS, TEMPERAT, SNOW, ISOTEMP and ISOSNOW archives; `patch.mix`; `expand01.mix` with ECACHE01, E01SC01/02, E01VOX01/02, SOUNDS01, TEMPERAT, SNOW, ISOTEMP and GMENU; the side and map archives SIDECD01/02, E01SCD01/02, MAPS01-03 and MULTI; and SCORES.

- **Indexing:** I indexed every MIX recursively, 41 containers and 5,099 file IDs. File names were resolved by CRC: I took every identifier in every shipped INI and in the engine string literals, added the usual suffix and theater-letter variants, and brute-forced the speech names (`NN-[I/N…]NNN.AUD`) and 2- to 4-character cameo names (`xxxxICON.SHP`). Every unit, building, art and sound file in the non-tile archives resolved, except for a handful of anonymous SHPs listed in section 4.
- **Rules model:** "Final" means RULES.INI from patch.mix or expand01.mix (identical, 239,399 bytes) plus FIRESTRM.INI (34,504 bytes), and ART.INI plus ARTFS.INI. Sound data is SOUND01.INI layered over SOUND.INI.
- **Engine:** I read `C:\Westwood\SUN\OpenTS-src\code` without modifying it.

> **Tooling note:** `snapshots\pre-buildanim2\tools\mixread.py` decrypts the Blowfish header with a 32-bit word swap. That is wrong for pycryptodome: TIBSUN.MIX then decodes to 28,287 entries instead of the correct 17, and the earlier `TIBSUN.MIX_*.ini` extract is not ART.INI. The correct call is `Blowfish.new(key, MODE_ECB).decrypt(block)` with no swap. Plain or unencrypted MIX files such as patch.mix were unaffected. The corrected scripts are in `%TEMP%\cutscan\` (`mixindex.py`, `names.py`, `analyze.py`, `orph.py`, `probe.py`).

**Legend**

- **Category:** **A** means the assets are present and complete in the shipped data: rules, art, image, cameo where one is needed, and voice. **B** means partially present. **C** means the item is known only from betas, press or developer statements, with no assets.
- **Effort:** S means INI or flag work only. M means some engine work or new art such as a cameo. L means a new subsystem or a lot of new art.
- **Tree impact** says whether restoring the item changes the stock GDI/Nod sidebars or balance, and how to avoid that.

**Sources cited (abbreviations)**

- [TCRF] https://tcrf.net/Command_%26_Conquer:_Tiberian_Sun
- [TCRF-S] https://tcrf.net/Command_%26_Conquer:_Tiberian_Sun/Unused_Sounds
- [CNCNZ-T] https://cncnz.com/features/command-conquer-trivia/3/ (trivia #24 and #25)
- [WIKI] https://en.wikipedia.org/wiki/Command_%26_Conquer:_Tiberian_Sun (development section, citing Adam Isgreen 2007)
- [PPM-1] https://ppmforums.com/post-220587/command-and-conquer-deletedcut-assets/
- [PPM-2] https://www.ppmforums.com/topic-4271/ (SMIFFGIG's summary of developer statements)
- [PPM-3] https://ppmforums.com/post-461986/unused-alpha-concepts-etc/
- [RUBICON] https://www.moddb.com/mods/tiberian-sun-rubicon/videos/dropship-loadout-restored1 (a mod that restored the dropship loadout)
- [VINI] https://vinifera.readthedocs.io/en/master/Miscellaneous.html
- [ARES] https://ares-docs.readthedocs.io/zh-cn/latest/restored/index.html

---

## 1. Items that are NOT cut (they shipped). Do not "restore" them

The request named several items that are already in the stock game:

| Item | Shipped as | Evidence (final rules) |
|---|---|---|
| Mobile War Factory | FS `MOBWARG` (GDI, TL10, Pre=GAWEAP,GAPLUG) / `MOBWARN` "Fist of Nod" (TL10, Pre=NAWEAP,NATMPL), deploy into `DGWEAP`/`DNWEAP` | `MWAR_NOD.VXL/HVA` (expand01), `MWAR.SHP`, `MWARMK.SHP` (192x168, 40 frames), `MWARICON` |
| Mobile Repair Vehicle | TS `REPAIR` (Nod, TL7) | `REPAIR.VXL`, `RBOTICON` |
| GDI hover unit | TS `HVR` Hover MLRS (TL7) | `HVR/HVRTUR.VXL`, `HOVRICON` |
| Mammoth Mk.II | TS `HMEC` (TL10, GATECH) | `HMEC.VXL`, `HMECICON` |
| Juggernaut | FS `JUGG` (TL6), deploys to `DJUGG` | `JUGGER.SHP`, `JUGGICON` |
| Limpet Drone | FS `LIMPET` (TL3, GDI and Nod), `DLIMPET`. Definitive rules: the deployed mine is a proximity mine with a small EM burst (`ProximityMine=`, [unit_behaviour.md](unit_behaviour.md)); Classic, CnCNet and the campaign keep the latch | `LIMPED.SHP`, `LIMPICON`, voices `LIMPQ3/4`, `LIMPC3/4` |
| Mobile EMP | FS `MOBILEMP` (TL6); `CMOBILEMP` (charged, TL-1, used in 1 map) | `M_EMP.VXL`, `MEMPICON` |
| Mobile Stealth Generator | FS `SGEN` (TL9) / `MSTL` deployed | `SGEN.VXL`, `MSTLICON` |
| Hunter-Seeker | `HuntSeekSpecial` superweapon spawns `GHUNTER`/`NHUNTER` (Seeker Control GAPLUG2 / Temple) | `GGHUNT.SHP` 73x73 16 frames; `DETNICON` |
| Chemical missile | `ChemicalSpecial` (Nod silo with `AuxBuilding=NAWAST`) | `CHEMICON` |
| Tiberium Waste Facility, Weed Eater | `NAWAST` (TL10, Pre=NAMISL), `WEED` (TL10) | full art and cameos |
| Ion storms | 10 stock maps set `IonStorms=yes`. The engine crashes aircraft and powers down ion-sensitive locomotors (`ion.cpp` `Ion_Storm_Begin`), and lightning honours `LightningRod` | `IONSTORM.AUD` theme |
| Tiberium meteorites | 11 stock maps set `Meteorites=yes` (`special.cpp` IsTiberiumMeteorites); `IsMeteor` anims make craters (`anim.cpp:779`, `CraterLevel=1`) | METEOR1/2, METHIT1 sounds |
| Veinholes and vein monster | `VEINTREE`, `VeinholeWH`, `IsVeinholeMonster` overlay | `VEINHOLE.TEM/SNO`, `VEINS`, `VEINATAC` |
| Terrain deformation | `Deform`/`DeformThreshhold` on warheads (e.g. `IonWH Deform=10%`) → `Map.Deform_Terrain` (`combat.cpp:575,720`). OpenTS adds `smartdeform.cpp` | CR1-CR6 craters |
| Destroyable bridges, tunnels, hover over water | `DestroyableBridges=yes`, `BridgeStrength=1500`, `tunnel.cpp`, `tube.cpp`, `hover.cpp` | — |
| Spotlights (map-placed) | `GASPOT HasSpotlight=true`, used in 30+ campaign maps; `TEVENT_ENEMY_IN_SPOTLIGHT` | — |
| Day/night *static* lighting and FS "Get Dark/Get Light" | `[Lighting]` per map, FS local variables `Get Dark`/`Get Light` in expand01 | — |

**Not found in any data, and not in betas as far as sources show:** a GDI hover tank (as opposed to the Hover MLRS) and a Nod Hover MLRS. These are category C at best. [PPM-2] only records "a Mammoth Mk2 was planned", and that unit shipped.

---

## 2. Category A: assets present and complete in the shipped data

### A1. Dropship Loadout screen (pre-mission unit selection) — mechanic/UI
- **What:** Before a campaign mission, the player loads units into 1–3 Orca dropships, which deliver them at the start. It was "cut although fully developed" [WIKI]; [TCRF] lists it under Mechanics, and [PPM-2] does too. The Rubicon mod restored it in vanilla [RUBICON].
- **Assets present:**
  - In TIBSUN/CACHE: `LOADOUT.SHP` (320x26, 6 frames), `PILOTLIT.SHP` (80x34, 3 frames), `DROPUP.SHP`/`DROPDOWN.SHP` (30x23, 3 frames), and `DROPSHIP.PAL`.
  - In TIBSUN/LOCAL: `DROP0001-0003.SHP` (640x400 backgrounds for 1, 2 and 3 ships) and `DGREEN1-4.SHP` (116x78, 5 frames).
  - `XXICON.SHP` (the no-cameo placeholder) is in CONQUER.
  - The aircraft `DSHP` has full rules (`IsDropship=yes`, `Passengers=5`), `DSHP.VXL/HVA`, voices 30-Ixxx, and the `DROPUP1`/`DROPDWN1` sounds.
- **Engine:** Fully present in OpenTS. `dropship.cpp` provides `Dropship_Screen()` and `DropshipLoadoutClass`. The screen is called from `scenario.cpp:414` when `[Basic] StartingDropships>0` (read at `scenario.cpp:3756`). All 57 stock campaign maps set `StartingDropships=0`, so it never runs. It is untested in OpenTS: check the ConvertClass/palette path under the modern renderer and the 640x400 backdrop scaling.
- **Effort:** S–M. Set the key per map, then test and fix the UI under the new renderer.
- **Tree impact:** None. It only offers units the player already has access to. Make it an opt-in for specific missions or a "campaign option". Note that stock missions that start with reinforcements would be rebalanced.
- **Recommendation:** HIGH. This is the most complete cut feature.

### A2. Threat Rating Node (GDI Upgrade Center add-on) — building/mechanic
- **What:** An upgrade plug that switches the house's auto-targeting from crude to "careful per-type" threat weights [TCRF]. Its graphics were reused for the FS Drop Pod Node [TCRF][PPM-2].
- **Assets:** The rules section `GAPLUG1` is complete (`IsThreatRatingNode=true`, `PowersUpBuilding=gaplug`, Cost 500, Power -20, TL-1). It is in [BuildingTypes]. The image is `GAPLUG_D` in TEMPERAT and SNOW (144x120, 30 frames) and the cameo is `RAD1ICON`; both are **shared with FS `GAPLUG4` (Drop Pod Node)**.
- **Engine:** Wired. `builtype.cpp:1283` reads it, `building.cpp:2426/3887/3970` call `House->Activate_Threat_Node()` (`house.cpp:8060`), and `TechnoClass::Target_Threat` (`techno.cpp`) branches on `IsThreatRatingNodeActive`.
- **Effort:** S for the rules. M if it needs its own art or cameo to avoid confusion with the Drop Pod Node.
- **Tree impact:** **Yes.** It adds a fourth GDI upgrade option and changes GDI unit AI targeting. Restore it only behind a skirmish or game option, or give the effect to AI houses only, which changes no sidebar.
- **Recommendation:** MEDIUM. Consider the AI-only use.
- **Original effect is moot:** every house built from a house type already has `IsThreatRatingNodeActive=true` (`HouseClass` constructor), so the careful per-type targeting the node switched on is on for everyone and the plug adds nothing to it.
- **Restored 2026-11-16 (b40-threat-rating-node, built, not run), Definitive rules only:** `[GAPLUG1]` in `YRPARITY.INI` sets `TechLevel=10`, `ThreatNode=yes`, `AIBuildThis=no` and the Civilian Array's threat sensor keys (with `ThreatSensorNeedsPower=yes`, since it draws 20 power). It stays a GDI Upgrade Center plug (Cost 500, Power -20, Prerequisite GAPLUG, Owner GDI, all original values). It is now the owner's threat sensor rather than a targeting upgrade, can be built once per match per house, and is lost for good to an enemy spy entering its Upgrade Center or with the Upgrade Center (destroyed, sold, captured) or its own sale. GDI only: Nod has no structure that takes plugs. It still shares the Drop Pod Node's plug image and cameo (`GAPLUG_D`, `RAD1ICON`); its own art is an open decision. Details: `civilian_radar_threat_plan.md` section 11.3.

### A3. Civilian Armory and Civilian Hospital (tech buildings) — building/mechanic
- **What:** Capturable neutral buildings. The armory promotes infantry and the hospital heals them, both with charges via `Ammo` [TCRF].
- **Assets:**
  - **Hospital:** `CAHOSP` rules (`Hospital=yes`, `Ammo=5`, `PipScale=Ammo`); art `CTHOSP.SHP` (temperate) and `CAHOSP.SHP` (snow), 192x168, 6 frames; `CAHOSP_A` anim.
  - **Armory:** `CAARMR` rules (`Armory=yes`, `Ammo=5`); art `CTARMR.SHP` (192x192, temperate only — **no snow image**); `CAARMR_A` anim.
  - Both are placed in stock maps: CAARMR in 7 multiplayer map placements, Hospital in 2 campaign maps.
  - EVA lines exist: `00-I068` "Unit armor upgraded", `00-I070` "Unit firepower upgraded", `00-I080` "Unit speed upgraded" [TCRF-S].
- **Engine:** Present. `builtype.cpp:1234-1236` makes them capturable when flagged. `building.cpp:552/644/695/5979/6019` and `infantry.cpp:2790/2809` handle entry, healing and promotion. The existing modernization audit already treats hospitals as capturable (`audit_campaign_mission_impact.md`).
- **Effort:** S. Verify and wire the EVA lines.
- **Tree impact:** None. Neutral map objects are not on any sidebar. This is a balance change only on maps that place them.
- **Recommendation:** HIGH, low risk. Snow maps would need a snow armory image, or keep the temperate one.

### A4. Cyborg berserk at half health — mechanic
- **What:** Damaged cyborgs go berserk [PPM-1].
- **Assets/rules:** `[CombatDamage] BerzerkAllowed=no`. The `Go Berzerk` trigger action and the team mission are used in campaign scripts.
- **Engine:** `infantry.cpp:511` sets `IsBerzerk` for `IsCyborg` units at RESULT_HALF when `Rule->IsBerzerkAllowed`. `techno.cpp:2016/2361` makes berserk units attack allies.
- **Effort:** S (one rules flag).
- **Tree impact:** No tree change, but it is a **balance** change for Nod cyborgs in all modes. Offer it as a game option.
- **Recommendation:** LOW–MEDIUM.

### A5. Chameleon Spy (Nod) — infantry
- **What:** An infiltrator unit, trainable in the RA-spy style [TCRF].
- **Assets:**
  - Rules `CHAMSPY` are complete: `Agent=yes`, `Infiltrate=yes`, `Cloakable=yes`, Pre=NAHAND,NATECH, Cost 700, TL-1.
  - Sprite `CHAMSPY.SHP` (61x61, 584 frames, E1Sequence).
  - Voices `21-I000…21-I022` are present.
  - EVA `00-I014` "Building infiltrated" is present but unused [TCRF-S].
  - **The cameo is `CHAMICON`, which is shared with the Mutant Hijacker.** TCRF notes that disguise shows building icons with the wrong palette.
  - It is used only in the hidden `TMCJ4F.INI` ("THETEAM" easter egg map).
- **Engine:** The `SpiedBy`/radar-spy path is present (`building.cpp:1378-1448`, `7431`).
- **Effort:** M. It needs its own cameo and a palette fix, and the infiltration effects should be defined and checked.
- **Tree impact:** **Yes** if made trainable at the Hand of Nod. Off-tree options are map- or crate-only placement, or an "extended tech" skirmish toggle.
- **Recommendation:** MEDIUM (optional).

### A6. Mammoth Tank `4TNK` (Tiberian Dawn style) — vehicle
- **Assets:**
  - Rules are complete (Name "Mammoth Tank", 120mmx plus MammothTusk, `CrateGoodie=yes`, TL-1, Owner GDI). It is listed in [VehicleTypes].
  - Art `[4TNK] Voxel=yes`. `4TNK.VXL/HVA`, `4TNKTUR.VXL` and `4TNKBARL.VXL` are in LOCAL.
  - **No cameo key or cameo file.**
  - It is used in 4 campaign maps (Forgotten) and can come from crates [CNCNZ-T][TCRF].
- **Engine:** Standard.
- **Effort:** S as a crate or map unit (as now). M if it gets a cameo.
- **Tree impact:** None as long as it stays crate- or map-only.
- **Recommendation:** Already effectively shipped. No action, unless a cameo is wanted for a skirmish "bonus units" option.

### A7. Missile Launcher `ICBM` → `GAICBM` (deployable GDI missile) — vehicle/building
- **Assets:**
  - Rules are complete (`DeploysInto=GAICBM`, `ICBMLauncher=yes`, TL-1, Pre=GAWEAP,GARADR, Cost 1400).
  - `ICBM.VXL/HVA` and `GTICBM.SHP`/`GAICBM.SHP` (96x120, 6 frames, both theaters).
  - **No cameo** (`ICBMICON` is absent).
  - It is used in a campaign map (16 references).
  - [PPM-1] says "tactical nukes on ICBM vehicles" were a cut idea.
- **Effort:** S as a map unit. M if it gets a cameo and is made buildable.
- **Tree impact:** **Yes** if buildable. Keep it map-only.
- **Recommendation:** LOW.

### A8. Flame Tank `FLMTNK` (FS, Tiberian Dawn voxel) — vehicle
- **Assets:** FS rules are complete (Owner Civilian, TL-1, `CrateGoodie=yes`, FireballLauncher, `Image=FTNK`). `FTNK.VXL/HVA` is present, with no turret file and no cameo. It is used in 5 FS maps.
- **Effort:** S. **Tree impact:** none if it stays crate- or map-only.
- **Recommendation:** none needed (it shipped in this role).

### A9. Unused EVA/CABAL speech and mission dialogue — audio
- **What:**
  - EVA taunts `00-I344…I376` (GDI) and CABAL taunts `01-I342…I378` (Nod).
  - Skirmish lines `00-I252` (player resigned), `00-I284` (you are victorious) and `00-I288` (you have resigned).
  - `00-I008`, `00-I106`, `00-I180`, the upgrade lines above, and `00-I014`.
  - Dozens of mission lines (`xx-Nyyy`) [TCRF-S].
- **Assets:** Every `NN-[I/N]NNN.AUD` file in SPEECH01/02 and E01VOX01/02 resolves by name. OpenTS source string tables reference 574 speech IDs, so the engine already knows them. The voices are present and complete. What is missing is the trigger or code that plays them.
- **Effort:** S per line: hook taunts into multiplayer chat or AI events, play resign and victory lines in skirmish, and use upgrade lines for the armory.
- **Tree impact:** none.
- **Recommendation:** HIGH, very low risk. The skirmish victory/resign lines and the armory upgrade lines are the best candidates.

### A10. Extra Tiberium types Cruentus and Aboreus — resource
- **Rules:** `[Tiberiums] 0=Riparius 1=Cruentus 2=Vinifera 3=Aboreus` is fully defined. Cruentus has Value 70 and the BIGBLUE crystal. Aboreus has Value 30 and uses a blue remap of TIB2/TIB3, so it is visually like Vinifera [TCRF].
- **Images:** `BIGBLUE.TEM/SNO` (12,888 bytes) is present, and FS adds `BIGBLUE3.TEM`.
- **Engine:** `cell.cpp:3807` has a `TIBERIUM_CRUENTUS` case.
- **Effort:** S–M. These are map-placed overlays. Needs a verification pass on growth, harvest value and minimap colour.
- **Tree impact:** none, but it changes the economy on maps that use them.
- **Recommendation:** LOW–MEDIUM. Offer them only on new or optional maps.

### A11. Spare cameos for cut superweapons and buildings — UI art (cameo only, no logic)
These were found by brute-force CRC, are present in CONQUER (64x48, 1 frame) and are referenced by no INI or code:
- `METRICON` — meteor-storm superweapon [PPM-1][PPM-3].
- `BATRICON` — Nod emergency power ("battery") boost [PPM-1][PPM-2].
- `MUTCICON` — mutant reinforcement or mutant commando superweapon [PPM-1].
- `GBAYICON` — Orca Dropship Bay (see B2).
- `SEEKICON` — the Hunter-Seeker *unit* cameo [TCRF].

Engine support for those superweapon types is **not present**: `Special_From_Name` only knows MultiMissile, EMPulse, Firestorm, IonCannon, HunterSeeker, ChemMissile and DropPod. They therefore belong in category B for logic. The cameos themselves are complete.

---

## 3. Category B: partially present

| # | Item (type) | What exists | What is missing | Engine support | Effort | Tree impact / off-tree route | Rec. |
|---|---|---|---|---|---|---|---|
| B1 | **Chem Spray Infantry `WEEDGUY`** (infantry; GDI vein-clearer idea [PPM-2][PPM-3]) | Rules are complete: Owner GDI, TL-1, Pre=BARRACKS, MultiCluster/DualRockets, `TiberiumProof`, voices `15-Ixxx`. Art `[WEEDGUY] Cameo=WEATICON Sequence=WeedSequence` | **`WEEDGUY.SHP` is absent** from 2.03 data. **`[WeedSequence]` is absent** from ART. The cameo `WEATICON` was reused for FS Elite Cadre (`ELCAD`) [TCRF] | Standard infantry | M–L (sprite plus sequence) | Yes if trainable. Use it map-only or as a crate unit | LOW |
| B2 | **Orca Dropship Bay** (building that pairs with A1) | `GTDROP.SHP` (192x144, 6 frames, TEMPERAT), `GTDROPMK.SHP` buildup (34 frames, ISOTEMP), cameo `GBAYICON` | No rules section, no ART section, **no snow image**. Its graphics were recycled for the Upgrade Center [TCRF] | None specific; it could act as a pre-mission dropship source | M | Yes if buildable. Use it as a campaign or decorative structure only | LOW |
| B3 | **Hunter-Seeker targeting and voxel** (mechanic) | `HuntSeekSpecial` works and picks targets at random. `PROBE.VXL` (4,906 bytes; HVA only 24 bytes, so not animated) is the probable voxel hunter-seeker [TCRF]. `SEEKICON` cameo exists | Target-type selection UI [WIKI][PPM-2]; a usable HVA | `fly.cpp`/`foot.cpp` hunter-seeker logic exists, with no targeting UI | M (targeting UI) | No tree change. It changes how the superweapon behaves, so make it an option | LOW–MEDIUM |
| B4 | **Tiberian Dawn/RA leftover voxels** (vehicles) | Present in LOCAL: `1TNK`, `2TNK`, `3TNK` (each with TUR and BARL; `3TNKBARL.HVA` missing), `M113` (+TUR), `MNLY`, `MRJ` (+TUR), `MLRS` (+TUR), `ARTY`, `HELI`, `HIND`, `TRAN`, `JEEP` (+TUR), `UTNK` (old Devil's Tongue), `PROBE` [CNCNZ-T][TCRF] | No rules (except a dangling `JEEP` entry in `[VehicleTypes]` with **no `[JEEP]` section**), no ART, no cameos, no voices. They were placeholder test voxels. The CNCNZ trivia also names Longbow and Chinook, but no files by those names were found | Standard | M each (rules, art, cameo) | Yes if buildable. Possible as crate goodies or map-only "Forgotten/civilian" units | LOW; drop the dangling `JEEP` list entry, or define it as civilian |
| B5 | **Light Tower / searchlight as a buildable** (building) | `GASPOT`: rules (HasSpotlight, Power -10, no Owner, TL-1), art in both theaters, `GASPOTMK` buildup, `GASPOT_A`, cameo `SPOTICON`. Used in campaign maps | Owner, TechLevel and Prerequisite, plus balance | `HasSpotlight` and spotlight motion `Rule->Spotlight*` are fully in the engine | S | **Yes** (new GDI/Nod building) [PPM-1]. Off-tree: allow it only in an "extended tech" skirmish option | LOW–MEDIUM |
| B6 | **Buildable light posts** (building) | `GALITE` (Owner=GDI,NOD, TL-1), cameo `LITEICON`, art in both theaters | TechLevel and Prerequisite | Map lighting is engine-side | S | Yes. Same off-tree route as B5. It matters only if lighting gets the cut gameplay role (C3). **Done 2026-11-20 (0.2.18), Definitive `rules.ini`:** `GALITE` TechLevel 1, Prerequisite POWER, Cost 100, Power 0, BaseNormal=no; GDI and Nod; structure tab, base support group; cameo `LITEICON`; the coloured lamp types stay map-only. In the GPU world view it goes dark while its house is short of power (`Lights_Dark`); the CPU cell light goes out only when the post is switched off or destroyed | LOW |
| B7 | **GAGREEN "Green Building"** (debug/landscaping) | Rules (`ToTile=Green01`, Cost 100, Pre=GAPILE, TL-1), art `Foundation=2x2` | `Image=null`, no cameo | `ToTile` path (same as `GAPAVE` pavement) | S | Yes. Likely a debug tool [TCRF] | NO |
| B8 | **Superweapons: Meteor Storm, Emergency Power, Mutant Reinforcement** | Cameos `METRICON`, `BATRICON`, `MUTCICON` (A11). Meteor anims and `IsMeteor` crater logic exist; mutant infantry types exist | SuperWeapon types and their logic (not in `Special_From_Name`) | New `SuperWeaponType` entries needed | M each | **Yes** (new sidebar powers). Off-tree: crate-only or mission scripted, or a skirmish "extra powers" option | LOW |
| B9 | **Ion Storm crate and Drop-Pod crate** (mechanic) | `[Powerups] IonStorm=0,<none>` and `Pod=0,<none>`, with weights set to 0. `cell.cpp:4091 CRATE_ION_STORM` is handled | Non-zero weights | Present | S | No tree change. Affects crate games only, so make it a crate option | LOW–MEDIUM |
| B10 | **Harpy / helicopter rotor rendering** (visual) | `AircraftClass::Draw_Rotors` (`aircraft.cpp:1035`). **The function is no longer under `#if 0` in this tree.** The modernization already renders a procedural single main rotor for the Harpy (`Is_Single_Main_Rotor_Type`, `Draw_Main_Rotor`). The classic path uses `RRotorData` (`RROTOR.SHP`) | **`RROTOR.SHP` and `LROTOR.SHP` are not in the 2.03 data.** There is no multi-rotor (tandem or twin) rig; only the single main rotor is handled. The TD `TRAN`/`HELI`/`HIND` voxels (B4) would need it | Partially done (single rotor) | M (generalise the rig to N rotors read from ART) | None | MEDIUM, and only if B4 helicopters are ever used |
| B11 | **Unused campaign dialogue and briefings** (audio/text) | AUD files present (A9). Unused FS map briefings are in `MISSION1.INI`; `tutorial.ini` line 368 differs [TCRF] | Triggers | Trigger system present | S per line | None | LOW (campaign polish) |
| B12 | **Disabled campaign trigger "Escape from CABAL"** (cyborg commando ambush) | Trigger present but disabled in the FS GDI map [TCRF] | Enable flag | Present | S | None. It changes mission difficulty | LOW, as an optional "restored scenes" pack |
| B13 | **Cyborg Reaper vs Orca Bomber cutscene** (FMV) | Not in the MIX files. Footage exists only on the First Decade bonus disc [TCRF][PPM-1] | Everything in-game | VQA player present | — | None | NO (licensing and assets) |
| B14 | **Mobile War Factory GDI model** | `MOBWARG` reuses `MWAR_NOD.VXL` | A GDI-specific voxel (`MWAR_GDI` is absent) | — | M (art) | None, as a cosmetic swap | LOW (visual polish) |

---

## 4. Category C: known only from betas, press or developers (no assets)

| Item | Source | Notes / engine status | Effort | Tree impact | Rec. |
|---|---|---|---|---|---|
| Lighting with gameplay effect: lit units are spotted at longer range, and darkness reduces sight and range; dusk-to-dawn cycle; vehicle headlights | [WIKI][PPM-1][PPM-3] | Static map lighting and light posts exist, and OpenTS has clustered dynamic lights. There is no gameplay coupling and no time-of-day cycle | L | Balance-wide. Use a game option | MEDIUM (fits the modern-graphics goal; the visual cycle can ship first with no gameplay effect) |
| Weather beyond ion storms: rain, snow, freezing rivers, wind reshaping terrain and Tiberium gas | [PPM-2][PPM-1] | OpenTS `ion.cpp` already renders rain and snow particles. Wind exists for particles (`WindDirection`). Frozen rivers would need terrain-type switching | L | None for visuals; balance if it affects passability | Visuals only |
| Forest fires spreading with wind | [WIKI][PPM-1] | Trees catch fire (`terrain.cpp:161` `Catch_Fire`), but there is no spread logic. `LeptonsPerFireIncrease` exists | M | None (map hazard) | LOW–MEDIUM as an option |
| Broader dynamic terrain alteration | [WIKI] says it was reduced because of pathfinding problems | Deform already works (section 1). Widening it reopens pathfinding issues | M–L | Balance | LOW |
| Ion storms that disable Nod tech and reveal cloaked units | [PPM-2] | Not implemented. Add a hook in `Ion_Storm_Begin` | S–M | Balance. Use an option | LOW |
| Meteors spawning veins and veinholes; faster vein growth without a veinhole | [PPM-1][PPM-2] | Meteors and veins both exist separately | M | None for trees | LOW |
| Hunter-Seeker pre-mission target selection | [WIKI][PPM-1] | See B3 | M | — | LOW |
| Customisable GDI drop pods | [WIKI] | Drop pod superweapon present; there is no customisation UI. It could reuse the A1 loadout UI | M | No new items | LOW–MEDIUM |
| Scavenger or salvage unit; GDI weed-clearer; anti-vein infantry; toxin soldiers | [PPM-1][PPM-2] | None. The weed-clearer is probably B1 | L | Yes | NO |
| Tick Tank with a cannon turret (early previews); Nod heavy tank and artillery placeholders | [PPM-1] | Shipped as TTNK and ART2. The early art is not present beyond the TD voxels (B4) | — | — | NO |
| Cloak Generator power drain slowing production; one-time Nod power crate | [PPM-2] | Not implemented. `BATRICON` exists | M | Balance | LOW |
| Volcanoes and lava | [PPM-1][PPM-2] (PC Gamer preview) | No tiles or assets | L | — | NO |
| Debris physics ("Marble Madness") | [PPM-1] | In the 2.03 data, `MarbleMadness`/`NonMarbleMadness` are **tile-set** keys (`isotype.cpp:973`) for the debug height view, not debris physics. TS shipped voxel debris (`MaxDebris`) | — | — | NO (already covered) |
| CABAL as a third playable side; GDI/Nod sub-factions | [PPM-1][PPM-2][PPM-3] | Only campaign-side CABAL structures exist (`CORE`, `CROB`, `AAOB`, `DDEFD`, `DEFENDER`, `JFISH`) | L | **Faction change**, which is explicitly out of scope for now | NO (defer) |
| Firestorm track "Initiate" | [PPM-1] | Not in SCORES.MIX. All 32 THEME/THEME01 entries are present and declared | — | — | NO |
| Stockholm mission, other cut missions | [PPM-1] | Nothing in the MAPS archives | — | — | NO |
| Unidentified SHPs | This audit | Six unresolved files in CONQUER: 34x34 80f, 48x48 16f, 26x23 20f, 27x16 32f, 40x39 1f, 14x14 20f. One unresolved 61x61 584-frame **infantry-sequence** SHP in ECACHE01 (FS), possibly an unused FS infantry. CRC IDs: `66CDABC2`, `686584AC`, `EFF4910C`, `55CF6286`, `5E6EFE0E`, `9178E381`, `F4F38B70` | Investigate by rendering them | — | — | Investigate |

---

## 5. Prioritised shortlist: complete in shipped data, low risk

| Prio | Item | Category | Effort | Alters stock build trees? |
|---|---|---|---|---|
| 1 | A9 Unused EVA lines: skirmish victory/resign, armory upgrade lines, "building infiltrated", taunts (as an option) | A | S | **No** |
| 2 | A3 Civilian Armory and Hospital as working capturable tech buildings (verify, add EVA hooks) | A | S | **No** (neutral map objects) |
| 3 | A1 Dropship Loadout screen (opt-in per mission or campaign option; fix the renderer palette path) | A | S–M | **No** |
| 4 | B9 Ion-storm crate (non-zero weight) in crate games | A/B | S | **No** |
| 5 | A10 Cruentus and Aboreus Tiberium on optional or new maps only | A | S–M | **No** (economy on those maps only) |
| 6 | A4 Cyborg berserk (`BerzerkAllowed`) as a game option | A | S | **No** (balance option) |
| 7 | A2 Threat Rating Node: restored 2026-11-16 as a once-per-match GDI threat sensor plug, Definitive rules only (see A2) | A | S | Yes: a fourth GDI Upgrade Center plug |
| 8 | A5 Chameleon Spy as a map or crate unit (needs its own cameo first) | A (cameo shared) | M | **Only if** made trainable |
| — | B5/B6 Light Tower and Light Post as buildables; B8 cut superweapons; B4 TD voxels | B | S–M | **Yes**, so they should sit behind an "extended tech" skirmish toggle or a separate tech level, which stays off by default until the user lifts the stock-tree freeze |

**Ways to add content without touching stock trees:**

1. Crate goodies (`CrateGoodie=yes`) and `[Powerups]` weights.
2. Map- or mission-only placement (TL-1 plus map `[Units]`/`[Structures]`).
3. Neutral capturable tech buildings.
4. AI-only house effects.
5. A separate rules overlay, e.g. a `RULESX.INI` loaded after FIRESTRM.INI only when a skirmish option is on. Vinifera has re-enabled the dev rule-file selector [VINI], and that selector is a ready pattern for this.

The user's stored preference is that new features should be on by default. That conflicts with the "stock trees for now" constraint for items 7–8 and the B items, so those should be the only ones behind a toggle.
