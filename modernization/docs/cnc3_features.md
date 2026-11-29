# C&C3: Tiberium Wars / Kane's Wrath features worth borrowing for the TS modernization

Status: research only. No game data, engine source, build or git state was touched; this is the only file written. Prepared 2026-11-11.

## 0. Method, sources, confidence

**Project side.** I read `ROADMAP.md`, `cut_features.md`, `YRPARITY.INI`, parts of `audit_gui_hud_ux.md` and `determinism_netcode_save_audit.md`, `rules.ini` (sections for mutants, civilian buildings, `[Powerups]`, `[Tiberiums]`, `[General]`) and `art.ini` (civilian foundations), and searched `OpenTS-src\code` (`builtype.h/.cpp`, `building.cpp`, `house.cpp`, `event.h`, `event.cpp`, `infantry.cpp`). Line numbers are from this tree today; recheck them before editing.

**C&C3 side.** Facts come from web pages fetched this session. A fact is tagged `[v]` when a fetched page states it, `[v?]` when two sources disagree, and `[u]` when it is from memory and I could not confirm it. Do not build on `[u]` items without a second check.

Sources used:
- cncnz tech buildings: https://cncnz.com/games/tiberium-wars/tech-buildings/
- StrategyWiki neutral buildings: https://strategywiki.org/wiki/Command_%26_Conquer_3:_Tiberium_Wars/Neutral_buildings
- ModDB "Tech Buildings": https://www.moddb.com/features/tech-buildings
- cncnz GDI structures / Nod structures / GDI units / neutral units: https://cncnz.com/games/tiberium-wars/gdi-structures/ , .../nod-structures/ , .../gdi-units/ , .../neutral-units/
- C&C wiki, Mutant marauders: https://cnc.fandom.com/wiki/Mutant_marauders_(Tiberium_Wars)
- cncnz patch history v1.01-1.09: https://cncnz.com/features/technical-support-help-guides/command-conquer-3-tiberium-wars-v101-v109-patch-history/
- Kane's Wrath manual (hotkeys): https://manualmachine.com/electronicarts/kaneswrath/7073164-user-manual
- Community keybind tips: https://gameplay.tips/guides/command-conquer-3-tiberium-wars-beginners-tips-with-keybinds-customization-advice.html
- TrueAchievements KW tips (veterancy): https://www.trueachievements.com/game/Command-Conquer-3-Kanes-Wrath/walkthrough/2
- GameSpot designer diary #3 (interface): https://www.gamespot.com/articles/command-and-conquer-3-tiberium-wars-designer-diary-3-introducing-the-new-interface/1100-6159834/
- Wikipedia, C&C3 gameplay: https://en.wikipedia.org/wiki/Command_&_Conquer_3

**Project constraints that shape every recommendation**
1. `YRPARITY.INI` header (2026-11-08): the overlay is "MECHANICS ONLY"; no new factions, no new unit/building/superweapon types, no `Owner=`/`Prerequisite=`/`TechLevel=` overrides on stock GDI/Nod objects. Stock build trees stand. Neutral tech structures are not on any sidebar tree, so I treat them as allowed, but they are new building types, so you should confirm (the Hovel needs one new neutral building type and makes three existing neutral mutants buildable).
2. You want new features on by default, not behind toggles (stored preference). I therefore list a "toggle" only where `cut_features.md` or lockstep safety forces one.
3. Lockstep rules from `determinism_netcode_save_audit.md`: events 0-35 frozen, new events appended from 36, `sizeof(EventClass)==46`, saves version-gated, new sim state folded into `Compute_Game_CRC()`, sim randomness only via `Random_Pick`/`Percent_Chance`, UI-only state never in the sim.
4. The game is render-bound (19-21 FPS at 4K, `ROADMAP.md`); sim-side features are cheap, per-frame render features are not.

**Legend.** Effort S = INI/data or a few lines; M = contained engine change plus tests; L = new subsystem. Lockstep risk: None (data/UI only), Low (deterministic sim change, existing events), Med (new sim state or new event + save bump), High (new object model / pathing / selection).

---

## 1. What this project already has (so it is not re-proposed)

| Area | State | Evidence |
|---|---|---|
| Veterancy with RA2 numbers | Done (data) | `YRPARITY.INI [General]`: `VeteranRatio=3.0`, `VeteranCap=2`, multiplicative combat. C&C3 also uses 3x cost for the first rank `[v]` (TrueAchievements), so the ratio already matches. |
| 30-unit queue | Done | `MaximumQueuedObjects=30` |
| 4-tab sidebar (Q/W/E/R) | Done as UI; defense queue tab is pending | `audit_gui_hud_ux.md` s1; `ROADMAP.md` Phase 4 lists "defense queue tab" as a large item needing events 36+ |
| Beacons | Done, UI-only | `[Sidebar] BeaconsEnabled=yes` |
| Garrisonable civilian buildings, occupant fire, evacuate on red | Done (data + code) | `CanBeOccupied`/`MaxNumberOccupants` in `builtype.h:717`; `Evacuate_Garrison` at `building.cpp:~2427`; ~60 buildings in `YRPARITY.INI` |
| Garrison clearing units | Done (data) | `Assaulter=yes` on E2 and Ghost; `SubjectToTrenches=no` on FlameSeeker, ChemStream, SonicWave (`YRPARITY.INI`); engine at `building.cpp:601`, `unit.cpp:7744`, `techtype.cpp:598` |
| Open-topped APC | Done (data) | `[APC] OpenTopped=yes` |
| Neutral tech: Hospital, Armory | Done | `builtype.cpp:1234-1236`; `Capturable` defaults true for them; `[CAHOSP]`, `[CAARMR]` in `rules.ini`; the Definitive Armory grants veterancy to new units instead (s2.0a) |
| Neutral tech: Oil Derrick, Machine Shop | Code scaffolding only, no data | `Tech_Name_Flags` (`builtype.cpp:218`) hard-codes the names `CAOIILD`, `CAHOSP`, `HOSP`, `CAMACH`; neither `CAOIILD` nor `CAMACH` is in `[BuildingTypes]` (checked). The Machine Shop role itself works in the Definitive rules as the Tech Mech Bay (`ABAN16` snow, `CITY19` temperate; `Tech_Structure_Heal_AI`) |
| Generic capture-income / lab / cloning / grinder keys | Parsed, behaviour partly unverified | `ProduceCashStartup/Amount/Delay`, `SecretLab`, `Cloning`, `Grinding` at `builtype.cpp:1250-1255`; capture bonus paid at `building.cpp:5115`; periodic income at `building.cpp:2441` |
| Engineer capture at any health | Done | `ROADMAP.md` Phase 4 |
| Waypoint queue, formation field in MEGAMISSION_F, SCATTER event, ARCHIVE event | Present in engine | `event.h` enum; `foot.h` Waypoint; `event.cpp:923-1001` (Formation), `event.cpp:740,1037-1057` (ArchiveTarget) |
| Unit exit to `ArchiveTarget` (the TS rally mechanism) | Present for AI; human-side rally UI is a roadmap item | `building.cpp:3888-3914`; `ROADMAP.md` lists rally points first among engine work |
| Superweapon types | MultiMissile, EMPulse, Firestorm, IonCannon, HunterSeeker, ChemMissile, DropPod | `cut_features.md` s2 A11 (`Special_From_Name`) |
| Tiberium: four types, growth, spread, blossom trees, veinholes, meteorites | Done (stock TS) | `[Tiberiums]` 0-3; `cell.cpp:54,72,4394-4432`; `terrain.cpp:645`; `[Powerups] Tiberium=35` crate |
| Dropship loadout, Threat Rating Node, cut EVA lines | Dormant but present | `cut_features.md` A1, A2, A9 |

