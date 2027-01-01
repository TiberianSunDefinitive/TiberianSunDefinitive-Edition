# Tiberian Sun Definitive Edition: Changes from 26.12.21a to 26.12.21b

Changes shipped in **26.12.21b** on top of 26.12.21a across gameplay, structures, units, 3D models, rendering, audio, campaigns, scripting, input and upstream OpenTS bugfixes.

## Highlights

- **Compact GDI Tiberium Silo (`GDISILO`)**: GDI gains its own 2×2 Tiberium Silo (`CASILOG`, `Storage=120`, `Prerequisite=PROC`) with a new tactical studio cameo (`GSILICON`), leaving `GASILO` exclusive to Nod.
- **Buildable, destructible Orca Harvester (`OH07`)**: Players holding any captured Processing Platform (`CAPLAT`, `CAPLATE`, `CAPLATW`, `CAPLATN`) can now build `OH07` at a War Factory (`Cost=1400`, `Points=55`). It is targetable and destructible, harvests on wheels, fills silos first and converts overflow directly into credits at owned platforms without stalling in holding hover.
- **Captured factory faction identity & dual ConYard primary switching**: Captured Construction Yards, Refineries, Barracks and Hands of Nod preserve their origin faction's artwork, produced units, free harvesters, voices and cameos. Exclusive-owner cameos follow unit faction, and dual Construction Yard primary switching works again under Definitive rules.
- **3D rail bridges, skinned Nod infantry & refreshed cameos**: Rail bridge spans attached to road bridge heads (`FSGDI07`) now load all 12 3D rail models, `E1NOD`/`E3`/`ENGINEERNOD` upgrade to 19-node skinned 512×512 `TSM3` models, and `REFICON`/`NREFICON` are re-rendered from the live paired refinery models with green bay-available signal bars.
- **Rendering, shroud, snow footprints & Wolverine polish**: Shroud now masks CAS sharpening, AA and HD terrain reconstruction; snow footprints match alternating boot shapes beneath 3D boots/shadows/smoke; bridge rings and brackets clear road and rail decks; and Wolverines gain smooth geometric aiming, suppressed hull recoil, faster stops and bisected crouch clearance.
- **Audio, IME input & campaign fixes**: Heavy Mammoth Tanks (`4TNK`, `TD4TNK`) use dedicated non-APC 4-bit IMA-ADPCM motion audio; `Ctrl+Space` and IME hotkeys (including JIS `VK_OEM_ATTN`/`VK_OEM_FINISH`) work in-game; *Sheep's Clothing* (`NOD6A.MAP`) uses a clean single-house DarkRed→Gold capture recolor via new trigger action `140` (`TACTION_CHANGE_HOUSE_COLOR`); and 11 upstream OpenTS plus 11 mainline bugfixes are integrated.

## New structures, units and balance

- **GDI Tiberium Silo (`GDISILO` / `CASILOG`)**: Added a compact 2×2 GDI Tiberium Silo (`[SidebarCounterparts] GDISILO=GASILO`, `Owner=GDI`, `Image=CASILOG`, `Prerequisite=PROC`, `Storage=120`) with full 3D damage/winter/rubble meshes, 14 lamps, classic fallback sprites and studio cameo `GSILICON`. `[GASILO]` is now Nod-only (`Name=Nod Tiberium Silo`, `Owner=Nod`, `Storage=120`).
- **Orca Harvester (`OH07`)**: Made `OH07` buildable by GDI and Nod (`[PrerequisiteGroups] AERIALREFINERY=CAPLAT,CAPLATE,CAPLATW,CAPLATN`, `TechLevel=1`, `Cost=1400`, `Points=55`) and destructible (`Immune=no`, `LegalTarget=yes`, explosion/debris/smoke and harvester chatter). Added `AirHarv::Bypasses_Storage_Wait` so player-owned `OH07`s bypass silo storage holds when docking at aerial refineries — filling silos first and converting overflow directly into credits even at full storage without stalling or bouncing on manual clicks — and fixed `HarvesterQueuePenalty=0` dock matching to use all configured `Dock=` orientations instead of only `Dock[0]`.
- **Heliport prerequisites**: Under Definitive rules, four-pad GDI and Nod Heliports (`GAAIRC` / `NAAIRC`) now require their faction's Tech Center (`GATECH` / `NATECH`) and `TechLevel=6`.

## Captured factories, factions and sidebars

