# Modernization roadmap (reset after audit, 2026-11-07)

This replaces the "production-ready" claims in the earlier `audit_*.md` files. Those
files describe standalone test harnesses, not the running engine.

## Measured state

- 3840x2160, B5G6R5 CPU surface presented through bgfx/Direct3D 12: about 19-21 FPS.
- One BENCH unit is 16 TSC cycles. `Tactical::Render` runs three times per frame, so the
  logged `tactical` value is a per-call mean. About 86% of the frame is tactical drawing
  (terrain about 17 ms, shroud about 9 ms, other fills and blits about 11 ms); the present
  copy is about 6 ms.
- The game is render-bound. With `GameSpeed=0` the simulation advances once per rendered
  frame, so faster rendering also speeds up play unless `GameSpeed` is capped.
- Only `rhi_framegraph`, `clustered_lighting_bridge` and `render_interpolator` are called
  from the engine. None does GPU work, and the first reports fake timings.
- `YRPARITY.INI` loads unconditionally, so "Purist" mode does not exist. Several defaults
  contradict `ENGINE_HOOKS_SPEC.md`.

## Phase 0 - measure (done in this change)

- `gscreen.cpp`: the BENCH line now also logs `findpath`, `ai` and `threat`.
- `modernization/build_and_report.ps1`: builds Release and writes `build_report.txt`.

## Phase 1 - render hot path (render-only, verify composite CRC)

1. Remove the duplicate DepthBuffer/AlphaBuffer fills between the PAN and BACKGROUND passes
   (`tactical.cpp` ~1290, ~1370). About 2-3 ms.
2. Skip `Clear_Alpha_Tile` on full redraw (`cell.cpp` ~2626). About 2-4 ms.
3. Present without the per-frame 16 MB `bgfx::copy`; use `makeRef` (`bgfxbackend.cpp` ~541).
4. Draw tiles straight into the composite on full redraw (`tactical.cpp` ~1305, ~1412).
5. Stop forcing a full redraw every frame (`tactical.cpp:1197`). Gate behind an INI flag and
   add a debug mode that renders both ways and compares. About 20-28 ms, highest risk.
6. Hoist globals out of the `Draw_Tile` inner loop (`isotype.cpp`).
7. Remove the CPU clustered-lighting overlay from the default path.
Must keep: `CellClass::ShadowFrame` and `FogFrame` writes (saved in games).

## Phase 2 - simulation (bit-identical results required)

Remove hot-path `DebugString` in `astar.cpp`; bound `HierNodePool`; reuse the per-frame
`Teams` copy in `LogicClass::AI`; precompute tech-building flags; reorder pure checks in
`Evaluate_Cell`. Do not throttle failed paths or change scan delays in Purist mode.

## Phase 3 - GPU rendering (incremental)

Terrain as instanced quads with a palette/brightness LUT, then shroud from a cell-grid
texture, with objects and UI staying on the CPU surface as an overlay. Sprites and voxels later.
Delete or rewrite the stub subsystems rather than building on them.

## Phase 4 - RA2 gameplay

Data first: engineer capture at any health, 30-unit queue (done). Then fix the Purist
defaults and add a real `RulesetMode` gate. Engine work, by value: rally points, data-driven
tech buildings and IFV, garrison polish, parallel-AI-queue fix, then the large items (defense
queue tab, mind control, Chronosphere, Force Shield) which need new events 36+, a save
version bump and CRC coverage.

## Feature backlog and open decisions (updated 2026-11-16, seventh update)

Landed in commit cf319bf9 (built, deployed, not yet checked in play): vehicle idle animations
(`idle_animations.md`), environment ambient sound (`audio_weapon_sounds.md`), the burrow effect's
lighting, and the computer-player code fixes of `ai_review.md` section 11 (notes `b51` to `b54`).
Landed with commit e09c5e9c: 982 Tiberium Wars unit voice lines in 32 voice sets beside the Renegade
voices (`_triage/plan-unit-chatter.md`, `audio_library/renegade/chatter/EDITOR_REVIEW_CNC3.md`).
Landed with commit 3f2c502c, version 0.2.2: the ruleset leak batch. An audit of every simulation
change against upstream confirmed 85 that still ran under Classic and CnCNet; all are now limited to
Definitive (18 rules keys in `YRPARITY.INI`, the rest by ruleset), so those rulesets play as the
original game (`_triage/leak-audit/`, notes `b55-leaks-*`). The new `Game.exe` needs the new
`YRPARITY.INI` beside it.

Decided by the user on 2026-11-16 (after the leak batch): under Classic and CnCNet weather has no
effect on units apart from the game's own ion storm, so storm sight loss stays off and ion storms
on `IonStorms=yes` maps stay; Auto-place upgrades stays on by default; no night there, drawn or
otherwise; King of the Hill keeps the guard post in every ruleset. Also: the computer scouts for up
to five minutes, scouting becomes a movement command for the player's units (lane `b56`), Umagon's
cameo takes her look from the cutscenes, and the other infantry sprites are built from the
redesigned light infantry plus each unit's cameo art (lane `b57`).

Landed with commit 7645bd8f: the Scout order (Alt+S, interface automation that issues ordinary move
orders; `unit_behaviour.md`) and the computer's scouting window at five minutes.