**Conflicts with the RA2-style direction (flagged per feature below).** Squads, per-unit stances as a UI layer, multiple parallel structure queues per player, and reverse-move all work against the one-unit-one-object model that RA2 and TS share. Sub-factions and Global Conquest (Kane's Wrath) conflict with the stock-faction freeze.

---

## 2. Neutral capturable tech structures

C&C3 baseline `[v]`: tech buildings belong to no faction, cannot be built, and must be captured by an Engineer (ModDB); some give a build radius once captured (ModDB, and the cncnz "Expansion Point" entry). Patch 1.05 changed which structures grant ground control and made radius vanish instantly on destruction `[v]` (cncnz patch history).

### 2.0 Tech structures cannot be sold (implemented)

A BuildingType with `TechBuilding=yes` (code default `no`) is a tech structure: its owner can repair it, but nothing sells it, so it leaves the game only by being destroyed.

- `BuildingClass::Sell_Back` refuses to start a sale of such a type. Every sale passes through it: the player's `SELL` event when it executes on each machine (a forged or stale event does nothing), the computer's repair-or-sell choice (`Repair_AI`), the emergency sell-off (`AI_Raise_Money`, which also skips the type so it does not count a refund it never gets), the "sell everything and hunt" fire sale (`Fire_Sale`), the computer's sale of a building it has just captured (`Sell_All_Upgrades`, which now does nothing for the type), and the trigger action Sell Attached.
- `BuildingClass::Can_Demolish` returns false, so the sell cursor shows "cannot sell" over it and the HUD Sell command (button and hotkey) skips it.
- Repair is untouched.
- Flagged: `ABAN16` and `CITY19` (Tech Mech Bays), `CA0008` (Mutant Hovel), `CAHOSP` (Civilian Hospital), `CAARMR` (Civilian Armory) and `CAARAY` (Civilian Array) in the Definitive `rules.ini`; `TSPIKE` (Tiberium Spike) in `TSPIKE.INI`, the overlay Megawealth and Orbital Drop share, which applies over every ruleset. The Classic and CnCNet rulesets do not set the key, so the Civilian Hospital and Civilian Armory, which an engineer can capture there too (`Hospital=yes` and `Armory=yes` default to `Capturable=yes`), can still be sold once captured. The random map generator's other names (`CAOIILD`, `CAMACH`, `CAAIRP`) have no rules entry, so it places none of them. `YRPARITY.INI` `[CAARMR]` also sets `TechBuilding=yes`, so the Definitive Armory stays unsellable even if the loose `rules.ini` changes.
- `Unsellable=` keeps its stock meaning (the sell cursor only). The Dropship Bay (`GADROP`) is not a tech structure and is not flagged.
- Saves: building types carry the flag from save format `0x000213`; an older save reads it from the rules and mode overlay it was played on.

### 2.0a The Civilian Armory grants veterancy (implemented)

User decision: "Purpose of the Armory structure is now to grant one level of veterancy to new units. If two armories are captured, they provide two level. Goes up to 3." Revised by the user: "Armoury: Yeah let's cap at two then." The campaign also gets the Definitive Armory; the user accepted that.

- **Keys.** BuildingType `GrantsVeterancy=<n>` (code default `0`): levels each copy gives its owner. `[General] GrantedVeterancyCap=<n>` (code default `2`): most levels a house can hold. The Definitive `YRPARITY.INI` sets `[CAARMR] GrantsVeterancy=1` and `GrantedVeterancyCap=2`. Classic and CnCNet set neither, so nothing changes there.
- **Count.** `HouseClass::Granted_Veterancy` adds `GrantsVeterancy` over the house's own buildings that are on the map, alive, and not being built or sold. Low power does not matter unless the type is `Powered=yes`, in which case it must be powered on (`Is_Powered_On`). Allies get nothing from it. It is computed from synced state in `Buildings` order, so every peer gets the same answer.
- **Rank.** The engine has two ranks above rookie: veteran (experience 1) and elite (experience 2 and up), with veteran and elite ability lists and one fixed set of bonuses. One level makes new units veteran, two make them elite. The cap is 2, so a third Armory adds nothing. The rank also stops at `VeteranCap` (2 in the Definitive rules), so a granted rank is never above what kills could earn and a kill never lowers it.
- **Who gets it.** A trainable (`Trainable=yes`) infantry, vehicle or aircraft gets the rank when its factory finishes it (`FactoryClass::AI`), for the human and the computer alike. Orbital Drop dropship cargo gets it as the wave is loaded (`Launch_Dropship`). Scripted reinforcements, crate units, survivors and the starting army do not. A unit already at or above the rank keeps its own. Losing an Armory affects only units finished after the loss.
- **Old function.** The Definitive overlay sets `[CAARMR] Armory=no`, `Capturable=yes` and `PipScale=none`: infantry no longer enter it to be promoted, and it shows no charges. Classic and CnCNet keep the original enter-to-promote Armory.
- **Shown to the player.** Nothing on the battlefield: the hover label is the building's name alone (hover labels are short identifiers; the explanation is in `changes_from_opents.md`). The HUD has no house-wide bonus panel, so there is no other display, and the veterancy a new unit receives is visible on the unit itself.
- **AI.** A captured Armory works for the computer the same way, and the AI opportunity scan (`aiopportunity.cpp` `Is_Tech`) now counts `GrantsVeterancy` types as tech worth capturing.
- **Sale and maps.** The Armory is a tech structure (`TechBuilding=yes`, s2.0): it can be repaired but not sold. The random map generator places it as its own role, standing alone (no civilian building within 6 cells; see the manual's map generation page). The game has Armory art for the temperate theater only, so snow maps get none.
- **Saves.** Building types carry `GrantsVeterancy` and the rules carry `GrantedVeterancyCap` from save format `0x000214`. An older save keeps the Armory it was played with: nothing grants veterancy.

### 2.1 Mutant Hovel (the one you asked for)

- **C&C3.** Neutral hovel; once captured you can hire Mutant Marauders and "Mutants can only be produced from this building" `[v]` (ModDB). Marauders: $600 per squad of 6, prerequisite Mutant Hovel, chain guns good against infantry and aircraft, heal while standing in Tiberium, immune to Tiberium radiation `[v]` (cncnz neutral units, C&C wiki). They also become stealthed in Tiberium and, in Kane's Wrath, can veteran up `[v]` (C&C wiki). The Hovel acts as a "deal point with the Forgotten" `[v]` (ModDB).
- **TS mapping.** TS already ships the mutants: `MUTANT` (Mutant), `MWMN` (Mutant Soldier), `MUTANT3` (Mutant Sergeant), all `Owner=GDI,Nod`, `TechLevel=-1`, `Cost=100`, `Strength=50`, `Speed=4`, `Primary=Vulcan`, `TiberiumProof=yes`, `TiberiumHeal=yes` (`rules.ini` lines 3477-3560). `MHIJACK` (Mutant Hijacker, a Nod-tree unit: TL10, `Prerequisite=NAHAND,NATMPL`) is a Nod tree unit and must stay out of the Hovel. Named mutant heroes (`UMAGON` Umagon, `GHOST`, `TRATOS`, `OXANNA`, `SLAV`, `DOGGIE`, `CYC2` etc.) are campaign characters; keep them out.
- **Engine work.** Mostly data: a new `[CAMHOV]` building with `Factory=InfantryType`, `Capturable=yes` (`builtype.cpp:1215,1236`), `IsBase=no` (a forward-base role belongs to the separate Expansion Point, 2.6), and the three mutants given `TechLevel>=1`, `Prerequisite=CAMHOV` and a side list that includes whoever may capture it. Code to verify (this is the real risk): `HouseClass::Can_Build` (`house.cpp:862-1060`) has a comment "Captured factories build what the original owner of them could build". If the Hovel's original owner is the neutral house, `Owner=GDI,Nod` on the mutants may not match; fix by giving the Hovel and the mutants a shared owner mask or by changing the Hovel's original owner semantics (see the s10.7 test plan). Also verify that the sidebar shows the infantry tab entry while only a captured Hovel is present (the `ABQuantity` prerequisite test at `house.cpp:~1020` counts buildings the house owns, so it should).
- **Data vs code.** Data-only if the owner check passes; S code if not.
- **Lockstep.** None to Low: capture and production already run through existing events (`MEGAMISSION` enter, `PRODUCE`, `PLACE` not needed for infantry).
- **Effort.** S (data) to M (owner check fix).
- **Recommendation.** DO IT, first. Full design in s10.

### 2.2 Tiberium Spike

- **C&C3.** Capture gives an instant $750 and then income while held `[v]` (cncnz). Income is $25 per second per cncnz and StrategyWiki; the patch notes say "25 credits per unit of time" `[v?]` (the unit of time is unclear). Patch 1.05 raised it by 66% (so launch value about 15) `[v]`. Capture needs an Engineer ($500) `[v]` (StrategyWiki). Destroying it leaves a patch of green Tiberium `[v]` (StrategyWiki). Spikes keep paying after being damaged then repaired `[v]` (patch 1.05).
- **TS mapping.** A neutral "Tiberium Siphon" or "Tiberium Sampler" structure. Use the existing `ProduceCashStartup`/`ProduceCashAmount`/`ProduceCashDelay` keys (`builtype.cpp:1250`). Cash code already runs for any non-neutral owner at `building.cpp:2441`: `Frame % delay == 0` then `Refund_Money`. Art: reuse an existing civilian structure that is not in play yet, for example `CA0007` Field Generator (1x2) or `CA0017` Energy Transformer (`rules.ini` 6316, 6456; unconfirmed visually). Destruction leaving a Tiberium patch can reuse the meteor-impact path (`IsMeteor` anim, `anim.cpp:779`, plus `[Powerups] Tiberium=35` logic in `cell.cpp`) as a death `Explosion=` anim.
- **Gotcha.** `ProduceCashStartup` pays on every capture (`building.cpp:5115`), including a recapture; C&C3's silo pays only the first capturer `[v]` (StrategyWiki on silo). An ownership-history flag (saved bool on the building) is a small code change (S).
- **Data vs code.** Data plus small code for first-capture-only and destroyed-leaves-patch.
- **Lockstep.** Low: money events are in-sim and identical on all peers. Saved bool needs a version gate.
- **Effort.** S.
- **Recommendation.** DO IT (cheap economy objective for skirmish maps). It slots with the Hovel in one "neutral objective pack".

### 2.3 EMP Control Center

- **C&C3.** Capture unlocks a free EMP Strike support power, 3:00 cooldown, disabling ground vehicles in the target area `[v]` (cncnz). StrategyWiki adds structures and says it is the only EMP that hits aircraft (they crash) `[v?]` (the two pages disagree on scope).
- **TS mapping.** TS has the EM pulse mechanic (`NAPULS`, `IsEMPulseCannon`, `EMPulse` superweapon type, `ion.cpp`-style power-down locomotor handling) and `MOBILEMP`. A neutral building with `SuperWeapon=EMPulse` (key at `builtype.cpp`; `SuperWeapon` field at `builtype.h:~570`) would grant it on capture if the grant code runs on ownership change. I did not verify that path (`building.cpp:3887/3970` call the threat-node activation on capture; superweapon grant is likely similar but unread).
- **Data vs code.** Data if the grant-on-capture path exists; M if the super must be granted/revoked on capture and loss.
- **Lockstep.** Low (superweapon firing already uses SPECIAL_PLACE).
- **Effort.** S-M.
- **Recommendation.** DO IT as second-tier (high drama, low cost). Make the EMP radius smaller than the Nod cannon's and restrict to ground vehicles to avoid the aircraft-crash and structure-disable edge cases.

### 2.4 Reinforcement Bay

- **C&C3.** Capture provides additional units; campaign-heavy, rare in multiplayer `[v]` (StrategyWiki).
- **TS mapping.** The dormant Orca Dropship Bay art (`GTDROP.SHP`, cameo `GBAYICON`, `cut_features.md` B2) and `DSHP` dropship with `IsDropship=yes`. TS triggers already have "reinforcements" actions (`TACTION` set); a captured bay maps to a trigger fire.
- **Engine work.** Data plus a small rules entry; a multiplayer version would need a "deliver N units on capture" action in code.
- **Lockstep.** Low if delivered by the existing reinforcement path.
- **Effort.** M (needs a rules section, a snow image does not exist).
- **Recommendation.** LATER, campaign mission polish only.

### 2.5 Defensive Tower

- **C&C3.** Capturable turret; long range, minimum range blind spot, "effective against light and medium armored vehicles" `[v]` (cncnz); StrategyWiki says anti-infantry and anti-vehicle `[v?]`. A single Engineer usually cannot capture it; Call for Transport can drop an Engineer inside its minimum range `[v]`. Patch 1.05 raised its attack 60% `[v]`.
- **TS mapping.** Place existing defenses (`GACTWR`, `NALASR`) with `Capturable=true` on the neutral house. Data only.
- **Open question.** I did not check how a neutral-house turret behaves in OpenTS (whether it fires at anyone). The campaign uses "Special"/"Neutral" houses, so there is precedent, but test it.
- **Lockstep.** None.
- **Effort.** S (map data).
- **Recommendation.** LATER (needs map placement, not engine work).

### 2.6 Expansion Point

- **C&C3.** Capture gives ground control so you can build there; often near Tiberium fields `[v]` (cncnz, StrategyWiki).
- **TS mapping.** TS building placement is gated by `Adjacent=` (e.g. `GAWEAP Adjacent=2`) against owned base buildings with `IsBase` (default true; neutral buildings set `IsBase=no`). A captured neutral building with `IsBase=yes` and a small `Adjacent` makes it work with no code. Caveat: I did not locate the placement-proximity routine in `display.cpp/map.cpp` by name; verify that it honours buildings captured from a neutral owner.
- **Lockstep.** None.
- **Effort.** S (data), M if proximity code needs a tweak.
- **Recommendation.** DO IT, folded into the Hovel (the Hovel becomes a small expansion point) and as its own "Forward Relay" structure on large maps.

### 2.7 Other C&C3 neutrals worth a line

| Structure | C&C3 | TS mapping | Rec |
|---|---|---|---|
| Hospital / Armoury | Hospital heals infantry that enter, Armoury promotes to elite `[v]` (ModDB) | Already done (`CAHOSP`, `CAARMR`) | Done |
| Tiberium Silo (neutral) | +$500 to first capturer `[v]` | Same `ProduceCashStartup` + first-capture flag | Folds into 2.2 |
| Subway Hub / Entrances | Capturing the hub gives all entrances, instant infantry transit `[v]` | TS has tunnels/tubes (`tunnel.cpp`, `tube.cpp`) but not a capturable network | NO (L, pathing risk) |
| Bridge Gatehouse | Engineer repairs the bridge `[v]` | `CABHUT` exists (`BridgeRepairHut=yes`) | Done |
| Oil Derrick / Machine Shop (TS) | n/a | Scaffolding exists in code; data missing | Give them data (S) |

---

## 3. Combat, units and powers

### 3.1 Garrison clearing units
- **C&C3.** Grenadier Squad ($800, 4 members) clears garrisoned structures; "grenades (GDI), flamethrowers (Nod), or Buzzers (Scrin) clear them instantly"; garrisoned infantry leave when the building is significantly damaged `[v]` (cncnz GDI units, tech buildings).
- **TS mapping / status.** Already done at data level: `Assaulter=yes` (E2 Disc Thrower, Ghost Stalker), projectiles with `SubjectToTrenches=no` (FlameSeeker, ChemStream, SonicWave), evacuation at `ConditionRed` (`YRPARITY.INI`; `building.cpp:2427`).
- **Remaining gap.** A Nod answer: the Flame Tank and Chem Warrior-style weapons already bypass; a Nod infantry clearer would be new content, not engine work.
- **Rec.** Done. Re-test only.

### 3.2 Squads (multi-man infantry) - CONFLICTS with the RA2 model
- **C&C3.** Infantry are bought as squads (Rifleman 6, Grenadier 4, Missile 2, Sniper 2, Engineer 1) sharing one selection and health bar; the Armoury heals and replaces lost squad members `[v]` (cncnz).
- **Engine work.** New composite object type, selection, health pool, formation, pathing, targeting, serialization. High risk for lockstep and saves; contradicts the one-unit-one-object contract that `Foot/Infantry` code assumes.
- **Rec.** NO. The nearest cheap equivalent is the existing "Squad" crate (`[Powerups] Squad=45`) and the 30-unit batch queue.

### 3.3 Veterancy and a Heroic rank
- **C&C3.** Three ranks (Veteran, Elite, Heroic). Reported bonuses: +10% health and damage, +25%, then +50% health/damage plus +50% ROF and speed; rank at 3x and 9x unit cost destroyed `[v]` (TrueAchievements; treat the percentages as `[v?]`, they are one site's numbers). Veterancy crates exist. Mutant Marauders gained veterancy only in Kane's Wrath `[v]`.
- **TS mapping.** Rank 1-2 is done (RA2 numbers). A Heroic rank means `VeteranCap=3`, a third bonus set, a third chevron/pip, and a save change if the level is stored in a 2-bit field (not checked).
- **Lockstep.** Med (new persistent per-object state values, save bump, CRC).
- **Effort.** M. **Rec.** LATER. The cheap, safe part is the 3x ratio (done) and showing the rank chevron on the health bar (s5).

### 3.4 Unit upgrades bought at tech buildings
- **C&C3.** Global upgrades bought at structures: Composite Armour ($2000, Armoury), Advanced Turbines, Railguns/Mortars (Tech Center), EMP Coils/Dozer Blades/Laser Capacitors (Tech Lab), Confessor and Tiberium Infusion (Secret Shrine) `[v]` (cncnz).
- **TS mapping.** TS already has plug-ins (`IsPlug`, `PowersUpBuilding`, `PowersUpToLevel`, `builtype.h`) and house-wide multipliers from crates: `[Powerups] Armor=...,2.0`, `Firepower=...,2.0`, `Speed=...,1.7` operate on "nearby objects", and cut EVA lines "Unit armor/firepower/speed upgraded" exist (`00-I068/I070/I080`, `cut_features.md` A3).
- **Engine work.** A plug-in flag that applies a permanent house multiplier (armor, firepower, speed) when completed, saved in `HouseClass` and in the CRC, plus sidebar presentation. Recommended starter: one "Composite Armour"-style upgrade on the existing Upgrade Center plug slots, using the unused EVA lines.
- **Lockstep.** Med (new house state, save bump). **Effort.** M. **Rec.** LATER (good value, but it changes build-tree feel; it fits the freeze only as a neutral-building purchase, for example at the captured Armory).

### 3.5 Support powers
- **C&C3.** Powers are bought per use with a cooldown: Radar Scan $300 / 2:00, Orca Strike $500, Bloodhounds $3000, Zone Trooper Drop Pods $4500, Shockwave Artillery $2000; Nod: Decoy Army $500, Radar Jamming Missile $750, Cloaking Field $3000, Shadow Strike Team $1600, Mine Drop $1500, Seed Tiberium $500, Catalyst Missile $2000, Tiberium Vapour Bomb $3500; Ion Cannon and Nuclear Missile 7:00 cooldown `[v]` (cncnz GDI/Nod structures). Use hotkeys Ctrl+F1-F8 `[v]` (manual).
- **TS mapping.** Superweapon types are an enum plus `Special_From_Name` (seven today). Targeted powers already travel on `SPECIAL_PLACE`, so new powers need no new event; they need new `SuperWeaponType` entries, rules sections, a cameo and an effect. Cheapest candidates:
  1. **Radar Scan** (reveal a circle of shroud for N seconds): shroud writes must go through the same path as trigger "reveal" actions; `CellClass::ShadowFrame`/`FogFrame` are saved (ROADMAP: "Must keep").
  2. **Seed Tiberium** (grow Tiberium at the target): reuses `Grow_Tiberium`/`Spread_Tiberium` (`cell.cpp:4394-4432`), the same call that the `[Powerups] Tiberium` crate uses.
  3. **Decoy Army / Mine Drop**: spawn existing units/limpet-style mines; M.
- **Conflict.** Paid per-use powers differ from RA2's free recharging superweapons; keep them free + cooldown to stay in the RA2 style, and gate by a tech building as C&C3 does.
- **Lockstep.** Med (new super types, save, CRC). **Effort.** M each. **Rec.** Radar Scan and Seed Tiberium: LATER (first in line after the top-10).

### 3.6 Stances
- **C&C3.** Aggressive (Alt+A), Guard (Alt+S), Hold Ground (Alt+D), Hold Fire (Alt+F) `[v]` (manual); community page lists different keys (Guard F, Aggressive Shift+F, Hold C, Hold Fire Shift+C) `[v?]`.
- **TS mapping.** TS missions include `MISSION_GUARD`, `MISSION_GUARD_AREA`, `MISSION_HUNT`, `MISSION_STOP` (`mission.h:101`), plus a `Fear` and scatter model. I found no player-selectable stance UI or per-object stance field. Hold Fire and Hold Ground are the useful two.
- **Engine work.** A saved per-object stance byte, `Target_Something_Nearby`/retaliation checks, a new stance event or reuse of `MEGAMISSION` mission codes, a UI row of four buttons.
- **Lockstep.** Med (new saved state, CRC). **Effort.** M-L. **Rec.** LATER; do "Hold Fire" first (also useful for stealth ambushes by Mutants, Stealth Tanks).

### 3.7 Attack-move, assault-move, reverse-move, formation move
- **C&C3.** Attack move (A + right click, targets units only), Assault move (F + right click, units and structures), Reverse move (D), Force move (G), Formation move (hold both buttons and drag), Planning mode Ctrl+Z, Scatter Ctrl+X `[v]` (manual); the community page lists a different mapping `[v?]`.
- **TS mapping.**
  - Attack-move: there is a `Queue_Navigation_List` on `FootClass` and `MISSION_GUARD_AREA`/`MISSION_HUNT`; an attack-move can be a move command that sets the group to a "hunt along the way" mission. Sent via existing `MEGAMISSION`. M, Low risk.
  - Formation move: `MEGAMISSION_F` already carries formation overrides (`event.cpp:923-1001`); a UI drag gesture could fill them. M, Low risk.
  - Scatter: `SCATTER` event already exists.
  - Waypoint/planning mode: waypoint queue exists in `foot.h`; the UI is bound to a key (`audit_gui_hud_ux.md` moved Waypoint Mode to Z).
  - Reverse move: I found no reverse locomotion for vehicles; this needs a Drive locomotor change (facing stays, path walks backward) and A* cost changes. L, High risk for determinism. NO for now.
- **Rec.** Attack-move: DO IT (shortlist). Formation drag: LATER. Reverse: NO.

### 3.8 Call for Transport
- **C&C3.** $200, 2:00 cooldown, needs an Airfield; a V-35 Ox carries one unit anywhere `[v]` (cncnz GDI units).
- **TS mapping.** TS has `ORCATRAN`/`TRNSPORT` air transports and a Hover/Tunnel network. A support power that spawns a transport, loads a selected unit and drops it needs a new mission script.
- **Lockstep.** Med. **Effort.** L. **Rec.** NO for now.

### 3.9 Garrison-style fortification: Foxhole
- **C&C3.** $100 ability: a Rifleman squad builds a foxhole holding one squad `[v]`.
- **TS mapping.** TS infantry already take cover in trenches (`SubjectToTrenches`). A "dig in" deploy action is new.
- **Rec.** NO.

---

## 4. Economy: Tiberium fields, harvesters, power

### 4.1 Tiberium fields, blue fields, spikes, regrowth
- **C&C3.** Harvesters collect crystals; the Tiberium Chemical Plant's "Seed Tiberium" ($500) creates new Tiberium `[v]`; Tiberium Spike destroyed leaves green Tiberium `[v]`. I could not fetch C&C3 specifics for crystal regrowth rates or the blue-vs-green harvest value (the Tiberium wiki page only describes lore: Vinifera is the later blue form, volatile and slower spreading `[v]`), so I make no claim about C&C3 numbers.
- **TS mapping.** Already richer than C&C3 in structure: `Riparius`, `Cruentus` (BIGBLUE crystals, value 70), `Vinifera`, `Aboreus` (`rules.ini [Tiberiums]`), `TiberiumGrows`/`TiberiumSpreads=yes`, blossom trees (`TIBTRE01-03`), veinholes. Cruentus and Aboreus are map-only (`cut_features.md` A10).
- **Gap.** "Blue field" gameplay contrast (valuable but explosive or slower) is a tuning matter on existing types: set `Value`/`Growth`/`Spread`/`Power` in `[Tiberiums]` (data) and place Cruentus on skirmish maps (map edit).
- **Rec.** Data tuning (S) plus map content; Seed Tiberium as a power (3.5).

### 4.2 Harvester behaviours
- **C&C3.** Harvester auto-collects, "Return to Refinery" instant command, mounted machine gun to deter thieves `[v]` (cncnz GDI units).
- **TS mapping.** Auto-harvest is stock; "Return to Refinery" corresponds to clicking the refinery (and Deploy on a harvester in RA2). An armed harvester is a one-line data change (add a `Primary=` weapon to `[HARV]`, `rules.ini` ~2250) but I did not read that section and it is a balance change.
- **Lockstep.** None. **Effort.** S. **Rec.** LOW. Skip unless thieves/harassment are a design pain.

### 4.3 Power and low power
- **C&C3.** Defensive turrets and the Disruption Tower deactivate on low power; patch 1.05 made build times follow power-state changes `[v]` (cncnz).
- **TS mapping.** TS has `DamageDelay` ("trivial structure damage when low on power", `rules.ini [General]`) and powered flags on defenses. Whether a stock TS turret goes offline in low power in this build was not verified.
- **Rec.** LOW; confirm existing behaviour and surface it in the UI (flashing power bar, EVA low-power line; I did not verify which of these TS already does).

### 4.4 Crane / parallel build queues - partly CONFLICTS
- **C&C3.** Crane ($1500, -10 power) adds one extra structure production queue; since 1.07 it cannot build defenses or superweapons `[v]` (cncnz patch history); extra Barracks/Factories likewise add queues `[v]` (Wikipedia).
- **TS/RA2 model.** Production in TS is per house per RTTI type (`audit` notes `QUEUE_CONTROL` and `PLACE_TAB` events needed even for a defense tab). RA2's answer to the same need is a structures tab plus a defenses tab, which the roadmap already schedules.
- **Rec.** NO for a Crane. Finish the roadmap's defense queue tab (already planned) and note `AllowParallelAIQueues=no` is a deliberate AI fix.

### 4.5 Repair drones around War Factory / Airfield
- **C&C3.** War Factories have automated repair drones fixing nearby friendly vehicles; the Rig's Battle Base has them too `[v]` (cncnz).
- **TS mapping.** TS has the Service Depot (`GADEPT`, `UnitRepair`) and RA2-style repair. The code already has a passive repair pattern for the hard-coded Machine Shop (`building.cpp:~2465`, "map-wide ground vehicle self-repair"). Generalize it to data keys: `PassiveRepairRadius`, `PassiveRepairAmount`, `PassiveRepairFrames`. Iterating `Units` in index order is deterministic.
- **Lockstep.** Low. **Effort.** S-M (plus a drone animation for polish). **Rec.** MEDIUM; a very cheap QoL feature, but it dents the value of the Service Depot, so it belongs to a balance decision.

### 4.6 Build radius, Surveyors and Outposts
- **C&C3.** Structures extend a "ground control" radius from the Construction Yard/Crane; a Surveyor ($1500) unpacks irreversibly into an Outpost that lets you build far from base `[v]` (cncnz). In 1.05 power plants, silos, barracks and Hands stopped granting ground control `[v]`.
- **TS mapping.** Placement uses `Adjacent=` and `IsBase`. Data-only version: neutral Expansion Points (2.6). Outpost: a vehicle that `DeploysInto` a small `IsBase=yes` building (much like the MCV). Placement code for adjacency was not located by name; verify first.
- **Lockstep.** None-Low (`PLACE` event). **Effort.** S (Expansion Point) / M (Outpost vehicle). **Rec.** Expansion Point: DO IT. Outpost vehicle: LATER (changes Tiberium economy pacing).

### 4.7 Walls and turret hubs
- **C&C3.** Nod Turret Hub manages three connected turrets that auto-replace when destroyed `[v]` (cncnz).
- **TS mapping.** TS has laser fence posts (`IsLaserFencePost`) and firestorm walls but no build-slot parent/child structure.
- **Rec.** NO (L; new parent-child structure model).

---

## 5. UI and controls

| Feature | C&C3 | TS state | Work | Lockstep | Effort | Rec |
|---|---|---|---|---|---|---|
| Rally points | Ctrl+R sets a rally point; default rally shown during placement (patch 1.05); marker no longer reveals shrouded structures (1.09) `[v]` | Mechanism exists (`ArchiveTarget`, `ARCHIVE` event). Human UI not built; `ROADMAP.md` lists it first | UI mode + marker; a click sends `ARCHIVE`; add draw of the line | None-Low (event exists) | M | DO IT (top-3) |
| Waypoints / planning mode | Left Alt waypoint mode; Ctrl+Z planning `[v]` | Waypoint queue exists; key already remapped to Z | Draw route lines; patrol mode is new | Low | S-M | LATER |
| Production anywhere on the map | Queues managed from the sidebar anywhere `[v]` (GameSpot) | Done with tabs | None | None | - | Done |
| Context tab / selection list | Contextual tab lists selected units, add/remove | Not present | UI | None | M | LATER |
| Health bars | Bar per unit or squad; veteran chevron next to it `[v]` (TrueAchievements) | TS pips exist; infantry pips on tactical HUD (`audit_gui_hud_ux.md`) | Add rank icon beside bar | None | S | DO IT (cheap) |
| Context cursors | Not described in the fetched pages `[u]` | TS has mode cursors | - | None | S | skip |
| Hotkeys | Groups Ctrl+0-9, double-click selects type on screen, support powers Ctrl+F1-F8 `[v]` | Standard TS group keys; support-power hotkeys absent | Key map additions | None | S | MEDIUM |
| Tooltips on power meter | Hover shows numbers `[v]` | Absent | UI | None | S | LOW |

## 6. Visual effects
I did not retrieve any fetched page that describes C&C3 visual effects in detail, so everything below is `[u]` (from memory of the game) and should be checked against footage before work starts.
- **Ion Cannon sequence `[u]`.** Long-delay beam from orbit with a warning cue and a large shockwave. TS already has the Ion Cannon with an `IonWH Deform=10%` crater (`cut_features.md` s1) and ion lightning/storm particles (`ion.cpp`). Gap is a longer charge, shockwave ring and screen shake: render-only, cheap on the GPU path but each added full-screen effect hurts at 19-21 FPS today. Lockstep None. Effort M. Rec LATER, after Phase 1-3 render work.
- **Tiberium look `[u]`.** Glowing emissive crystals. Fits the planned deferred lighting (`ROADMAP.md` Phase 3, "clustered lighting"); needs art or a palette-based glow. Effort M-L. Rec LATER.
- **Scorch marks and debris `[u]`.** TS already has smudges `BURN01-13`, craters `CR1-6`, voxel debris (`MaxDebris`) and `smartdeform.cpp`. A longer-lived burn decal is data (`SmudgeTypes`) plus draw budget. Effort S. Rec LOW.
- **Constraint.** Anything per-frame competes with the 86% tactical-render budget; do these after the Phase 1-3 render work.

## 7. Audio and EVA
- **C&C3.** EVA announces captured structures, low power, and unit-ready states `[u]` (not confirmed on a fetched page).
- **TS mapping.** `VOX_BUILDING_CAPTURED` is already spoken on capture (`building.cpp:5101`). The shipped but unused EVA/CABAL lines are the cheapest audio win: skirmish victory/resign (`00-I252/I284/I288`), armory upgrade lines (`00-I068/I070/I080`), "Building infiltrated" (`00-I014`), taunts (`00-I344..I376`) (`cut_features.md` A9). A new Hovel could use `00-I068`-style "Unit upgraded" or the building-captured line for the first mutant: EVA text lines for new buildings need new string table entries (no voice recorded), so reuse "Building captured".
- **Lockstep.** None. **Effort.** S. **Rec.** DO IT where the line already exists.

## 8. Kane's Wrath extras - mostly NO
- Global Conquest, sub-factions (Black Hand, Steel Talons, ZOCOM, etc.), epic units: I fetched no usable page for these (Wikipedia's page omitted them), so treat everything beyond "they exist" as `[u]`. They conflict with the stock-faction freeze and the RA2 direction. NO.

---

## 9. Top-10 shortlist, ordered by value / effort

| # | Feature | Effort | Lockstep risk | Why now | Section |
|---|---|---|---|---|---|
| 1 | **Mutant Hovel** (captured neutral that trains Mutant, Mutant Soldier, Mutant Sergeant) | S (M if the owner check needs a fix) | None-Low | Your request; all three units, their voices and art already exist; production uses stock events | 2.1, 10 |
| 2 | **Data-driven neutral tech keys** (replace the hard-coded `CAOIILD`/`CAHOSP`/`CAMACH` name checks in `Tech_Name_Flags`; give Oil Derrick and Machine Shop real data) | S | Low | Enabler for 1, 3, 4, 8, 10; already on the roadmap as "data-driven tech buildings" | 1, 2.7 |
| 3 | **Tiberium Spike** (capture: one-time bonus, then trickle income; destroyed: leaves a Tiberium patch; first capturer only) | S | Low | Cheap skirmish objective, all income code exists | 2.2 |
| 4 | **Expansion Point** (capturable neutral with `IsBase=yes`) | S (M if the proximity code needs a tweak) | None-Low | Makes forward bases on big maps without a new vehicle | 2.6 |
| 5 | **Rally points UI** (Ctrl+R-style mode; send the existing `ARCHIVE` event; draw the marker line) | M | None-Low | Roadmap's top engine item; C&C3 patch notes show the marker needs care not to reveal shroud | 5 |
| 6 | **Unused EVA / skirmish lines** (victory, resign, building infiltrated, upgrade lines) | S | None | Audio already shipped in the MIXes | 7 |
| 7 | **Veteran rank chevron beside the health bar** | S | None | Veterancy is invisible today; UI-only | 5 |
| 8 | **EMP Control Center** (neutral building granting `EMPulse` with a small radius) | S-M | Low | Dramatic map objective, reuses an existing superweapon | 2.3 |
| 9 | **Attack-move** (move command that hunts along the path, via `MEGAMISSION`) | M | Low | Biggest control gain among C&C3 commands; no new event | 3.7 |
| 10 | **Passive repair drones** (generalize the Machine Shop code to data keys; apply to War Factory/Airfield) | S-M | Low | Quality of life; needs a balance decision | 4.5 |

Next in line (not shortlisted): Radar Scan and Seed Tiberium powers (3.5, M each), Hold Fire stance (3.6, M), house-wide unit upgrades via plug-ins (3.4, M), Heroic rank (3.3, M), formation-drag move (3.7), Outpost vehicle (4.6), campaign Reinforcement Bay (2.4), map-placed Defensive Towers (2.5).

Do not do: squads (3.2), Crane parallel queues (4.4), reverse-move (3.7), Call for Transport (3.8), turret hubs (4.7), Subway network (2.7), Kane's Wrath factions and Global Conquest (8).

Dependencies: 2 before 3/4/8; 1 can ship alone. 5 and 9 are independent UI/command work and can proceed in parallel.

---

## 10. Mutant Hovel design (draft; for comparison with the parallel implementation)

### 10.1 Concept
A neutral Forgotten dwelling. Any Engineer (GDI or Nod) can capture it. The owner then trains Forgotten mutants from the Infantry tab while the Hovel stands. It does not unlock anything else and does not enter either stock build tree. In C&C3 terms: capture it to "hire" Marauders; here, cheap single mutants instead of 6-man squads.

### 10.2 Building
| Field | Proposal | Basis |
|---|---|---|
| ID / name | `CAMHOV`, "Mutant Hovel" | new neutral type, appended to `[BuildingTypes]` (next free index after 250; check) |
| Art | Reuse `CA0008` "Subterranean Dwelling" (foundation 2x3, Height 1; `art.ini` 1572; `CA0009` is its twin at 1580) via `Image=CA0008`. Alternates: `ABAN05` Hunting Lodge (3x2), `CA0015` Port-A-Shack (1x1) | Both `CA0008/9` are `TechLevel=-1`, `Insignificant`, `IsBase=no`, 400 Strength today and are already marked garrisonable in `YRPARITY.INI`, so a separate type keeps the garrisonable copies unchanged on existing maps. The dwelling fits the Forgotten theme (subterranean living). Not verified visually. |
| Factory | `Factory=InfantryType` | key at `builtype.cpp:1215`; same pattern as `GAWEAP Factory=UnitType` |
| Capture | `Capturable=yes`; Engineer entry (engineers capture at any health, already done) | `builtype.cpp:1236` |
| Strength / armor | `Strength=600`, `Armor=concrete` | similar to `ABAN01`; beefier than a plain dwelling so it survives a fight; owner decision |
| Power | `Power=0` | neutral objective, not a base building |
| Base | `IsBase=no` | avoids a free forward base (use Expansion Point for that, 2.6) |
| Sell | Not sellable if the key exists (not verified), else `Cost=1` | stops capture-and-sell cash farming (sell refunds 50%, `RefundPercent`) |
| Rubble | `LeaveRubble=yes` (key already used in `YRPARITY.INI`) | destroyed = gone |
| Targeting | Do not copy `LegalTarget=no` from `CAHOSP`; that flag likely makes an owned Hovel immune | verify the flag's meaning in `builtype.cpp` |
| Garrison | Not garrisonable (as with other tech structures in `YRPARITY.INI`) | consistency |

### 10.3 Units
| Unit | Name | Existing values | Hovel use |
|---|---|---|---|
| `MUTANT` | Mutant | Cost 100, Strength 50, Speed 4, Sight 4, `Vulcan`, `TiberiumProof`, `TiberiumHeal`, `ImmuneToVeins` (`rules.ini` 3477) | Standard |
| `MWMN` | Mutant Soldier | same stats (3506) | Standard (female voice set, `DEDGIRL`) |
| `MUTANT3` | Mutant Sergeant | same base stats (3533) | Optional upgrade: Cost 150, Strength 80 as the elite option |
| `MHIJACK` | Mutant Hijacker | Nod tree, Pre `NAHAND,NATMPL`, TL10 | NOT included |

Changes per unit: `TechLevel=1`, `Prerequisite=CAMHOV`, keep `Owner=GDI,Nod`. Cameos: `MUTMICON.SHP`, `MWMNICON.SHP`, `GMUTICON.SHP` are sitting loose in `C:\Westwood\SUN`; I did not confirm which unit each belongs to, and the visible `art.ini` lines for `[MUTANT]`, `[MWMN]`, `[MUTANT3]` carry no `Cameo=` key, so set them explicitly.

C&C3 parity: $600 per squad of 6 equals $100 each (`[v]` cncnz), which matches the existing `Cost=100`. Build time at the stock `BuildSpeed=.8` (minutes per 1000 credits) is about 5 seconds game time per $100 mutant (arithmetic from the rules value, not measured).

Optional C&C3 flavour (later, code): mutants stealthed while standing in Tiberium `[v]` (C&C wiki). Needs a Tiberium-cell cloak check in the sim (Low-Med risk). `TiberiumHeal` already covers the heal-in-Tiberium part.

### 10.4 Capture rules
1. Starts owned by the Neutral house on the map (map `[Structures]` entry with the neutral house name). Neutral units and AI ignore it (same as other tech structures).
2. Any Engineer of any player may enter and capture. First capture gives the building and its prerequisite status. No cash bonus (optional: `ProduceCashStartup` is available, but a bonus invites capture-trade abuse).
3. Capture speed equals other tech structures; no special rule.
4. AI: `AIBuildThis=no`. Check `Can_Build` (`house.cpp:~890`): "The computer can always build everything" returns 1 before the prerequisite loop, so once the mutants have `TechLevel>=1` the AI could produce them without a Hovel if its build list reaches them. Verify, and gate it if so.
5. Multiplayer: the YR-parity session CRC covers rules files per `determinism_netcode_save_audit.md`, so every peer gets the same Hovel data.

### 10.5 What happens when it is lost
- **Captured by an enemy Engineer.** Ownership flips (existing path, `building.cpp:~5080-5130`). The old owner immediately fails the `Prerequisite=CAMHOV` test: mutant cameos disappear or gray out, in-progress mutant production stops (confirm refund behaviour). Mutants already trained stay with the old owner. The new owner can train mutants at once (the prerequisite check counts buildings the house owns, `ABQuantity` in `Can_Build`).
- **Destroyed.** Becomes rubble (`LeaveRubble`). Nobody can use it again. Mutants already trained remain.
- **Sold.** Not allowed (see 10.2).
- **Low power.** Unaffected (`Power=0`).
- **Recapture loop.** There is no "first capturer only" logic here; the building simply flips back and forth. That is intended.

### 10.6 Draft rules (untested, unverified keys marked)
```
[BuildingTypes]
251=CAMHOV                  ; append; confirm 251 is free

[CAMHOV]
Name=Mutant Hovel
Image=CA0008                ; art/foundation reuse, confirm art.ini lookup by Image
Factory=InfantryType
Capturable=yes
TechLevel=-1                ; not buildable; neutral only
Strength=600
Armor=concrete
Sight=3
Power=0
Cost=1                      ; sell refund guard; use an Unsellable key if one exists
IsBase=no
Insignificant=yes
Nominal=yes
RadarInvisible=yes
Points=5
LeaveRubble=yes             ; key used by YRPARITY.INI; confirm the loader accepts it on a new type
Explosion=TWLT070,S_BANG48,S_BRNL58,S_CLSN58,S_TUMU60
MaxDebris=3
DamageParticleSystems=SmallGreySSys,BigGreySmokeSys
ThreatPosed=0

[MUTANT]
TechLevel=1
Prerequisite=CAMHOV

[MWMN]
TechLevel=1
Prerequisite=CAMHOV

[MUTANT3]
TechLevel=1
Prerequisite=CAMHOV
Cost=150                    ; optional
Strength=80                 ; optional
```
These edits belong in `rules.ini`/`YRPARITY.INI` per your layering (the YR overlay header says "no Owner=/Prerequisite=/TechLevel= overrides on stock GDI/Nod objects"; the mutants are neutral-pool units, not stock tree units, but this is a deliberate exception you should confirm).

### 10.7 Test plan (for whoever implements)
1. Place the Hovel on a test map; confirm an Engineer captures it and `Captured()` runs.
2. Check the Infantry tab shows exactly three mutants after capture and none before.
3. Check the infantry exit cell: barracks use `IsGDIBarracks`/`IsNODBarracks` exit offsets; a generic factory may need `ExitCoordinate`.
4. Check the `Owner=GDI,Nod` match when the factory's original owner is neutral (the `Can_Build` comment about captured factories).
5. Capture, queue 5 mutants, recapture: confirm no crash and sane refund.
6. Two-player LAN run with both rules files: confirm no desync (compare CRC logs).
7. Save and load with a captured Hovel and mutants in production.

---

## 11. Uncertainties and things I did not verify

- Whether a neutral-owned factory with `Owner=` lists works in `Can_Build`/`Who_Can_Build_Me` (only the comment at `house.cpp:~880` was read).
- Whether a captured neutral building grants a `SuperWeapon=` (EMP Control Center) and whether `IsBase` anchors placement for neutral-captured buildings: I did not locate the placement-proximity routine by name.
- Whether the engine accepts a new building type past index 250, and whether `Image=` reuse needs its own `art.ini` section.
- Which loose cameo SHP belongs to which mutant.
- Artwork choices were made from `rules.ini`/`art.ini` names and foundations, not from looking at the sprites.
- C&C3 details I could not fetch: crystal regrowth/blue-vs-green values, visual effects (all of s6 is `[u]`), Kane's Wrath features, the Disruption/Stealth interplay, and exact hotkeys (the Kane's Wrath manual and a community guide disagree; I cite both).
- Sources disagree on: Tiberium Spike income units (per second vs "per unit of time"); EMP Control Center scope (vehicles only vs structures and aircraft); Defensive Tower role (anti-vehicle vs both).
- Veterancy percentages for C&C3 come from one tips page.
- `HARV` was not read, so the "armed harvester" idea is untested against current data.
- AI behaviour toward neutral structures and mutants was not examined.