- **Origin faction preserved on capture**: Captured Construction Yards, Refineries, Barracks and Hands of Nod preserve their origin faction identity for artwork, production direction, free harvesters, unit voices and cameos (`ProductionFaction` helpers in `foundrylogic.h`).
- **Exclusive-owner cameos & dual ConYard primary switching**: Under Definitive rules, non-shared unit/structure cameos (`MOBWARG`, `MOBWARN`, `GADEPT`, `GDISILO`, `GASILO`) always follow their producer faction regardless of owning house. Restored primary-factory switching for Construction Yards and Helipads (per-factory queue checks only), updating the floating HUD `Primary` button, bottom-bar selection portrait, parked queue strip and Classic sidebar redraw flags.
- **Neutral/Special hardening & barracks flag**: Hardened `House_Origin` / `Object_Origin` so `[Neutral]` and `[Special]` structures remain unmorphed on capture while `Side=GDI, ActsLike=1` houses resolve consistently to Nod. Captured GDI Barracks (`GAPILE`) continue flying the Nod flag while training GDI infantry.
- **Nod-origin vehicle looks**: Nod-origin `MCV` and `LPST` select the `NMCV` and `NLPST` models cleanly.

## 3D artwork, animations and cameos

- **3D rail bridge deck detection**: `Bridge3D` now tracks `_HasDeck[ROAD/RAIL]` directly from `IsBridgeDeck` cells (`Is_Overlay_Bridge()` / `Is_Overlay_Rail_Bridge()`), ensuring all 12 `RAIL_*_W.TSM` 3D rail models load even when spans attach to road `BridgeSet` heads (as on `FSGDI07.MAP`).
- **19-node skinned Nod infantry**: Upgraded `E1NOD`, `E3` and `ENGINEERNOD` to 19-node skinned `512×512` Zstd `TSM3` models (`Flags=0x115`) with matching 400-frame `.TSA` animation sets.
- **Infantry motion & civilian life**: Added full-cycle starting phases, reciprocal stride and cadence variation (up to ±9%), independent posture and breathing across five infantry archetypes and four civilian styles (with zero mechanical breathing), `Idle1`/`Idle2` selection, glances, visual crosswalk delays (0–220 game ms), pedestrian resume fixes and Fiend phase offsets.
- **Wolverine animation & clearance**: Replaced raw ballistic pitch with smoothed geometric line-of-sight gun elevation clamped to `[-0.070, +0.180]` rad (level when idle/marching), suppressed generic hull recoil while retaining gun shake/jolt, shortened stop settle to 230 ms (Titan stays 300 ms), replaced ankle-Z cutting with smooth pelvis-space crouch bisection and removed the vertical torso crouch offset so the torso stays socketed onto the pelvis.
- **3D Tiberian Fiend deaths**: Enabled 3D death clips for Tiberian Fiends across all six `InfDeath` modes, direct blasts, burning and distant models while preserving synchronized removal and explosion timing for instant deaths.
- **Refreshed refinery & silo cameos**: Re-rendered `REFICON` and `NREFICON` (256×192 PNG, 36-frame Zstd DX10 BC1 `_ANIM.DDS` and Classic 64×48 SHP) from the live paired refinery models — including the GDI bare-limestone crown-ring match, spinning fans, pulsing beacons, Nod volumetric flare flame and `#1AFF52` paired bay-available entrance signal bars — and packed matching studio `GSILICON`.

## Rendering, lighting, shroud and effects