Landed with commit b6c68a30, version 0.2.3 (built, deployed, not checked in play; notes `b58` to `b61`): the
Disc Arena mode (`disc_arena.md`; disc throwers only, GDI lock, fixed dropship drops, a point a kill, 10
minutes on the modes' clock, sudden death on a tie); the Prone order for infantry (Alt+P and a command-bar
button, Definitive; `unit_behaviour.md`); the spy and excavator check (`chameleon-spy.md`,
`excavator_levelling.md`: the spy could never be trained and is now tech level 6 under Definitive, a sold or
captured radar no longer leaves the spy the owner's view, the excavator's deploy key works below a hill); and
the caption review tool (`Captions\Review captions.bat`, `tools/captions/review`). Plans written and waiting
for answers: `_triage/plan-musical-chairs.md` (MC-1 to MC-11) and `_triage/plan-tacitus-fragments.md` (TF-1
to TF-13).

Decided by the user on 2026-11-16 (after commit b6c68a30): the spy stays in the campaign; a structure that
changes owner clears the spy's access; infantry held prone are also harder to detect; a match time limit
that ends on score, as a Timed Battle mode and an option for Sole Survivor; Sole Survivor crates may hold a
single-use Ion Cannon, Multi-Missile or Chemical Missile; Musical Chairs gets a deathmatch variant (last
survivor wins, no time limit); Tacitus fragments are picked up and carried back to base, not held by
standing on them; ideas wanted for a David versus Goliath mode and a prop hunt (small maps only). The ten
run-2 cameos are not reviewed yet.

Landed with commits ca48dbdb and 4d13e940, version 0.2.4 (built, deployed, not checked in play; notes `b62`
to `b64`): the match time limit and the Timed Battle mode, the Sole Survivor super weapon crates
(`game_modes_crates.md`), a captured structure shedding its spies (`chameleon-spy.md`) and held-prone
infantry noticed only inside 60% of scan range (`unit_behaviour.md`). Papers written or revised, all waiting
for the user's answers: `_triage/plan-musical-chairs.md` (deathmatch variant is the default; MC-1 to MC-18),
`_triage/plan-tacitus-fragments.md` (fragments carried home and stored; TF-1 to TF-24),
`_triage/plan-horde-defence.md` (up to four players, difficulty by player count; HD-1 to HD-15),
`_triage/ideas-asymmetric-modes.md` (David versus Goliath DG-1 to DG-5, prop hunt PH-1 to PH-6) and
`_triage/ideas-assassin-modes.md` (AS-1 to AS-8). The image run of 21:22Z failed on Antigravity's usage
quota; a retry is scheduled for 23:25Z.

Decided by the user on 2026-11-16 (after commit 4d13e940): super weapon kills are credited to the player
who fired the weapon; Horde Defence is to be built, with harvesting kept (the user is unsure about the rest
of the income and will settle the remaining points later) and a cap of 100 levels; the image runs depend on
the Gemini quota and wait for its reset.

Landed with commit b589a905, version 0.2.5 (built, deployed, not checked in play; notes `b65` to `b70`):
super weapon kill credit (`game_modes_crates.md`) and the first playable Horde Defence (`horde_defence.md`,
`HORDE.INI`): 1 to 4 players on one team, 100 levels, spawn segments with a warning, living cap, wall and
stuck handling, veterancy, harvesting with vehicles limited to harvesters, wave pay 300 + 30 x level, tech
steps every 5 levels, Send Now. Left out of this version: boss levels, engineer, tunnel, drop pod and
creature waves, horde dropships for bases no edge reaches, records and achievements, computer allies'
defence logic, a lobby row for the level cap, and the timing run for the living cap (needs the user's
approval). Orchestrator defaults the user has not confirmed: the flattened count curve (8 + 3L + L^2/50),
kill bounty 0%, no starting credit cap. The image run retried at 23:26Z failed on the quota again; it now
retries at 02:30Z and then every four hours.

Decided by the user on 2026-11-16 (after commit b589a905): for island and bridge maps in Horde Defence,
"restrict island maps and bridge maps or work out swim logic or work out an orchestrator that pics
appropriate units for the limitations" (the orchestrator built the third); the mode needs its own HUD
items; the prop hunt idea "is really where's Waldo" (noted in `_triage/ideas-asymmetric-modes.md`, no build
asked).

Landed with commit 0f9cf533, version 0.2.6 (built, deployed, not checked in play; notes `b71` to `b73`):
the Horde delivery director (foot over standing bridges; dropships and flying infantry for bases no foot
route reaches; a blown bridge switches a base to air at the next level) and the Horde HUD (level bar, tag
row, banners, team row, edge arrows, kills, score rows). Save stamps 0x000222 and 0x000223. Known gaps: no
map arrow on a drop zone (radar ping and revealed ground only); edge arrows can overlap the announcer
caption; the dropship's strength and the living cap are untested guesses.

2026-11-17 to 2026-11-19: the weekly agent limit stopped all lanes on 2026-11-17 (reset 2026-11-19 22:00Z).
Interrupted then and restarted on 2026-11-19: the review of vehicle commandeering (b78), the Abandoned War
Factory build (spec `_triage/spec-abandoned-war-factory.md`; the rocket launcher is named "MLRS"), and the sweep
for abandoned assets (`assets/abandoned`). Built and reviewed but not yet committed: the main menu duel (b79).

