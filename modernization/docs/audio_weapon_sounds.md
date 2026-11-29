# Weapon sound swaps

World weapon sounds are replaced with Renegade samples in the `[WorldSwap]` section of `SPATIAL.INI`. The section is generated from `WORLD_SWAP` in `modernization/tools/audio/gen_spatial_ini.py`; edit the table there and re-run the script. `rules.ini` is not touched, so weapon CRCs and multiplayer sync are unchanged.

`SOUND@WEAPON` keys swap a shared sound for one weapon only (`SpatialAudio::Play_World` matches the weapon name passed by `TechnoClass::Fire_At`).

## Nod attack buggy

`[RaiderCannon]` and `[EliteRaiderCannon]` use `Report=CHAINGN1`, which the vulcan towers and mutant weapons also use (`minigun_fire`). Two entries now give the buggy its own sound:

- `CHAINGN1@RaiderCannon=0.54,humveegun1`
- `CHAINGN1@EliteRaiderCannon=0.54,humveegun1`

Renegade has no buggy-specific fire sound; its buggy uses the vehicle M60 family. `humveegun1.wav` (already in `Ambient/`) is that gun. `humveefire1` is the alternate. The level comes from the sample's measured loudness (-9.6 dB) against `WORLD_DB` (-15 dB). Vulcan towers, `[Vulcan]` and the mutant weapons keep `minigun_fire`.

## Vulcan tower: sustained fire loop

The Definitive rules fire `[VulcanTower]` every 7-9 game frames from two barrels (`audit_gameplay_balance.md` 4.6), which as separate `minigun_fire` reports would be a machine-gun of one-shots. `[WorldLoop]` in `SPATIAL.INI` (generated from `WORLD_LOOP` in `gen_spatial_ini.py`) plays a loop instead:

- `CHAINGN1@VulcanTower=0.46,minigun_loop,10` (`NAME=Level,loop sample,Frames`; `SOUND@WEAPON` narrows it to one weapon, a bare `SOUND` applies to every weapon with that report).
- `SpatialAudio::Play_World` hands a matching shot to `Impl::Play_Sustained`. A shot with no earlier shot from the same gun (within 256 leptons) in the last 10 game frames plays the ordinary `[WorldSwap]` report and is remembered. The next shot within 10 frames starts one looped emitter at the gun; later shots only refresh it. Both barrels of one volley land on the same frame and do not count as a second shot.
- The loop fades out (160 ms) once 10 game frames pass with no shot, or after 1.5 s of real time with no shot (the game is paused). Gaps are counted in game frames, so the result is the same at every game speed.
- The Classic and CnCNet Vulcan (ROF 26, 27-29 frames) never has two shots within 10 frames and keeps its per-shot `minigun_fire`.
- `minigun_loop` is Renegade's minigun loop (0.49 s, mono 22 kHz, mean -11.4 dB, already in `Ambient/`). Its level is the loudness match against `WORLD_DB` (0.66) times 0.7, because a loop never pauses between shots. The loop starts at a random point and has 3% pitch jitter. At most `SameSound` (6) Vulcan loops are heard at once; a tower past that is silent while it keeps firing, and gets its loop when a heard one stops. Loops out of earshot do not count toward the cap.
- If the spatial audio is off (`Divert=no`) or the loop sample is missing, every shot plays its report the old way.
- The loop alone is the barrel spin. The entry now names a shot sample as well: `CHAINGN1@VulcanTower=0.46,minigun_loop,10,minigun_fire,0.28` (fields 4 and 5, optional: shot sample, its level). `Impl::Play_Sustained_Shot` plays `minigun_fire` (Renegade's chaingun fire, 0.50 s, mean -5.9 dB) once at the gun on each volley that starts or refreshes the loop; both barrels of one volley land on one game frame and play it once (`Emitter::ShotFrame`). Level: the loudness match (0.35) times 0.8. The shot uses a profile `S_<entry>` built on first use (effects bus, world range, 4% pitch jitter, at most `SameSound` at once). The buggy entry has no shot sample: its loop already holds the rounds.
- Tiberium Wars was compared and not used: `GDI_WatchTower_GunFire_v2` (`NUVenom_gunFire5b-f`), `NOD_Venom_GunFire_v6`, `GDI_Battery_GunFire_v5` (`GBBatte_gunFire5a-e`, 1.0-1.6 s) and `GDI_GuardianAPC_MachineGunFire` (`GUGuard_gun8Fire*`, 1.0-1.4 s) are all 1 to 1.6 s bursts with several rounds each, so none is a single volley over the loop; `minigun_fire` is the same Renegade gun as `minigun_loop`. Chosen by name, length and envelope, not by listening.

## Nod attack buggy: sustained fire loop

The Definitive buggy fires every 3-5 game frames (`audit_gameplay_balance.md` 4.7), the cadence of its own `CHAINGN1.AUD`: 4 rounds about 67 ms apart, which is 4 frames at 60 frames a second. `[WorldLoop]` holds `CHAINGN1@RaiderCannon=0.25,buggygun_loop,8`, so its first shot after a pause plays the `humveegun1` report from `[WorldSwap]` and the next shot within 8 frames starts the loop at the buggy. Classic and CnCNet buggies (55-57 frames) keep a report per shot; `EliteRaiderCannon` has no loop entry.

- `buggygun_loop.wav` (333 ms, mono 22 kHz) is made by `modernization/tools/audio/make_buggy_loop.py` from `humveegun1`, so it is the same gun as the opening report. `humveegun1` holds 5 rounds about 52.5 ms apart (onsets near 23, 79, 125, 169 and 234 ms; the burst ends at 285 ms). The script stretches that body to 5 x 66.7 ms without changing pitch (ffmpeg `atempo` 0.787), applies the 80 Hz high-pass and 6.5 kHz low-pass of the treated reports, and crossfades 12 ms of its tail into its head. The library copy is `audio_library/renegade/derived/buggygun_loop.wav`, and `trims.tsv` has its row (mean -6.1 dB). The level is the loudness match against `WORLD_DB` (0.36) times the 0.7 loop scale.
- A refreshed loop now moves to the latest shot (`Impl::Play_Sustained`), so a buggy firing on the move keeps one loop instead of starting a new one every cell. A Vulcan tower's two barrels sit within a few leptons of each other, so its loop does not visibly move.
- Two buggies within 256 leptons share one loop. At most `SameSound` (6) buggy loops play at once.
- A weapon whose `ROF` is above its entry's frames never starts a loop (`SpatialAudio::Play_World` looks the weapon up by the name the shot carries). Without that, two Classic or CnCNet buggies in adjacent cells, or two Classic Vulcan towers side by side, counted each other's shots as one gun firing fast and played a short loop in place of the second report.
- The rounds in the loop and the shots in the game agree only at 60 frames a second. At slower game speeds the shots, flashes and tracers come less often while the loop keeps its rate.

## RPG tower

`[RPGTower]` (the Component Tower RPG upgrade) uses `Report=GLNCH4`, and no other weapon does, so the plain key is swapped: `GLNCH4=0.76,stationary_rocket_turret_fire`. It was `grenade_launcher_fire`, the handheld pop. The new sample is Renegade's stationary rocket turret fire (2.24 s, mean -12.6 dB). It was copied from `Reference/Voices/Renegade/sfx/weapons/` into `audio_library/renegade/world/weapons/`, then `pull_ambient.py` deployed it to `Ambient/` and added its `trims.tsv` row. Alternates: `comrockt`, `rocket_launcher_altfire`.

## Gun groups using old sounds

`[Minigun]` (Light Infantry) has `Report=INFGUN3,GOSTGUN1,SLVKGUN1`, and each unit keeps one of the three for its lifetime. Only `INFGUN3` was swapped, so two thirds of a squad played the original `.AUD` files. All three now map to `comfire2`. The other unswapped gun reports are mapped as well:

- `TSGUN4` (Wolverine, drop pod) -> `ceiling_turret_fire`
- `CYGUN1` (Harpy, `[HarpyClaw]`) -> `tailgun_fire`; `CYGUN1@Vulcan3` (Cyborg, Elite Cadre) -> `gdi_apc_fire`
- `JUMPJET1` (jump jet infantry) -> `comfire`
- `SILENCER` (sniper) -> `pistol_fire_silenced`
- `GUN18` (pistol) -> `wpistfire`

The five WAVs were copied from `Reference/Voices/Renegade/sfx/weapons/` into `audio_library/renegade/world/weapons/` and deployed to `Ambient/` by `pull_ambient.py`.

### One shot, one report (2026-11-19)

The Light Infantry fires one shot per `ROF` (21) with one report (`TechnoClass::Fire_At` plays one `Report` entry per shot), but `rifle_fire` is an automatic burst: its 10 ms envelope stays within 6 dB of its peak for about 400 ms, heard as three or more rounds. It was replaced by `comfire2` (Renegade, 0.95 s, mean -12.2 dB): one loud 60 ms report then a decaying ring. `[M1Carbine]` (the elite weapon) shares `INFGUN3` and changes with it. Other single-report candidates looked at: `rifle_fire_guard` (two hits 30 ms apart), `humveefire1` (two hits), `comfire` (in use for the jump jet).

`CYGUN1` played `tibautorifle_fire` (Renegade's Tiberium auto rifle, a 1.27 s sustained burst) for both users. The Cyborg's `[Vulcan3]` fires `Burst=3`, so it stacked three of them; it now plays `gdi_apc_fire` (Renegade's APC machine gun, a short burst of about 110 ms then a 1 s decay, mean -14.0 dB) per report, through `CYGUN1@Vulcan3`. The Harpy's `[HarpyClaw]` (one report per 36 frames) plays `tailgun_fire` (Renegade's aircraft tail gun, 1.6 s, mean -10.3 dB). Not used: `tibflechette_fire` (the Renegade flechette gun itself), `laserchaingun_fire`, `voltauto_fire` (energy weapons). The three samples went through `pull_ambient.py` (`FAMILIES` and `DRY_WEAPONS`, so their `Ambient/` copies have the outdoor tail). Chosen by name, length and envelope, not by listening; to swap one, change its line in `WORLD_SWAP` and run `gen_spatial_ini.py`.

The `SameSound` voice cap in `SpatialAudio::Play_World` now counts voices of any profile with the same swapped sample list, so `INFGUN3`, `GOSTGUN1` and `SLVKGUN1` share one cap instead of each having their own.

### Massed small arms: voices, variation and group level (r22)

A squad of Light Infantry firing together sounded like one man. `[Minigun]` fires every 21 frames (0.35 s at 60 frames a second) and its three reports all play `comfire2`, whose `Ambient/` copy runs 1.69 s with the padded tail. One rifleman therefore kept about 4.8 copies alive, and the shared cap of 6 copies of any age refused every later shot: in a ten-second run of ten staggered riflemen 13% of shots were heard. The Cyborg (`[Vulcan3]`, 3 reports per 30 frames, `gdi_apc_fire` 1.89 s), jump jet infantry (`JUMPJET1`, 2 per 40 frames, `comfire` 2.68 s), the Technician's pistol (`GUN18`, every 20 frames, `wpistfire` 1.39 s) and the mutants' `[Vulcan]` (`CHAINGN1`, every 60 frames, `minigun_fire` 1.24 s) had the same fault. Three more things made a group thinner: the effects bus budget summed levels in amplitude, so above it N copies were heard at `Budget / sqrt(N)` and a bigger group got quieter; it counted each copy at its starting level for its whole 1.7 s; and copies queued between two updates (25 ms or more) all started on the same output sample, nearly the same pitch, so they combed.

The cure is in `SpatialAudio::Impl::Make_Room`, `Vary_Report` and `Update`, with the arithmetic in `code/worldshots.h` (contract test `tests/worldshots`):

- `SameSound` (and a `[WorldSounds]` limit) caps the copies of one sound still in their first 200 ms. All copies of it, tail included, are capped at three times that. At either cap the copy with the least age-weighted level (`level / (1 + (age / 200 ms)^2)`) is faded out over the profile's 60 ms `FadeOut` for the new one; a fresh copy is never taken for a tail. Only when every candidate is under 40 ms old is the new shot dropped. Ten staggered riflemen are now heard shot for shot; ten firing on one frame are heard as six.
- Each report gets ±1.5 dB of level and a start delay of 0 to 12 ms (`ma_sound_set_start_time_in_milliseconds`), on top of the existing ±2.5% pitch. The random numbers come from `spatialaudio.cpp`'s own generator, never the simulation's.
- The effects bus is held to a loudness ceiling measured as a power sum, `sqrt(sum (level * age weight)^2)`, of `sqrt(Budget * 0.5)` (1.22 for `Budget=3.0`, the old knee for a 0.5 report). Below it a group grows 3 dB per doubling; above it the group is held level, never turned down. The bus scale goes down at half the gap per update and back up at a tenth, so it does not pump between shots.
- The voice ranking weighs a report's tail by the same age weight, so old tails are the first to go when the 48 real voices run short. In the ranking and the loudness sum the 200 ms window grows to an eighth of the sample's length for a long one-shot (an explosion of 4.3 s gets 540 ms), so a long sound is judged by how far through itself it is and a second-old explosion is not cut for a gun's tail.
- The `[WorldLoop]` shot sample (`S_` profile) uses the same room-making and variation.

The 8 ms lead-in of 0.2.25 is on the DirectSound path only; world effects play here and do not get it. Ambient beds (bus 0) keep the linear budget.

The garrisoned-building fallback in `BuildingClass::Fire_At` now passes `WORLD_WEAPON` and the weapon name, so it gets the Weapons volume trim and `SOUND@WEAPON` narrowing.

## Distance and outdoor treatment

The listener is the centre of the game window (a little below it, above the ground). Level, tone and pan of every effect already followed its distance from there; weapon shots still sounded close because on-screen effects kept a 12 kHz low-pass, were placed as points, and had no tail.

Engine (`spatialaudio.cpp`, `[World]` in SPATIAL.INI, all with code defaults):

- `NearCut=7000`: low-pass of an effect at the middle of the view, closing toward `[Listener] FarCut` with distance. Ambient beds still use `[Listener] NearCut`.
- `Spread=0.2`: effects are spread a little over both ears instead of panning as a point.
- `Reverb=0.2`: the effects bus is split; half goes through a 180 Hz high-pass, a 41 ms delay (feedback 0.35) feeding a 97 ms delay (feedback 0.3, which also passes the 41 ms echoes through), and a 3.2 kHz low-pass, and returns at this level. `0` removes the tail. The tail is shared, so it is a constant fraction of each effect, not a function of distance.
- `Level` lowered from 1.3 to 1.15 so the added tail does not make fights louder.

Offline: `pull_ambient.py` runs the dry close-miked reports (minigun, rifle, grenade launcher, rocket launcher, chem weapon, silenced pistol, wpistfire, ceiling turret, tib auto rifle, comfire, humveegun1) through a 80 Hz high-pass, 6.5 kHz low-pass and a short slap-back, with 0.6 s of padding, into the copies in `Ambient/` only. The library originals are untouched and still set the trims. The treated copies peak 2 to 4 dB lower than the originals.

## Cyborg ambient sounds

The ambient layer (an experimental option, off by default) now gives the Cyborg a hydraulic character. All clips are copies in `Ambient/`; the Renegade library files are untouched, and tone is set by profile keys in `SPATIAL.INI` (also generated by `gen_spatial_ini.py`).

- `Step_Cyborg` plays `stpmthw1..5` (Renegade heavy armoured bootfalls) at pitch 0.90 with `Bass=2`, `HighPass=60`, replacing the hollow `stpmtlr` taps.
- `Accent_Servo` (`nod_apc_turret`, 260 ms slice) plays at `AccentLevel` of the step on every other stride. `[Infantry]` entries now take two optional fields, `TYPE=Step,Pitch,Level,AccentProfile,IdleProfile`.
- `Idle_Cyborg` (`rmtncomp1`, a quiet powered-suit hum, 650 ms slice, `Cutoff=3500`) plays while a Cyborg or Huey stands still. A unit must stand 8 s, then waits a random 12 to 40 s between sounds; at most 2 start per scan, 2.5 s apart globally, none within 4 cells of another (a standing group counts as heard when one of it sounds, so it hums like one unit), only within 100 px of the view, and never for cloaked, shrouded or fogged units. Timing uses a presentation-only random generator and the wall clock, so the simulation is unaffected. New `[Ambience]` keys (code defaults in brackets): `IdleVoices` [2], `IdleMergeCells` [4], `IdleMargin` [100], `IdleAfterMs` [8000], `IdleMinGapMs` [12000], `IdleMaxGapMs` [40000], `IdleGlobalGapMs` [2500], `IdleLevel` [0.35].
- Cyborg Commando: `Step_Heavy` at pitch 0.78, level 1.15, with `Accent_Piston` (`mgiantpist`) and `Idle_CyborgHeavy` (`mgiantpist`, `rmtncomp2`). The Cyborg Reaper walker uses `Step_Cyborg` 0.95, level 0.85 with `Accent_Servo` instead of the 1.40 pitch `Step_Heavy` clink.

Motor and hydraulic stride (2026-11-19, user: "Cyborg all types walking should sound more like electric motors or hydraulics"). The drive now plays on every stride and the bootfall becomes the every-other-stride accent:

- Cyborg and Huey: `CYBORG=Step_CyborgDrive,0.90,1.00,Step_Cyborg,Idle_Cyborg`. `Step_CyborgDrive` takes a 240 ms slice of `nod_apc_turret`, `gdi_apc_turret` (turret servo motors) or `door_open_hydrolic` (a hydraulic ram), pitch 1.05, `HighPass=90`; `Step_Cyborg` (the bootfall) plays at `AccentLevel` (0.4) on every other stride. `Accent_Servo` is no longer used.
- Cyborg Commando: `CYC2=Step_CyborgHeavyDrive,0.78,1.15,Step_Heavy,Idle_CyborgHeavy`. `Step_CyborgHeavyDrive` takes a 320 ms slice of `mgiantpist` (a large piston) or `door_open_hydrolic`, pitch 0.92, `Bass=2`.
- Cyborg Reaper (walker): `REAPER=Step_CyborgHeavyDrive,0.95,0.85,Step_Cyborg`.

All samples were already in `Ambient/`. Chosen by name and length, not by listening; each is one table line in `gen_spatial_ini.py` (`NAMED`, `INFANTRY`, `WALKERS`).

Other infantry idle clips from `_triage/ambient-infantry-idle.md` are not wired; they are waiting on the user's listening.

## Footsteps on veins

`Surface_At` in `ambience.cpp` used to map the vein overlay's land type (`LAND_WEEDS`) to the Tiberium surface, so infantry on veins played the crystal crunch `stptib`. A vein cell is now `SURF_VEIN` (`Surface_At` checks `OVERLAY_VEINS` and `LAND_WEEDS`), and `Ground_Under` reads the land type of the cell's terrain tile (`IsometricTileTypes[ITType]->Land_Type(SubTile)`), which the overlay hides. A squad on veins plays the step, crawl or troop loop of that ground and, for steps and crawls, a second layer from `Step_Vein` (`stpmudw1-4`, the wet mud steps) or `Crawl_Vein` (`crwlmud1-3`) at 0.6 of the usual level. A tile that reports Tiberium or weeds itself gives grass (snow in the snow theatre). Vehicles on veins play `Tread_Vein` and `Roll_Vein` (`mudtread`, `mudroll`) in place of the Tiberium tread.

## Veinhole monster

- Idle: `Scan_Monsters` keeps one `Veinhole_Idle` loop at each living veinhole monster within `ScreenMargin` of the view whose cell is neither shrouded nor fogged for the player. It uses the Environment slider and the ambient layer, so it is silent with Ambient sounds off. `Veinhole_Idle` is `alien_loop` (Renegade, 3.85 s) at pitch 0.6, `Cutoff=1800`, `Bass=3`, `Range=350`, level 0.45 of the loudness match.
- Hurt and death: `VeinholeMonsterClass::Take_Damage` calls `Play_Monster_Sound`, which plays a `SPATIAL.INI` profile at the monster unless its cell is shrouded for the player. Damage plays `Veinhole_Hurt` (`ricoflsh1-3`, Renegade bullet-into-flesh hits, pitch 0.6), at most once per 900 ms of wall clock. Death plays `Veinhole_Die` (`explodetiberium`, pitch 0.8, `Bass=3`) and `Veinhole_Cry` (`mutant_death01-04`, Renegade mutant deaths, pitch 0.5, `Cutoff=3000`, a 200 ms echo). These three carry `Effect=yes`, a new profile key that puts an INI profile on the effects bus, so they follow the Effects volume and play with Ambient sounds off. Their levels are matched to the ambient target (-22 dB), 7 dB under the weapon reports.
- Nothing here writes game state or draws a game random number; the hurt spacing is a function-local wall-clock time.
- `ricoflsh1-3` and `mutant_death01-04` were added to `pull_ambient.py` (`world\creatures`). Chosen by name and length, not by listening.

## Female mutant soldier voice

Table of every infantry type's responses (counts of lines in the merged `RULES.INI`, `firestrm.ini`, `YRPARITY.INI`; profile = `CHATTER.INI` extended voices):

| Type | Name | Select | Move | Attack | Die | Chatter profile |
| --- | --- | --- | --- | --- | --- | --- |
| E1 | Light Infantry | 4 | 3 | 4 | 6 | GDI_Rifleman (GDI), Nod_Rifleman (Nod) |
| E2 | Disc Thrower | 4 | 3 | 4 | 6 | GDI_DiscThrower |
| E3 | Rocket Infantry | 3 | 3 | 5 | 6 | Nod_RocketInfantry |
| MEDIC | Medic | 3 | 3 | 3 | 6 | - |
| WEEDGUY | Chem Spray Infantry | 4 | 2 | 2 | 6 | Nod_ChemTrooper |
| ENGINEER | Engineer | 3 | 2 | 2 | 6 | GDI_Engineer_Unit, Nod_Engineer_Unit |
| MUTANT | Mutant Soldier | 2 | 3 | 5 | 6 | Forgotten |
| MUTANT3 | Mutant Soldier | 2 | 3 | 5 | 6 | Forgotten |
| MWMN | Mutant Soldier (female) | 4 (was 0) | 3 (was 0) | 4 (was 0) | 4 | - |
| CIV1-6 | Civilian | 2-3 | 3 | 0-1 | 6 | Civ_A, Civ_B, Civ_C |
| CTECH | Technician | 3 | 3 | 3 | 6 | Civ_Tech |
| JUMPJET | Jumpjet Infantry | 4 | 3 | 4 | 6 | GDI_JumpJet |
| DOGGIE | Tiberian Fiend | 0 | 0 | 0 | 1 | - (an animal) |
| CYBORG | Cyborg | 3 | 5 | 4 | 3 | - |
| CYC2 | Cyborg Commando | 4 | 4 | 4 | 6 | - |
| HUEY | Huey the Infected Cyborg | 3 | 5 | 4 | 6 | - |
| UMAGON | Umagon | 4 | 3 | 4 | 4 | - |
| OXANNA | Oxanna | 4 | 3 | 3 | 4 | - |
| GHOST | Ghost Stalker | 3 | 4 | 4 | 6 | - |
| MHIJACK | Mutant Hijacker | 4 | 4 | 5 | 6 | - |
| SLAV | Slavick | 3 | 3 | 3 | 6 | - |
| CHAMSPY | Chameleon Spy | 3 | 3 | 3 | 6 | - |
| TRATOS | Tratos | 4 | 4 | 3 | 6 | - |
| ELCAD | Elite Cadre | 2 | 3 | 5 | 6 | Nod_EliteCadre |

`MWMN` was the only soldier with no select, move or attack lines. No `CHATTER.INI` voice set is a confirmed woman's voice, so `YRPARITY.INI` `[MWMN]` takes Umagon's original lines (`10-I000,10-I002,10-I004,10-I006`; `10-I016,10-I020,10-I022`; `10-I024,10-I026,10-I028,10-I030`), Umagon being the Forgotten's woman leader; her death cries (`DEDGIRL*`) were already set. The overlay is Definitive only; Classic and CnCNet keep the silent original. The words of these lines were not checked by listening.

## Environment sounds (b52)

`Scan_Environment` in `ambience.cpp` gives the ambient layer the terrain's own sound. The model (block counting, merging into sources, voice holding and fading) is the pure header `code/envsound.h`, tested by `tests/envsound`.

Sources, by family (`SPATIAL.INI` profile, samples; `*_loop` files are seamless loops made by `tools/audio/make_env_loops.py`):

| Family | What in the map | Profile | Samples |
| --- | --- | --- | --- |
| Water | water cell with land or ice beside it, or in a body as narrow as a river but short (a pond) | `Env_Shore` | `amb_waterby1`, `amb_waterby2_loop` |
| Water | water whose narrowest bank-to-bank crossing (either cell axis or diagonal) is at most `EnvChannelCells` and whose longest run is more than twice that | `Env_River` | `wriver1`, `wriververb1` |
| Water | other water | `Env_Sea` (pitch 0.9, low-passed at 3 kHz) | `amb_water_st_loop` |
| Water | layer on a shore source of at least `EnvSurfCells` cells | `Env_Surf` | `ocean_heavy_surf_02` |
| Fall | `WaterfallEast/West/North/South` tile sets (the tiles that carry the waterfall animations) | `Env_Fall` | `waterfall_large_01_loop`, `waterf2` |
| Tiberium | Tiberium overlay of the first `[Tiberiums]` entry (Riparius) | `Env_Tiberium` | `ambtiberium2_loop`; pitch 1.06 unripe to 0.94 ripe, level 0.6 to 1 |
| Tiberium | any other Tiberium whose colour differs (Cruentus, Vinifera, Aboreus) | `Env_TiberiumBlue` | `ambtiberiumchamber`; pitch 1.0 to 0.88 |
| Contaminated | `VEINS` overlay | `Env_Vein` | `slow_thick_bubble_01_loop`, `slow_thick_bubble_02_loop`, `moderate_thin_bubble_01` |
| Contaminated | `VEINHOLE`, `VEINHOLEDUMMY` overlays and terrain with `IsVeinhole` (`VEINTREE`), weight 6 | `Env_Veinhole` | `ambliquidtiberium_loop` at pitch 0.75, `Bass=4` |
| Contaminated | terrain that spawns Tiberium (`TIBTRE01-03`, `BIGBLUE3`) and names starting with an `EnvFlora` prefix (`FONA01-15`), weight 3 | `Env_Flora` | `ambtiberiumgas` |
| Contaminated | crystal and blue mold ground tiles (`CrystalTile`, `ClearToCrystalLat`+16, `CrystalCliff`+6, `BlueMoldTile`, `ClearToBlueMoldLat`+16) | `Env_Mold` | `amb_steam_loop`, high-passed |
| Contaminated | layer on a vein source of at least `EnvFliesCells` cells | `Env_Flies` | `amb_flies1_loop` |

Ice (`LAND_ICE` or the ice tile sets) is silent and counts as a bank. Inventory of the rules and theatre data that was looked at and not mapped: swamp tiles (`SwampTile`, `WaterToSwampLat`; not contaminated, no sample chosen), water caves, the `GASILO` and `GASPOT` animations (civilian gas silo and gas pot buildings, not Tiberium), `VEINATAC` (the veinhole's attack, a passing effect), `CRYSTAL1-4` (debris thrown when Tiberium is shot), `STEAMPUF`, `ICE01-05` terrain (ice floes, silent), and the `CRYSTAL01`, `CRYSTAL02`, `METEOR02`, `PEBBLE` Tiberium overlays (counted as Tiberium if a `[Tiberiums]` entry covers them). The rules define no persistent Tiberium gas or spore cloud object; the blossom trees' spore puffs are their own animation and are heard through `Env_Flora`.

How it works:

- Once per map (and again when the scenario name, `MapRect` or theatre changes, or a new game starts) it finds the box of the map's cells, classifies each cell's water (`EnvSound::Classify_Water`) and marks the poisoned tiles, and lays a grid of `EnvBlockCells` x `EnvBlockCells` blocks over the box.
- Each update (10 a second, with the rest of the layer) it takes the blocks under the view, keeps those whose middle is within `[Ambience] ScreenMargin` (500 px) of it, and asks `SpatialAudio::Place` how well each is heard. Of those, the `EnvRefreshBlocks` counted longest ago are counted again: water and poisoned ground from the static map, Tiberium (and its growth stage, 0..11 as ripeness), veins, the veinhole and flora from the cell. A cell under the shroud (`MapClass::Is_Shrouded_Apparent`, so an observer hears what the observer is shown) counts nothing, and the position of a source is the weighted middle of the uncovered cells only.
- Per family, the reachable blocks of each kind are merged (seeded by the most audible block, taking every block of that kind within `EnvMergeBlocks`) into sources. A source's level is `amount / (amount + Env<Family>Half)`, never above 1; its score is that level times how well it is heard. The `Env<Family>Voices` best sources play. A source near which a voice of its kind already plays counts `EnvHold` times more, needs only `EnvExit` instead of `EnvEnter` to stay, and keeps that voice; a new source of the same kind takes over a voice whose source was lost, and the voice glides there over `EnvGlideMs` with its loop running. Levels move at most one full step per `EnvFadeMs`. The surf and flies layers fade the same way and hold down to three quarters of their threshold.
- The beds are positional (not `Flat`): the spatial engine places, pans and dulls them with distance like the other ambient loops, and the layer's speech ducking (`SpeechDuck`) and the ambient master apply. Their level does not depend on the size of the view, so zooming out does not make them louder. During an ion storm Tiberium is `EnvIonBoost` louder.
- The gain of a voice is the Environment slider times `Env<Family>Level` times its level; Tiberium passes ripeness as the profile intensity, so a riper field is louder and lower.

Cost per update, bounded by the view rather than the map: at 3840 x 2160 the view and margin cover about 230 x 230 cells, so about 900 blocks are projected, about 450 are in reach and get a `Place` call, 32 blocks (2,048 cells) are counted, and merging is at most a few hundred thousand comparisons when one kind fills the whole view. The static pass runs once per map (one pass over the 512 x 512 cell array for the box, then up to four runs of at most 13 cells per water cell); memory is one byte per cell of the box and 164 bytes per block (about 0.5 MB on the largest maps). It reads the map only, draws no random number, saves nothing and runs under every ruleset.

Keys (`[Ambience]`, code defaults): `EnvWaterVoices` 2, `EnvFallVoices` 1, `EnvTiberiumVoices` 2, `EnvContaminatedVoices` 1 (0 turns a family off); `EnvWaterLevel`, `EnvFallLevel`, `EnvTiberiumLevel`, `EnvContaminatedLevel` 1.0; `EnvWaterHalf` 40, `EnvFallHalf` 4, `EnvTiberiumHalf` 24, `EnvContaminatedHalf` 12 (a vein counts 1, a blossom tree or flora 3, the veinhole 6); `EnvBlockCells` 8; `EnvMergeBlocks` 2; `EnvRefreshBlocks` 32; `EnvChannelCells` 6; `EnvEnter` 0.06; `EnvExit` 0.03; `EnvHold` 1.3; `EnvFadeMs` 1000; `EnvGlideMs` 1000; `EnvSurfCells` 40; `EnvSurfLevel` 0.5; `EnvFliesCells` 30; `EnvFliesLevel` 0.35; `EnvIonBoost` 1.25; `EnvFlora` `FONA`. Option: `[Audio] AmbientEnvironment` (0.5), the Environment slider in the AMBIENT group of the Audio page. The group's eight rows are 90 px tall instead of 100 so that it still ends above the footer (1888 of 1920).

Samples: `slow_thick_bubble_01`, `slow_thick_bubble_02` (from `Reference/Voices/Renegade/sfx/environment`) and `moderate_thin_bubble_01` (from `voice/UNLABELED`) were copied byte for byte into `audio_library/renegade/base/ambient` and `Ambient/`. `make_env_loops.py` measures each looped sample (length, level of the first and last 50 ms, the jump across the seam against the median sample step, spectral centroid); one whose ends differ by more than 2 dB or whose seam jumps more than three ordinary steps is cut to its steady part (100 ms windows within 6 dB of the median level) and its last 0.6 s (a quarter for short ones) crossfaded into its head with an equal-power fade. Rebuilt: `amb_waterby2`, `amb_water_st` (also folded to mono), `waterfall_large_01`, `ambtiberium2`, `slow_thick_bubble_01`, `slow_thick_bubble_02`, `ambliquidtiberium`, `amb_steam`, `amb_flies1`; used as they are: `amb_waterby1`, `wriver1`, `wriververb1`, `ocean_heavy_surf_02`, `waterf2`, `ambtiberiumchamber`, `moderate_thin_bubble_01`, `ambtiberiumgas`. Their `trims.tsv` rows are measured as `pull_ambient.py` measures. Not used: `amb_riverev` (a bass-heavy reverberant rumble, 70 percent of its energy under 200 Hz), `waterroll` (a vehicle sound), `ocean_heavy_surf_01` (2.8 s, decays), `waterf1` and `waterf3`, `ambtiberium`, `amb_flies2` (swells of 10 dB).

Previews at the default levels: `audio_library/_preview/environment/*.wav`, made by `tools/audio/make_env_previews.py` (the profile's Volume, pitch and filters, the slider's 0.5, a source level of 0.7 and the listener level at the middle of the view; the overall Ambient level and the Effects volume are left out). `rain_bed_reference.wav` is the rain bed through the same chain. Mean levels: beds -34 to -38 dBFS, waterfall -29, rain -26.5.

## Income tick level

The money counter's tick (`Rule->CreditTicks[0]` for credits going up, `[1]` for going down) is played in
`CreditClass::Graphic_Logic` for both the classic sidebar and the v2 HUD, as a plain `Sound_Effect` at 0.5, so it
is scaled only by the Effects level. `Options.EffectsIncome` (`SUN.INI` `[Audio]` `EffectsIncome`, 0 to 1, default 1)
multiplies that 0.5 for both ticks, read at each play, so the "Income tick" slider in the LEVELS group of the options Audio
page, under Music, Effects and EVA and units (5 percent steps), acts at once; 0 silences the tick. The default keeps the old level.

An earlier slider for the credits screen's song (`CreditsVolume`) was a misreading of "credits sound" and was removed:
the credits screen plays at the music level again.

### Income tick pops

The tick samples (`CREDUP1`, `CREDDWN1`, both 16-bit mono 22050 Hz ADPCM in `SOUNDS.MIX`) are 18.6 ms bursts. They play
through the DirectSound path (`DSAudio::Play_Sample_Handle`, one looping secondary buffer per sound, a maintenance pass on a
10 ms timer stops the buffer once the cursor has passed the end of the data); the money tick never touches the spatial or
miniaudio path. Decoded, `CREDDWN1` ends at 2371 (7.2 percent of full scale, the only short stock sound that ends this far
from zero), then the driver's zero fill follows, so every down tick ended in a step. The decoder also ran one sample past
the 205-byte frame (the frame header says 822 output bytes, the data holds 820) and read it from an uninitialised stack
buffer, which put a random 0.7 to 12 percent of full scale value at the end of the tick. Separately, any sound that was
stopped mid-wave (`Stop_Sample`, which includes the voice-stealing branch of `Get_Free_Sample_Handle` that clobbers a lower
priority sound when all 32 handles are busy) was cut with no fade.

Changes: `Sample_Copy` zeroes the bytes after a frame before decoding; a 2.5 ms linear fade-out is applied to the tail of
every one-shot sample as it is loaded (`Fade_Sample_Tail`, also on the last block of a long in-memory sample), so every
short effect ends on zero; `CreditClass::Graphic_Logic` lets a tick of each direction through at most once per 12 ms,
which only drops ticks when the frame rate is above about 80. Overlapping ticks do not click: each tick gets its own voice,
the mixer adds them, and the faded tail joins the next tick smoothly. Nothing else about the counter's sound or the Income
tick level changes.

Of the 275 stock 16-bit mono sounds in `SOUNDS.MIX`, 91 have a last frame whose output size is not a multiple of 4, so the
zeroed staging bytes remove a random last sample from all of them, not only from the credit ticks.

Spikes (2026-11-19, user: "the volume of that particular sound randomly spiking even when it's been dropped"). Followed
from `CreditClass::Graphic_Logic` to the mixer: the volume is set on the buffer before `Play` (`Play_Sample_Handle`,
after the buffer is stopped if it was still playing), the fade path keeps a handle's volume only for a music stream
(`IsScore` is cleared when a handle is reused), `Convert_Internal_To_Direct_Sound_Volume` has no wrap at low levels, and
nothing else plays `CreditTicks`. What remained is the stacking: a tick is 18.6 ms and the counter asks for one every
frame (16.7 ms at 60), so two copies overlapped, and since DirectSound starts a voice on its own ~10 ms mixing pass, the
gap between them on output varies from pass to pass. `CREDUP1` has two near full scale peaks at about 10 and 15 ms, so
when the second copy lands about 5 ms after the first, the peaks add (up to 6 dB louder than one tick, at any slider
setting); at other offsets they do not, which is why it sounds random. `Sound_Effect_Single` (`voc.cpp`) now plays a
sound only when no voice of the same sample is still playing (`VocClass::Is_Playing`, `DSAudio::Is_Sample_Playing`), and
the tick uses it in place of the 12 ms gate. The tick rate falls to one per voice lifetime (the maintenance pass stops a
voice 0 to 10 ms after its end, so about 35 to 50 ticks a second instead of 60). Built, not run; no listening test.

A stop or a voice steal still cuts the buffer with no fade. A volume ramp in `Stop_Sample` was tried and removed: the system
DirectSound mixer applies `SetVolume` and `Stop` once per mixing pass of about 10 ms, so a 3 ms ramp almost never reached the
output, and it held the calling thread for 3 to 6 ms per stop (up to 32 stops on focus loss). A real fade would need the
stolen sound to keep its buffer for a few milliseconds after the new sound starts. Voice stealing has not happened in any
logged session: across 302 `Debug/DEBUG_*.LOG` files the lowest handle ever opened is 22, so at most 10 of the 32 voices were
in use. Limits: built, not run.

The cause of the spikes (2026-11-20, `_triage/o22-pop-A.md` and `o22-pop-B.md`, both measured on the system mixer with a
probe, not in the game). The DirectSound mixer does not apply `SetVolume` or `SetPan` at once on a buffer that has played
before: the next sound on that buffer starts at the gain and pan the buffer last played with and glides to the new ones in a
straight line over about 3.4 ms. The tick shares the 32 buffers with every other 2D sound, and both tick samples have their
attack in the first millisecond (`CREDDWN1` peaks at 0.5 ms). A tick on a buffer that last played a click, an EVA line or
a unit reply (at the user's levels -7.4 dB against the tick's -32.5 dB) came out +15 dB (up) to +20 dB (down) over a clean
tick. The pop's level was set by the earlier sound, not by the Income tick slider, so turning the slider down made the
tick quieter and left the pop. Overlapping copies add 3.4 dB at most and were never the cause; the `Sound_Effect_Single`
gate of 2026-11-19 no longer drives the tick (the function is kept, with no caller).

Silent lead-in (`DSAudio::Play_Sample_Handle`, arithmetic in `code/audiotick.h`): a sample held whole in memory (under
three quarters of the 128 KB buffer, no file stream, no callback stream, not a music fade) is written 8 ms into the buffer
behind 8 ms of silence (whole frames at the sample's rate: 352 bytes at 22050 Hz mono 16-bit; silence is 0 for 16-bit and
128 for 8-bit). The gain and pan glide runs through the silence. 4 ms was already clean in the measurement; 8 ms allows for
a slower glide on another output device. It applies to every such sound, whatever its level was before, so there is no
per-buffer state to keep in step with the nine `SetVolume` calls. The silence after the sample now starts after the
lead-in, is clamped to the buffer end and uses the same silence byte. Cost: every 2D one-shot (interface sounds, EVA and
unit replies under 2.2 s, the fallback for a world sound the spatial layer does not take) starts 8 ms later, half a
frame at 60. Untouched: file streams (music, long speech), whose writes must stay on quarter-buffer boundaries; samples
longer than three quarters of the buffer, which also stream in quarters; the spatial layer (miniaudio); movie audio (its own
buffer in `ahandle.cpp`). Not chosen: baking the gain into the samples (fades, ducking and live sliders act on playing
sounds through `SetVolume`), a new buffer per play (a `CreateSoundBuffer` each time), a lead-in only when the level
changed (state to get wrong).

Tick cadence (`CreditClass::Graphic_Logic`, `Credit_Tick_Service`, `AudioTick::Take_Due`). Each step of the figure owes one
tick. A tick starts when one is owed and at least 20 ms of real time have passed since the last start, in either direction.
The owed tick is also started from `Call_Back`, which the frame-wait loop polls about once a millisecond, so a held-back
tick does not wait for the next frame. At 60 game frames a second counting up (a step every 16.7 ms) that is one tick
every 20 ms, 50 a second, evenly; counting down (a step every third frame) and at 30 frames a second or slower every step
ticks on the step, as in the original game. 20 ms is longer than the 18.6 ms tick, so copies never sound together, and a
whole number of the mixer's 10 ms passes. An owed tick not started within 100 ms (a pause, a stall) is dropped. Both the
classic sidebar and the v2 interface go through `Graphic_Logic`. Before, the single-voice gate let a tick through only
after the last copy's buffer was stopped (42 to 57 ms), giving 15 to 20 ticks a second in an uneven pattern of 50 and 67 ms.
Limits: built, not run; the in-game output was not recorded. Start times still fall on the mixer's 10 ms passes, so a
tick asked for 20.4 ms after the last may sound 30 ms after it now and then. Test: `tests/audiotick`.

## Unit voices and idle chatter (Renegade and Tiberium Wars lines)

Units listed in `CHATTER.INI` answer orders from a larger pool, call out what happens to them in a fight, and talk while
they stand idle. The lines are Renegade and Tiberium Wars voice recordings, processed into `Chatter\<voice set>\<name>.wav` (3,377 files in
75 voice sets, mono 16-bit 22050 Hz, 200 MB; the 32 `TW_*` sets hold the Tiberium Wars lines). The design, the mapping and the open questions are in
`_triage/plan-unit-chatter.md`. Which unit speaks with which voice set, the faction lock (`@GDI`/`@Nod` on every faction profile), the role rules and the attack-order pool are in `unit_voices.md`; `modernization/tools/audio/chatter_voice_rules.py` holds them and `build_chatter.py` applies it before every build. The line-by-line editor review is
`modernization/audio_library/renegade/chatter/EDITOR_REVIEW.md` (Renegade) and `EDITOR_REVIEW_CNC3.md` (Tiberium Wars); the build is `modernization/tools/audio/build_chatter.py`. The engine side is
`code/unitchatter.cpp`. A unit type in no profile, or the game with both options off or without `CHATTER.INI`, sounds
exactly as before.

Options (Audio page, VOICES group, under New announcer lines; `SUN.INI` `[Audio]`):

| Row | Key | Default | What it covers |
|---|---|---|---|
| Extended unit voices | `ExtendedUnitVoices` | yes | Added command responses and reactions |
| Idle chatter | `IdleChatter` | yes | Idle lines, false alarms, after-fight lines, civilian panic, and every exchange |
| Chatter level | `ChatterVolume` | 1.0 | Reactions and idle lines, 0 to 1 in 5 percent steps; not command responses |

The VOICES group is four rows: LEVELS ends at 834, EFFECTS MIX at 1268, VOICES at 1802, and the column may use 1920 of
the 3840 x 2160 design space, which is the same at 1080p and 4K.

### Command responses

`TechnoClass::Response_Select`, `Response_Move` and `Response_Attack` first ask `UnitChatter::Response`. When the unit
belongs to the local player, its type has a profile and the option is on, the unit's one voice decides: if it is the
original Tiberian Sun voice the original line plays as before, otherwise a Renegade line plays flat, like the originals
(see Voice identity). A Renegade voice never falls back to the original voice: with no line it stays silent. `Player_Assign_Mission` (techno and aircraft) first records the
order, so the response can tell the event apart:

| Event | When | Falls back to |
|---|---|---|
| Select | selected, no visible enemy within `AlertRange` | original lines |
| SelectAlert | selected, a visible enemy within `AlertRange` (10 cells) | Select |
| SelectCombat | selected within 3 s of its last shot | Select |
| Move, GroupMove | move, queued move or patrol; Group when `GroupSize` (3) or more are selected | Move |
| Attack, GroupAttack | attack | Attack |
| Escort | guard area on a friendly unit | Move |
| Garrison | enter a building that can be occupied | Move |
| Capture | capture, or an engineer entering a building | Move |

Other orders (enter a transport, deploy or unload, harvest, sabotage) have no Renegade lines, so a unit with a Renegade
voice says nothing to them; a unit with the original voice keeps the original lines. Lines that name a
side (`VsGDI`, `VsNod`) play only when the target is of that side and visible; `Night` lines only while the map's ambient
light is below `NightLight` (65, a code default in `[General]`). A voice set skips its last `NoRepeat` (2) lines for an
event. A new added response replaces the previous one only after `ResponseHoldMs` (400 ms); a click sooner gives no line.

### Voice identity

A unit has one voice for its whole life, for every command, reaction and idle line. The voices are the profile's
Renegade voice sets (weighted list) and the original Tiberian Sun voice, which is one more voice with a weight of
`OriginalShare` percent (50, or the profile's own value). `Mix(ID ^ FNV(type name))` first decides original or Renegade
by that share, then picks the Renegade set by weight. The original voice has no reactions or idle chatter.
`AbstractClass::ID` is saved with the object, so a soldier keeps his voice for life and after loading a save, and a squad
built together gets a spread of voices. A Renegade set is assignable to a unit type only if it has a line (of the exact
event, or a sibling of the same speaker: SelectAlert or SelectCombat for Select; GroupMove, Escort, Garrison or Capture
for Move; GroupAttack for Attack) for each of select, move and attack that the type answers in the original game. Sets
that fail this check are never assigned to that type: with the shipped data, among others GDI_Officer, GDI_Soldier,
GDI_Grenadier, the two rocket sets without Move lines, the tank crews without Move lines, Nod_Crew on Move, the engineer
sets without Select or Attack lines and all three Black Hand sets. A profile with no assignable set speaks in the
original voice only. A profile's Events list no longer silences orders. A type shared by two sides (`E1@GDI`, `E1@Nod`) picks its profile from the owner's
side (`House->Class->Side`); a captured unit can change voice. Nothing about the voice is stored or saved.

### Bombing runs

`UnitChatter::Bombing_Run(HouseClass const * owner)` plays one line of the event BombingRun to the local player when
`owner` is the player and the Extended unit voices option is on. It is called from `SuperClass::Place` for
`SUPER_AIR_RAID`, once the run is launched, on every machine; it plays flat (no position) and touches no game state.
It picks one voice set that has BombingRun lines and whose `Side=` is the owner's (or has none), then a line by the
usual no-repeat rule. The shipped lines are GDI only (`GDI_OrcaPilot`: "Starting my run now", "Starting my attack run";
`GDI_A10Pilot`: "This is Eagle Claw 1, starting Attack Run", "This is Eagle Cloud One, starting attack run"), so a Nod
owner hears nothing. The Orca no longer has a Renegade profile: it answers every order in its original voice. Another
power that wants the line calls the same function.

### Reactions (Extended unit voices)

Only the local player's own units react, only while visible (not in limbo, underground, cloaked, disguised, shrouded or fogged) and on
screen or within `Margin` (1) cell of it. Lines play at the unit through the spatial audio, at `[Reactions] Level` (0.85),
and follow it while they play. Limits: one reaction at a time, none while a command response plays, `UnitGap` (20 s) per
unit, `GlobalGap` (4 s), `MaxPerMinute` (8), and `EventGap.<Event>` and `Chance.<Event>` from the INI. A queued reaction
that cannot play within 1.5 s is dropped (8 s for Produced).

| Event | Source |
|---|---|
| EnemySpotted | the unit's target goes from none to a visible enemy, no order in the last 5 s, calm for `SpottedCalmTime` (15 s) |
| Fighting | a shot within 3 s of the unit's previous one (observer call in `TechnoClass::Fire_At`) |
| UnderFire, NeedBackup | damage from an enemy after 15 s without damage; NeedBackup at or below `ConditionYellow` (observer call in `TechnoClass::Take_Damage`) |
| FriendlyFire | damage from its own or an allied house |
| AllyDown | the nearest own profiled soldier within 4 cells of an own soldier who died |
| Kill, KillVehicle, KillStructure, KillStreak, KillStealth | `TechnoClass::Record_The_Kill`; Streak is a second kill within `StreakWindow` (4 s); Stealth is any kill by a cloakable type; no kill line when the victim died under shroud or fog or cloaked |
| KillBurn, KillChem | join the Kill pool of the flame and chem voice sets; those sets sit only on flame and chem units, so no warhead test is needed |
| Crush | `UnitClass` crush loop marks the vehicle just before `Record_The_Kill` |
| Promoted | the unit's veterancy rank rises (polled) |
| Produced | `HouseClass::Place_Object` sends a unit out of its factory; waits for the announcer to finish |
| IdleDamaged | a vehicle at or below `ConditionYellow` standing still with no target for 30 s |

A sighting or a kill can open a Spotted or AfterKill exchange instead (below), when Idle chatter is on.

### Idle chatter

The scan runs every 500 ms of game time over every infantry, unit and aircraft the player can see. Idle lines come from
infantry and civilians whose profile has `Idle=yes`, own and allied always, enemies while visible at `EnemyLevel` (0.7),
unless `[Idle] Enemies=none`. A unit is idle when it is standing (stand, guard, prone or an idle animation), has no target
and no destination. It speaks only on screen or within `Margin`, never while the announcer speaks or for
`AnnouncerGuardMs` (1500 ms) after.

| Event | When |
|---|---|
| Idle | idle `IdleAfter` (20 s), its own gap passed, no visible shot within `CalmRadius` (10 cells) for `CalmTime` (15 s), no enemy near |
| IdleAlert | the same, with a visible enemy within `AlertRange`; never for an enemy the player cannot see; for civilians an enemy is a unit of a house not allied with the player |
| AlertOver | the alert ends within 20 s after the unit spoke IdleAlert and it did not fire |
| CombatOver | `CombatOverDelay` (5 s) to 25 s after its last shot, no enemy near, no shot near for 5 s; once per fight |
| Panic | a civilian with a visible shot within `PanicRadius` (6 cells) in the last 3 s, `EventGap.Panic` (25 s) |

Limits: `UnitGapMin..UnitGapMax` (120 to 300 s) per unit after it speaks, `GlobalGap` (30 s) between idle starts,
`MaxPerMinute` (2), `MaxVoices` (1, at most 4) idle talks at a time. Level: `[Idle] Level` (0.85; the files already carry
3 dB of idle attenuation, so the total is the plan's 0.6) times `ResponseLevel`, the voice set's `Level` and Chatter level.

Exchanges: in an Idle, Alert or CombatOver slot, `ConversationShare` (40 percent) of the time, at least `ConversationGap`
(90 s) after the last, the module looks for an exchange whose first turn is the speaker's voice set and whose other
speakers are each voiced by a different unit of the same or an allied house within `PairRadius` (3 cells) of the first,
on screen, standing idle and not engaged (for Spotted and AfterKill exchanges they need not be idle). Turns play in
recorded order, `TurnGapMin..TurnGapMax` (350 to 800 ms) after the previous one ends, each at its own speaker.

A line stops with a 150 ms fade, and the rest of its exchange is dropped, when a speaker is given an order, is hurt or
fires (Spotted and AfterKill exchanges ignore firing and hits), dies, goes into a transport or building or underground, is cloaked or
disguised, or goes under shroud or fog, and when the announcer starts to speak. An added command response also stops
the answering unit's own idle line or reaction.

### Playback and memory

`SpatialAudio` has a third bus for voices (`Play_Voice`, `Set_Voice_Level`). Its level is the Effects volume raised to
the 5/3 power, the curve the old DirectSound path gives the stock responses, so added and original responses match at
every setting. Voice lines have no pitch jitter or Doppler; placed lines get the world sounds' range, spread and weather
dulling, flat ones none. They rank with the game's effects above ambience for the 48 real voices.

Samples load on first use: the file is read from the game folder, decoded by miniaudio (any WAV it reads, mixed down to
mono, at most 30 s) and kept in a cache of `VOICE_CACHE_BYTES` (8 MiB, about 190 s of 22050 Hz audio). Past that, the least
recently used lines that are not playing are released. Nothing is preloaded. A missing or bad file is logged once to the
debug log (`SPATIAL: voice ... not available`), remembered, and skipped; a response then falls back to the original line.

### Simulation safety

The observer calls (`Note_Order`, `Note_Fire`, `Note_Damage`, `Note_Kill`, `Note_Crush`, `Note_Produced`) write only the
module's own state, keyed by object ID, and never query the map or play sound; visibility is judged at the next update.
The module uses its own xorshift generator seeded from the wall clock, never `Scen->RandomNumber` or `Random_Pick`.
Its time counts milliseconds while the game frame advances, so cooldowns stand still while the game is paused. It is
cleared when the frame counter goes back or jumps (a new game or a loaded save), and `CHATTER.INI` is read again then. No
saved, synchronised or networked state is added; replays and lockstep are unaffected. The local player's choices change
only what that player hears.

### Not done

- Healing and repair, transport Enter, Deploy/Unload, Harvest and Sabotage have no Renegade lines and stay as they were.
- KillStealth does not test whether the victim had targeted the attacker.
- `Side=` in voice sets and conversations is read as documentation only.
- Limits: built, not run. No line has been heard in the game; the 291 "listen" rows of the mapping still need a listen.

## Aircraft flight loops (b42)
Aircraft engine loops live in SPATIAL.INI [Units] (generated by tools/audio/gen_spatial_ini.py). Pitch 0.85..1.30 and level
follow speed; hover is 0.7x and lower in pitch; a landed aircraft fades after 0.5 s and is silent on the pad. The drop pod
(DPOD) now has a jet loop. Up to AirVoices=4 loops at once. Built, not run.

### Radio treatment and idle level (b42-chatter-radio)
Measured on the 40 original infantry responses: energy peaks at 1-2 kHz, 300-500 Hz sits 24 dB and below 300 Hz 35 dB under that band, 3-4 kHz is -10 dB, a flat hiss floor sits near -23 dB above 5 kHz, crest factor 17 dB (not saturated) and each ends in a plain decay with no squelch burst. Renegade lines had 300-1000 Hz at 0 to -15 dB and crest 10 dB. `build_chatter.py` now runs `radio_treat` on every Renegade line (600 Hz 3rd-order high-pass, 6 kHz 2nd-order low-pass, a hiss bed 40 dB under the speech that follows the speech envelope); no saturation or squelch tail, since the originals have neither. Median band profile after: 300-500 Hz -14.6 (was -5.9, originals -23.5), 150-300 Hz -34.8 (originals -34.5). A steeper 800 Hz filter matched better but made the speech recogniser fail 48 short barks, so the corner stays gentler (36 lines fail the build checks, were dropped). Untreated first-build copies are in `C:\Westwood\SUN\Chatter_untreated`. Idle level: `[Idle] Level` 0.85 to 0.55, `[General] EnemyLevel` 0.70 to 0.50 (set in the script, so rebuilds keep them). The Chatter level slider scales idle lines and reactions (`Chatter_Volume()` in `unitchatter.cpp`), not command responses. Built, not run.

### Tiberium Wars lines (stage 3 build)
The `TW_*` voice sets come from the owner's Command & Conquer 3: Tiberium Wars install (catalogue `Reference\Voices\CNC3`, rows with `source_catalogue` `CNC3` in `mapping.csv`, selection in `tools/audio/cnc3_chatter_select.py`). They go through the same trim, loudness match, limiter, checks and speech-recogniser test as the Renegade lines (982 of 995 ship after the editor review; the 13 that fail are listed in `build_report.json`). The radio step differs, from the measurement `build_chatter.py` now repeats in `build_report.json` under `tw_radio`. These lines were mastered with their own radio effect: their top end already matches the originals (98% of the energy under 3.6 to 3.9 kHz against 3.6 to 4.3 kHz; over 5 kHz they carry 22.6 dB under the line against 20.9 dB for the originals) and they have a hiss floor of the originals' size and a crest factor of 15 dB (originals 17 dB). What they lack is the thin low end: 0-300 Hz sat at -6.7 dB, 300-500 Hz at -1.1 dB and 500-1000 Hz at +0.7 dB, against -33.1, -23.5 and -14.0 dB for the originals (infantry, relative to the 1-2 kHz band). Renegade's band-pass would have cut the top a second time and the hiss bed would have doubled their noise, so `tw_treat` applies one 900 Hz 3rd-order high-pass and nothing else. After it the infantry lines sit at -39.0, -20.6 and -5.9 dB (mean distance from the original profile below 5 kHz 9.4 dB before, 2.8 dB after; vehicle 10.5 to 4.4, pilot 10.2 to 3.3; the Renegade lines reach 3.8 for infantry). A 900 to 1000 Hz corner was the best of the 3rd and 4th order high-passes tried at 600 to 1200 Hz; a low-pass made things worse because it empties the 8-11 kHz floor the originals have.

`tools/audio/chatter_assign_check.py` simulates the engine's assignability rule (first profile naming the type, select, move and attack answered in one voice, from `CHATTER.INI` and the rules with and without Firestorm) and compares it with the draft INI. After this build all 32 `TW_*` sets are assignable to every unit type they were mapped to, and no failed line removed an answer; `assignability.csv` in the chatter folder lists every unit type with its voices. Not run in the game.