- **Shroud masking**: Shroud coverage now masks CAS sharpening, anti-aliasing and HD terrain reconstruction (`bgfxbackend.cpp`, `fs_shroud.sc`, `fs_present_sharp.sc`).
- **Bridge selection brackets & rings**: Ground brackets and selection rings lift to bridge deck height with depth bias so they render cleanly over road and rail bridge decks (`techno.cpp`, `unitind.cpp`, `hudaudiologic.h`).
- **Boot-sized snow footprints**: Infantry snow footprints now render alternating boot impressions sized to `28×12` leptons (12-lepton lateral offset), exclude wildlife (`IsDoggie`), habitat-locked creatures and crawling soldiers, handle bridge lift/ramp slopes cleanly, and layer strictly beneath 3D boots, shadows, sprites, smoke and shroud in both supersampled and non-supersampled zoom paths (`gpucfx.cpp`, `fs_cfx.sc`, `shaderfx.cpp`, `partsys.cpp`).
- **Collapsible terrain & cliff ordering**: Soldiers remain visible through falling slabs, walkable sculpted ramps apply a subtle depth setback, and cliff ghosts split around water so Z-writing soil ghosts emit before water while read-only rock/ice slabs emit after (`gputerrain.cpp`, `cliffcollapse.cpp`, `map.cpp`).
- **Wall shadows & `FSGDI07` parking-lot glow fix**: Corrected wall shadow caster elevation, shadow bias and sidebar origin while suppressing duplicate contact shadows on submitted meshes (preserving tower-light occlusion). Suppressed 44 stock parking-tile glow entries per theatre and invisible positive lamp pools responsible for phantom spots on `FSGDI07.MAP` while keeping negative lights and visible fixtures intact.
- **Shroud-reveal updates & damage-stage tracking**: Terrain and Tiberium growth update as shroud lifts with immediate display of existing crystals, spawning-species preload, loose-prop prefetch and viewport-first texture refinement. Building damage tracking now follows actual mesh stages (immediate preloaded swaps, 0.25 s async fade-in, 2 s snow retention).
- **HD speech bubbles & pip/rank indicators**: Speech bubbles and recognized special pip/rank frames render smoothly at zoomed resolution while retaining the classic bubble fallback when HD indicators are disabled.

## Audio and voices

- **Mammoth Tank motion audio**: Replaced Renegade APC-derived audio for `4TNK` and `TD4TNK` with three block-aligned 4-bit IMA-ADPCM (`22050 Hz`, mono, `tag=17`) heavy Mammoth recordings (`tw_mammoth_loop.wav`, `tw_mammoth_start.wav`, `tw_mammoth_stop.wav`).
- **Mobile Sensor Array voices**: Tightened `[User_LPST]` to `TW_GDI_Rig:3` (removing `KillBurn` and removing `[User_GADPSA]` so deployed arrays inherit `LPST` cleanly) and switched `[User_NLPST]` to `Nod_Crew:2,TW_Nod_ArtilleryCrew:1`.
- **Crate announcements**: Removed both erroneous *"Mutant supplies found"* voice announcements when collecting money or Tiberium crates.

## Campaigns, scripting, UI and input

- **Same-theater missing-image reload**: `TerrainTypeClass::Init` and `AnimTypeClass::Init` now reload missing theater `.SHP` artwork even when loading two successive maps in the same theater, fixing invisible/inactive Riparius trees and theater animations.
- **Trigger action `140` (`TACTION_CHANGE_HOUSE_COLOR`)**: Added custom action `140` to switch a house to a named `[Colors]` scheme (or zero-based index) in place, refreshing structures, animations, units, radar and HUD without transferring ownership or cancelling orders (zero save-format change).
- **Campaign multi-control & *Sheep's Clothing* (`NOD6A.MAP`)**: Allowed `EVENT_SELL`, `EVENT_DEPLOY` (garrison evacuation) and `EVENT_EJECT_PASSENGER` for `GAME_NORMAL` player-controlled houses, and rebuilt `NOD6A.MAP` from stock `MAPS02.MIX` as a clean single-house `[Nod]` mission using action `140` to recolor DarkRed→Gold upon capturing the GDI Construction Yard.
- **Briefing & holotable flow**: Loading briefings retain all four panels when ready, Execute skips the unnecessary return animation, and *Sheep's Clothing* displays its correct objectives in both holotable and flat views.
- **IME keyboard handling**: `Ctrl+Space` and dedicated IME keys — including JIS `VK_OEM_ATTN` (`0xF0`) and `VK_OEM_FINISH` (`0xF1`) — now pass through cleanly in-game while `Alt+Space` remains held.

## Upstream OpenTS and mainline bugfixes

- Ported 11 upstream OpenTS fixes from `b016fcf9e..9c2d5e9dd` (plus the `combat.cpp` projectile-pitch fix from `d91dc772f`), 10 mainline Step 3 fixes and multiplayer host/client save version filtering. Highlights include missing pod/ion/shape/cameo safeguards, sidebar mouse-wheel and locked-input gating, scenario filename bounds, firing-weapon laser settings, `LaserOuterColor` channels, `Shadow=no` projectile shadows (CPU and GPU), Definitive carryall drop facing, gate/deployed-vehicle sale protection, transport unload `DeploySound` suppression, long player-name/alliance/defeat message bounds, observer ownership exclusion, duplicate `KEYBOARD.INI` binding handling, software blitter depth/alpha stepping fixes, and hardened ion-storm music resume and playlist retry handling. See [upstream-port-log.md](upstream-port-log.md) (Stage 8) for the full commit table.