The user tested build 0.2.6 and sent about a hundred items on 2026-11-19. They are recorded word for word, with
ids by area, in `_triage/intake-2026-11-19.md` (attachments in the folder of the same name). Directives in it:
finish the queued work first, then the list, delegated to agents; the infantry sprite pilot is parked and image
runs are cameos only until the user asks; cameo items wait for the image quota on 2026-11-21 except
preparation; the conceptual game modes may be built as prototypes. Order of work on the list: bugs, then
feedback and medium features, then large features, then new modes.

Landed with commit 1a8954eb, version 0.2.7 (built, deployed, not checked in play; notes `b74` to `b79`):
the Abandoned War Factory with eight First Tiberium War vehicles (`abandoned_war_factory.md`; placeholder
cameos), commandeering of civilian vehicles (`unit_behaviour.md`), the main menu duel and the logo without
its waveform (`menu_duel.md`). The sweep for abandoned assets is done: `abandoned_assets.md`,
`assets/abandoned` (21 abandoned vehicle models, nothing installed).

Papers written on 2026-11-19 for the list: `_triage/t19-status-checks.md` (answers to the check-ins),
`_triage/concept-daylight-weather.md`, `_triage/plan-frontline-mode.md`, `_triage/proposals-qol-2026-11-19.md`,
`_triage/plan-sprite-animation-smoothing.md`, `_triage/plan-voxel-animation.md`,
`_triage/t19-idle-animation-range.md`, `_triage/t19-cameos.md`. The user's answers the same day: the
daylight concept is accepted with the alternative for its first decision (shadows lengthen along the painted
sun direction at dawn and dusk); the recoloured Nod Light Infantry cameo is a stopgap until a generated
cameo of the Nod model from Cybergooch's site exists; the quality-of-life proposals look good; the Frontline
plan is on hold ("I don't think we're on the same page"); the transformation check-in is dropped; planning
help may be taken from Gemini in the browser once the user has signed in there.

Landed with commit 1c92f4f3, version 0.2.8 (built, deployed, not checked in play; notes `i19-<lane>.md` and
`g11-fire-on-move.md`): the bug pass on the list (support powers leave the map, area targeting P12, Tiberium
seeding, sidebar tabs, tower upgrade queue, stopgap Nod cameos, unit behaviour, audio, HUD, menus and Discord,
map and light rendering) and vehicle fire on the move. Open from it: units flickering at the map edge (R4) and
the dimmed band past the top and left edges (R5) wait for log lines from a play session; the Air Raid and the
drops draw no area ring yet (the ring should read `SuperWeaponTypeClass::Area_Radius()`). Waiting for the user:
Tick Tank turret, Field Artillery stopping to fire, infantry pause-to-fire, and whether the new gun sounds
should stay out of Classic and CnCNet.

Art queue after the cameo set (user, 2026-11-20: "Sure add to queue"): wall and sandbag art for slopes and cliff
angles ("I would want the walls/bags to match up to cliff angles ideally"); the eight placeholder cameos of the
Abandoned War Factory; the generated Nod Light Infantry cameo. Also asked 2026-11-20: "Can we explore
remodeling the voxels as well?" (study in `_triage/study-voxel-remodel.md`).

Landed in versions 0.2.16 to 0.2.18 (commits cc1c816c, 3652ed66, 25fe5a7e; all built, not run; notes
`s20-tacitus`, `t21-light`, `t21-powers`, `u21-walls-excavator`, `v21-lightposts`, `w21-light`, `w21-scan`,
`x21-offmap-shroud`; entries in `changes_from_opents.md`):
- Done: the Tacitus Fragments prototype (save stamp 0x000230); the GDI Radar Scan; the Radar Scan reveals
  terrain (unexplored and high ground too) at 150 credits; wall plan line-of-five pricing and wall plan
  fixes; the excavator is no longer buildable; the lamp light cap and the structure lamp rework (steady,
  softer, one result per building); buildable light posts that go dark without power; weather clipped
  off the map edge; no rival ready announcements and a Support Dropship shielded while landed.

Landed after 0.2.18, built as 0.2.19, not run (entries in `changes_from_opents.md`):
- Done: unit headlight placement (lane `y21`; Titan pair of lamps on the torso turning with the turret, Wolverine light
  at the head, `HeadlightOffset` and `HeadlightOnTurret` for modders); high bridge decks no longer drop out of frames
  drawn between ticks (commit 8b804312, `z21-bridge-flicker-diagnosis.md`); the gamedirs test links `profile.cpp`
  (47 of 47).
- Done, lane `a22-voices`: Nod voices on the shared units and deploy orders answered (click, key, HUD button).
- Done, lane `a22-lights`: Construction Yard roof lights on snow; map-placed light posts stay lit in low power.
- Done, lane `a22-edge`: enemy and neutral units at the map edge stay drawn (shroud gate).
- Done, lane `a22-idle`: livelier vehicle idles, infantry weight shift and glance.
- Done, lane `a22-sound-picks`: side labels in the sound tool, per-side picks, the light infantry voice picks.
- Left out, voices: whether factory roll-out lines read well as deploy answers (needs listening); a rebuild of
  `CHATTER.INI` by `chatter_voice_rules.py` puts back `Nod_Engineer_Veh` in `Nod_Repair` and the old E1 lists; a
  hijacked Nod-only vehicle keeps its Nod voice; a Nod bombing run is silent.
- Left out, lights: the 1 px GACNST_A and GACNST_B pulses still give no light (a play log decides whether the
  user's "looping Beacon" is one of them); temperate GTCNST_A art is not in the extracted set.
- Left out, edge: whether the player's own and allied units clip is not settled (they never took the shroud gate;
  the next log shows `shroud_gate=0 kept_by_edge_rule=0` under `drawn` if so).
- Left out, idle: AN1 is part answered. Missing: nearest-view-centre assignment, dust, tyre-mark and headlight
  accents, breathing bob, cyborg servo twitch, facing a chatter partner; infantry on a bridge deck probably get no
  motion; the option is still labelled "Vehicle idle animations"; two character lanes may be too busy.
- Left out, sound picks: `Nod_Stealth` and `TW_Nod_Fanatic` are in no profile; the Nod half changes nothing in play
  while the Nod house reads as GDI; HARV, GEXC and HVR picks held; E1 is not marked done in the tool; WAV drops on a
  two-sided unit still make one profile for both sides.
- Still to check in play: a fog-of-war game for the bridge fix, and a rare blink at game speed 0.

Landed in version 0.2.20 (engine commit fd5212fd; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.20, not run"):
- Done, lane `c22-garrison-colour` (replaces `b22-garrison-accent`): garrisoned structures keep natural sandbags in a
  closed ring, house-coloured window barricades, a roof-only house-colour accent on nine building types, and door and
  thunk sounds for taking, joining and leaving. Left out: roof rows for the other garrisonable types and most damaged
  frames, the CITY17 dome and CITY16 roof boxes; the sounds are unheard (audition them in the Assign sounds tool).
- Done, lane `c22-fiend`: the Fiend's GPU shard streak starts at its spines by facing. Left out: the streak is a straight
  line while the real shard arcs; the real shard still leaves from the stock launch point (moving it changes the simulation).
- Done, lane `c22-ion-audio`: ion storm radio filter on unit voices, chatter, EVA and music, with the crackle dying away
  along a line and civilians and buildings kept clean. Left out: a strike during a line already decoded is not heard on
  it; static level on loud music, the warble and the garble need listening; idle chatter between soldiers is treated as radio.
- Done, lane `d22-light-glitches`: lamp dots stay in place, light posts light from their two lamp panels, bibs and
  similar sprites are lit as ground, and the tower beam on walls is capped. Left out: panel places are hand-read from
  the art, not scanned; headlight pools on walls are unchanged; nothing seen in play.
- Done, lane `e22-sidebar-silo`: the light post is on the defence tab and Nod gets a recolour-stopgap silo cameo. Left
  out: the generated Nod silo cameo (job `r7_s_NSILICON`) is not run.
- Done, lane `e22-side-edges`: the view and the shroud fade end at the original left and right limits. Left out: apron
  tiles are still drawn a little further past the sides than the shorter fade needs.
- Done, lane `e22-ion-look`: Tiberium-charged ion storm look (green lightning, cast, veins, glowing Tiberium), also on
  the weather cycle's ion system; thunderstorms unchanged. Left out: the Tiberium glow favours the top rows of a large
  field; the old violet cloud is not drawn at a full ion storm.
- Done, lane `g22-rmg-tech`: the Tiberium Spike is in the Definitive rule chain and the generator places it (beside a
  field, else in the open), so all eight tech types can be generated. Left out: no weights list (each role has an equal
  chance); how often the spike sits beside a field and whether its cleared ring notches the field need a look.
- Done, lane `g22-hover-orca` (save stamp 0x000231): the Hover MLRS rests only when idle; the Orca Transport has no rotors.
  Left out: shots that miss a settled unit do not lift it; blades modelled into the Orca Transport voxel, if any, would
  need the Harpy's strip treatment.
- Lane `g22-scan`: no fault found in the Radar Scan reveal; only debug log lines were added (no player-facing change).
  Still open: see the backlog.

Landed in version 0.2.21 (engine commit c4b0abb7; deployed, built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.21, not run"):
- Done, lane `h22-voxel-supersample`: "Smooth vehicles" (voxel images drawn at 2x and averaged, Video option, default on).
- Done, lane `h22-dots`: still reflections on wet ground (no crawling dots or sliding shimmer).
- Done, lane `h22-turbines`: Carryall and Orca Transport are four-turbine craft with no rotors and four small jets.
- Done, lanes `h22-voice-engine` and `h22-voice-audio`: 49 more EVA and CABAL announcer lines (Definitive only).

Landed in version 0.2.22 (engine commit a95c5904; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.22, not run"; save stamp 0x000232, event 49):
- Done, lane `j22-walls`: wall planning rebuilt on the stock placement (drag a run, Ctrl+drag a box, Ctrl+click a ring; stock purchase pace and price; plan shown on the wall's cameo with hold and cancel by right click). Left out: a drag may queue cells under the shroud (stock refuses a shrouded click); two fast right clicks on the cameo can send hold twice (`_triage/done/j22-walls.md`).
- Done, lane `j22-allied-walls`: own and allied walls no longer block ground sight, and units never path through, crush or attack them on their own (Definitive).
- Done, lane `j22-pavement`: pavement levels its footprint and paints a rectangle in one order (`PAVE_PLAN`), 10 credits a levelled cell; the excavator is removed with its levelling keys. Left out: a flat cell under a tree is paved as it is for a stock pad.
- Done, lane `j22-zoom`: smooth camera zoom 1x to 4x for observers and, in Definitive, for players (start at 1.5x on a 2160-pixel frame, "Camera zoom" and "Starting zoom" options, nearby sound a little closer).
- Done, lane `j22-garrison`: sandbag rings follow the habitable building on CA0002, ABAN02, ABAN03, CITY15 and CA0010; every garrisonable type has a roof colour in both theatres.

Landed in version 0.2.23 (engine commit f204431d; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.23, not run"; no new event or save value):
- Done, lane `l22-wall-rise`: new walls rise out of the ground (shake, dust, rumble, one slam) and a wall plan goes up as a wave, one section every three game frames, a line charged when its first section goes up; the cameo clock sweeps once over the plan; two quick right clicks on the cameo hold then cancel (the j22 double hold is fixed); a wall drag scrolls at the screen edge (`_triage/done/l22-wall-rise.md`).
- Done, lane `l22-radar`: the GDI and Nod radar dishes cross-fade between art frames (GPU world view, Modern HD look; Video row "Smooth radar dishes"); the 0.2.8 smoothing that never ran is replaced (`_triage/done/l22-radar.md`).
- Done, lane `l22-excavator`: the excavator's four model files, credit line and announcer line are removed (backup in `graphics/_retired/excavator`); an old save loads with its excavators removed (`_triage/done/l22-excavator.md`).

Landed in version 0.2.24 (engine commit 3aff80b0; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.24, not run"; no new event or save value):
- Done, lane `n22-cy-pad`: the Construction Yard's concrete pad is drawn and lit as ground (GPU world view).
- Done, lane `n22-tint`: lamp tint on objects in steps of 5 percent per channel instead of 25, with a bounded converter cache that reuses the closest tint when full.
- Done, lane `n22-zoom-perf`: zooming no longer costs speed (only interface pixels over the magnified area are lifted; joined, hashed uploads).
- Done, lane `n22-pave-under`: pavement goes under the player's own structures without levelling or moving them.
- Done, lane `n22-capture`: enemy captures of neutral tech structures are no longer announced.

Landed in version 0.2.25 (engine commit d662fde0; built, not run; no new event or save value):
- Done, lane `p22-walls`: a rising wall no longer plays the burrowing sound (a quiet gate grind instead) and walls, gates and fence posts no longer extend the build area.
- Done, lane `q22-pop`: the credit tick no longer pops (8 ms silent lead-in on short 2D sounds) and ticks at an even pace.
- Done, hotfix: `MapClass::Is_Valid` treats a cell outside the cell array as not real; the heat haze over sand crashed on a cell above the top map edge.

Landed in version 0.2.26 (engine commit da12232f; built, not run; no new event or save value):
- Done, lane `r22-clouds`: gas clouds draw as one rolling cloud field (GPU world view, Modern HD).
- Done, lane `r22-civ-light`: every civilian paint takes the light; civilian cars take the night floor.
- Done, lane `r22-speed`: the game speed is steady across the zoom (Fastest paced at 140 ticks a second; other speeds keep their stock rate).
- Done, lane `r22-tib-fill`: refinery and silo pips and silo crystals show the Tiberium mix.
- Done, lane `r22-rifle-audio`: massed small arms are heard shot for shot; long one-shots are ranked by their own length.
- Done, lane `r22-eva-raw`: the 112 synthetic EVA lines are delivered raw like CABAL's (backup in `Speech\EVA_backup_2026-11-20_before_raw`). Nobody has listened yet.

Landed in version 0.2.27 (engine commit 44efc103; built, not run; no new event or save value):
- Done, lane `s22-harvester`: harvesters queue around structures and skip a refinery they cannot reach.
- Done, lane `s22-emp-dish`: structures stunned by an EM pulse or switched off hold their powered animations (Definitive).
- Done, lane `s22-tracks`: track marks run on each vehicle's own measured gauge.

Landed in version 0.2.28 (engine commit 429f3297; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.28, not run"; no new event or save value):
- Done, lane `u22-zoom-popup`: a dialog over the zoomed view is shown once, sharp, at native size over the held zoomed battlefield; mid-mission movies, end text, the visual-mode banner and classic captions are not magnified.
- Done, lane `u22-cursor`: the vector pointers have their own "HD cursor" option (`[Video] VectorCursor`, default on); a stored Classic Cursor size reads as Auto.
- Done, lane `u22-ion-storm`: cycle ion storms ground aircraft, take down radar and threat sensors and hold three support powers; EVA and CABAL announce the break and the all-clear; a rally point is confirmed by voice. The weather cycle part is superseded in 0.2.30.

Landed in version 0.2.29 (engine commit 1af1b948; built, not run; entries in `changes_from_opents.md`, tagged "Built 0.2.29, not run"; no new event or save value):
- Done, lane `v22-light-tower`: the Light Tower's pool lights whole buildings by their own body (roof, walls, pad, animations), buildings down the screen included, with shorter pool shadows; a building's own lamp light covers its whole body; light posts unchanged.

In progress:
- Infantry sprite sets built from the redesigned light infantry plus each unit's cameo art: the
  pipeline is built and checked (`tools/graphics/infantry_sheet`, `INVENTORY.md` there: 29 types on
  23 sprite files, 72 generated sheets for all of them). PARKED by the user on 2026-11-19 ("the focus
  needs to be on cameos until asked"): part 1 of the Medic and the Nod Rocket Infantry exists with proofs
  in `tools/graphics/infantry_sheet/proofs`; no further image calls or agent time until the user asks.
  Nothing is installed and the redesigned light infantry stays parked.
- HD cameo set: 34 installed in `C:\Westwood\SUN\Cameos`; 10 more generated and waiting for
  approval, the Disc Thrower being retried, 52 to go. The image agent now only generates from
  prepared jobs (`graphics/_cameo_study/hd/full/_jobs`); Claude agents prepare, cut and check. Batches are generated in `graphics/_cameo_study/hd/full` as the image quota
  allows, each shown as a proof sheet before any install.

Requested, not started:
- Terrain and flora 4K plan: awaiting the user's decisions (`_triage/plan-terrain-flora-4k.md`); no work starts until they are given.
- Radar scan reveal for GDI: still unexplained. The path was traced twice and no fault found; waiting for a play log (fire one GDI
  Radar Scan into shroud and send the log; the first missing line of `armed for targeting`, `Adding event SPECIAL_PLACE`,
  `Radar scan: ... newly mapped n` names the failing step; `_triage/done/g22-scan.md`).
- Garrison roofs, weakest designs: CITY04 and CITY05 (tall towers, only the top block's edge shows), CITY06 and ABAN03 (caps on ragged silhouettes), CITY12 (rim slightly low at the front); caps read thin on snowy roofs (`_triage/done/j22-garrison.md`).
- Garrison barricades on CA0002 still stand on the courtyard walls in front of the ring; they are the shot origins, so moving them changes the simulation (`_triage/done/j22-garrison.md`).
- Key scrolling under zoom moves a fixed number of map pixels, so the picture scrolls twice as fast on screen at 2x (`_triage/done/j22-zoom.md`).
- Other stepping building animations could take the radar dish's cross-fade (sensor array, barracks, pyramid and others; `_triage/k22-radar-smooth.md` section 3).
- The dead `xObject` tests in the other building-animation effects (`anim.cpp` cloak, dark lights, dome, glow; `shaderfx.cpp`) never run and need the same fix as the dish (`_triage/done/l22-radar.md`).
- An excavator held in limbo (in a factory or a carrier) in a save from 0.2.21 or older is not removed on load; it would appear invisible but harmless (`_triage/done/l22-excavator.md`).
- `BuildingClass::Mark` has a second wall conversion that is not hooked for the rise (`_triage/done/l22-wall-rise.md`).
- Wall cameo clock: `_CameoPeak` is reset only when the cameo is drawn with no unpaid job, so a plan that ends with the cameo scrolled out of view can start the next clock part full; a stock click that renews a damaged wall plays no slam (`_triage/done/l22-wall-rise.md`).
- Wall and pavement cursor labels, and other marks drawn in the view, are magnified with the zoomed view (`_triage/done/j22-zoom.md`).
- A mouse wheel turn over a HUD panel inside the battlefield area zooms instead of scrolling the panel (`_triage/done/j22-zoom.md`).
- The pavement hint and the queued-walls hint draw at the same spot; both show only when walls are queued while a pad is carried (`_triage/done/j22-pavement.md`).
- A computer house sealed in by its own walls can no longer shoot its way out under Definitive (`_triage/done/j22-allied-walls.md`).
- Turreted military vehicles still get no night floor: `Unit_Draw_Voxel` passes the raw brightness to `Unit_Blit_Voxel` for turreted voxels (`unit.cpp`), so tanks sit brighter than the civilian cars and APCs beside them at night (`_triage/done/r22-civ-light.md`).
- The light pass gives building bodies the object lamp headroom that assumes the night floor, but buildings are drawn without the floor (`_triage/done/n22-cy-pad.md`).
- The Construction Yard pad: the build-up frames of structures with a bib paint the pad as body, and CAARMR's compound ground is not covered (`_triage/done/n22-cy-pad.md`).
- The Classic look follows the lamp tint, and the narrower neutral window shows faint tints that used to round away; decide whether Classic should stay untinted (`_triage/done/n22-tint.md`).
- Zoom interface lift: an interface pixel with exactly the colour of the battlefield under it is not lifted, each upload band is cleared, filled and hashed every zoomed frame, and the resize hitch is left as designed (`_triage/done/n22-zoom-perf.md`).
- Pavement under structures: allied structures are not paved under, no `BUILDTIP.INI` clause explains it and no `manual/changes` record was added; computer players still skip structure cells (`_triage/done/n22-pave-under.md`).
- Capture announcements: the forward declarations in `announcewatch.h` are unused; no test covers speech (`_triage/done/n22-capture.md`).
- Wall rise sound: the stock `GATEUP1` sample was never heard or extracted, and a single clicked section rises in under a second so the grind may outlast it; swap with `[WorldSwap] GATEUP1@WallRise` if it is wrong. A Definitive replay from before 0.2.25 with wall plans beyond the base can go out of step (`_triage/done/p22-walls.md`).
- Credit tick pace: at 60 frames a second the spacing is 20 ms plus up to one draw time, the mixer starts voices on 10 ms passes, a stolen handle is still cut (about 1.7 ms), and the glide was measured on a virtual output only; needs a listening test (`_triage/done/q22-pop.md`).
- Gas clouds: the render clock wraps at 10000 s and the sim-wind carry at 4096 px (a one-frame jump); a cloud out of view for 45 frames gets a new field point; stock gas stands or wanders, so the pattern flows through a still cloud; the look values and the cost with a screen full of gas need play (`_triage/done/r22-clouds.md`).
- Steady pace: the in-tick draw still happens on every on-time tick (130 to 140 frames a second at a cheap zoom), the `framems` BENCH field now measures time between drawn ticks, and a heavy 1x skirmish at Faster should log 128-tick windows of about 2.05 s (`_triage/done/r22-speed.md`).
- Tiberium mix: fogged enemy silos may be drawn without the blue remap; three looks only, no smooth blend; every slot other than the first reads as blue; shown under Classic and CnCNet too (`_triage/done/r22-tib-fill.md`).
- Massed rifle fire: no per-weapon `[WorldSounds]` entries, the installed `SPATIAL.INI` comment lines are not regenerated, and how a squad sounds, the louder group level and explosions in large fights need listening (`_triage/done/r22-rifle-audio.md`).
- Raw EVA lines: nobody has listened; two lines are read back as "text" for "tech"; `pass2_build.py --voice EVA` and `pass2_assemble.py` must not be run for EVA while raw is wanted; the two owner-made clips never had the chain (`_triage/done/r22-eva-raw.md`).
- Harvester queue: no "Refinery blocked" message when a refinery is boxed in (placement is unchanged); buildings more than 25 cells away are not surveyed; height steps within a zone are not checked; footprints wider than 8 cells are not planned; the waiting radius (24 steps) is a constant, not a rules key; the weeder's footprint is unchecked against its art; a harvester with no fit cell within 24 steps stays where it is (`_triage/done/s22-harvester.md`, `_triage/done/y22-harvest.md`).
- EMP hold: an animation begun fresh while a structure is held (a plug added to a stunned Upgrade Center, a factory's production animation) still runs; a damage swap during the hold restarts a smooth dish's coast; a firestorm section keeps its idle sparkle frozen; `AnimActive` factory body animations are not held (`_triage/done/s22-emp-dish.md`).
- Track marks: no rules or art key to override a measured gauge; turrets and later frames are not measured; marks lie flat on slopes; the CPU path can blend a pixel twice where two lines meet; a fast vehicle leaves gaps between snow dabs; walker footfalls are unchanged; REPAIR, JEEP and M_EMP were not measured offline (`_triage/done/s22-tracks.md`).
- Heat haze: the crash fix is in `MapClass::Is_Valid` only; the heat haze caller that asked about a cell above the top map edge was not changed.
- Light Tower cap flares are hidden by the tower's own depth, as on every tall lamp; showing them changes every high lamp on every building (`_triage/done/v22-light-tower.md`).
- Animations that hang outside a building's body (radar dishes, the barracks flag) are lit as the ground behind them; it needs a material-pass change in the sprite shader (`_triage/done/v22-light-tower.md`).
- The overlay cut-out for dialogs has never covered owner-draw dialogs at 1x, because they are child windows; only a zoomed view collects them (`_triage/done/u22-zoom-popup.md`).
- The rally line has a 10-second repeat delay, so a second rally click within 10 seconds of the first is silent (`_triage/done/u22-ion-storm.md`).
- Radar Scan with a fixed duration under fog of war: today the revealed area fogs over at the next fog
  regrowth pass (`_triage/done/w21-scan.md`; needs a saved scan record, so a new save stamp).
- Optional quarter-resolution structure lightmap, left out of the lamp rework (`_triage/done/w21-light.md`).
- Construction Yard roof chase lamps are not detected as lamps; needs a lamp log from play before any fix
  (`_triage/done/w21-light.md`).
- A page on the main menu that shows `changes_from_opents.md`.
- Computer player, later stage (`_triage/done/b54-ai-code-review.md` lists it): saved vision memory
  and its CRC (item 13), teams that gather and regroup as armies (15), the rest of learning (12),
  an answer to an engineer or spy (16), `Check_Enemy_Owns` and the threat ranking (8), the rest of
  the decision log (2), mixed armies (17), the slower trigger finger (18), a second structure lane
  (19), mode AI by level (20), defence that follows the enemy (21) and a fourth level (25).
- Vehicle idle animations: sound accents, and a lift for sprite walkers without a turret.
- Environment sound: swamp tiles and the theatres' second set of waterfall tiles.
- Replay system for observer use: `_triage/plan-replay-system.md`; milestone 1 makes playback
  deterministic. The recording file is unsafe to play back today (`_triage/plan-accessibility.md`
  section 9).
- Fixed simulation rate decoupled from render, and the "do now" items of `performance_review.md`
  (logging gaps, Earth view worker threads, placeholder frame graph).
- Orbital Drop milestone 2 remainder (full bay screen, veteran purchases, saved presets) and
  milestone 3: `dropship_mode.md`.
- Accessibility milestone 2: colour-blind palettes, interface scale, sticky modifier keys,
  per-player chat mute, photosensitivity scan.
- Rescaled 2x vehicle models are prepared (`graphics/voxel_remodel/rescale_2x`) but need a density-sized 2x splat, an unfattened outline, and the VoxelCenter, MaxSize and rotor-detection fixes before any trial (`_triage/done/h22-voxel-rescale.md`).
- Tiberium Spike retake at true proportions: waits for image generation and the user's size choice (`_triage/done/h22-spike.md`).
- The Orca Fighter's jet hubs (72 leptons to each side) do not match its model's fans (about 41 to each side, 20 to 80 behind the centre) (`_triage/done/h22-turbines.md`).
- The 66 older announcer lines have no ruleset test (the 49 of 0.2.21 do); they play under Classic and CnCNet too (`announcer_lines.md`).
- Announcer retakes: 16 lines whose pauses are still short, and shorter text for the two
  capital-siege lines.
- Light infantry sprite review. The custom sprites are parked in `C:\Westwood\SUN\_parked\e1_custom`;
  the game uses the stock ones.
- Support powers: announcements when a power is ready, and approved sidebar icons in place of the
  borrowed ones (`_triage/plan-support-powers.md`). The rules went live on 2026-11-16; the raid
  damage, the seed bomb and the Subterranean APC's exit are not yet checked in play.
- Manual upkeep: `manual/tools/manage.py update` and `check` (the INI key list is several hundred
  keys behind, from many lanes); `definitive_credits.md` still lists items the user has answered.

Decisions waiting on the user:
1. Fixed 60 ticks per second for skirmish and campaign, and approval of the benchmark batch in
   `performance_review.md` section 3. No benchmark may be run until then.
2. Replay plan: start milestone 1, and the six defaults in its section 7.
3. Sidebar cameos are 2x at 4K with three columns: keep, or widen the sidebar.
4. Mission-select place names that disagree with the highlighted region (Lubbock, Safford,
   Las Vegas, Aalborg, Schleswig): trust the name or the original screen.
5. Correct three wrong profile records written by an older build (two watched matches counted as
   wins, one skirmish win counted as a loss).
6. Rebake building-animation material maps from the right palette (changes approved maps).
7. Threat Rating Node: a Nod equivalent, its own art, tech level 10, whether a spy leaves a dead
   node on the building, and the selling rule.
8. Tick Tank and Cyborg Reaper firing while reversing.
9. Limpet mine balance, Vulcan tower rounding, the chatter volume bus (Effects, or "EVA and
    units"), original attack timing on five campaign missions, aircraft sight radius, and trimming
    long HUD tips.
10. `manual/data/releases.yaml` marks 0.2.0 and 0.2.1 released on 2026-11-16 although nothing was
    tagged or published; the version moved twice because the simulation changed and older builds
    must not join a match. Accept, or restructure the release list.
11. Megawealth: the War Factory and Radar no longer need a refinery there, under every ruleset
    (the mode was unplayable without it). Keep, or limit to Definitive.
12. Computer fixes in the campaign: on 6 of the 57 maps a map-made team of a type that an AI trigger
    also uses can be treated as one of the computer's own. Accept, or add a saved per-team field.
13. Tiberium Wars voices: five may be women by measured pitch (GDI rifleman, the Pitbull voice on
    the GDI mechs and hover units, Nod attack cycle, buggy and rocket soldier), and the GDI APC
    voice is dull. Listen on `audio_library/renegade/chatter/audition_chatter.html`; keep, drop or
    reassign.
14. Disc Arena: dropships keep 200 strength and can die to splash with the squad aboard (the squad returns
    at the next drop); in-match alliances are off; no points column on the Tab score card. Prone order: a
    held soldier keeps the stock prone damage reduction for two thirds speed, a balance question.
15. Spy: intelligence is kept per player, not per side, in every ruleset (local display only); the spy
    appears in late Nod missions with a Tech Center; a building captured by a third house keeps the spy's
    access; a radar blackout does nothing to a computer. (The excavator item is closed: the excavator is
    removed and pavement levels per cell, so one Tiberium, tree or rock cell refuses only itself;
    `pavement.md`.)
16. Sole Survivor crates: super weapon kills are credited to nobody (stock behaviour), so they do not count
    toward a kill limit or a timed score; crediting them needs a lane. The lobby's Super Weapons setting
    does not switch the crates off. Time limit: captures score their full cost; in Orbital Drop the bay
    time counts toward the limit. Prone detection: map-wide hunts are not limited. LAN lobby: by layout
    arithmetic the rules panel may not draw its last row (Support powers); look on screen.
17. Older and still open: Armory and Civilian Array on snow maps with temperate art; mech bay
    tooltip text; no-selling of tech structures in the Classic and CnCNet rulesets; licence texts
    for Renegade and Red Alert 2 assets in the install folder; the taunt icon; Orbital Drop drawer
    behaviour.
