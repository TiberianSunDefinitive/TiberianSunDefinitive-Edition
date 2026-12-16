
## Battle colours

Tour battles use the campaign side colours instead of the skirmish colour (SUN.INI `[MultiPlayer] Color` and the last pick are ignored). `WDT_Prepare_Skirmish` sets the player's lobby colour to 0 (gold, GDI) or 1 (dark red, Nod). After `Assign_Houses` in scenario.cpp, when `Session.IsWDT` is set, each seated house gets the scheme of its side: GDI `Gold`, Nod `DarkRed` (rules.ini `[GDI] Color=Gold`, `[Nod] Color=DarkRed`). The second house of a side (the 2v2 partner, the second enemy) takes `LightGold` or `Red`. The scheme and radar colour are set from the seat order, so the result is the same on every run. Radar, sidebar accents and the score screen read the house scheme. The strategic map keeps its UI palette (amber E8A33D, red E0403A), the same hues in the interface palette.

## Battlefield previews

Every territory's battle map comes from the random map generator: `WDTRULES.INI` gives all 60 territories a fixed `Seed=` and generator settings, the original Westwood code also generated the tour battle from a seed (`RandomMapGen.SeedData.Fixup_WDT_Settings()` after the territory pick), and `WDT.MIX` holds no map files (its only text entries are `WDTMAP.INI` and `WDTCHOICE.INI`; the rest are click-map PCX, territory SHP overlays, logos and VQA movies). So every territory's preview can be made ahead of time; there are no fixed maps.

When the tour screen opens, it works out each territory's cache file, `Cache\Previews\WDT_<territory>_<seed>_<digest>_r<generator revision>_v<renderer version>.pvw`. The digest is `CalcRandomMapDigest` over the territory's generator settings, built by the same `Fixup_WDT_Settings` and `Fixup_Settings` calls the deploy uses. Territories without a current file are generated one at a time between frames while the screen is open: the territory under the cursor or selected first, then the other contested ones, then the rest. Nothing is generated while the side picker is up, since it shows no preview. A file is only written once; changing a territory's settings or seed in `WDTRULES.INI`, raising `RMG_OUTPUT_REVISION` (mapgen.h, also used for `rmcache`) or the preview renderer's cache version gives a new name, and older files of that territory are deleted when the new one is written. A territory with `Seed=0` (rolled at deploy) shows "NO SET BATTLEFIELD".

During each map the screen keeps drawing: the footer reads "PREPARING BATTLEFIELD PREVIEWS, n LEFT, ESC TO STOP", and the info panel shows a progress bar if it is showing that territory. Input is read between two maps. Esc while previews remain stops them for this visit; a second Esc leaves. Leaving also stops them; the next visit carries on with what is missing.

The info panel shows the inspected territory's preview below its rule pills, in the skirmish picker's style (viewfinder corners, full-colour picture, numbered start markers). The territory list now shows four rows and scrolls, to make room; the per-continent subtotals close up to two short lines beneath the preview, or are left out when the panel is too short.

Generating from the menu: the side roster is loaded first when it is not (`Render_Random_Map_Preview`), the continent's tour rules and the session's WDT territory are swapped in only for the call and then put back (`WDTTerritoryScope` in worlddom.cpp), `RandomMapGen.SeedData` is restored afterwards, the ruleset is set to Definitive for the generation (as a tour battle is) and restored, and `RandMap.img`, `RandMap.img.pv4` and `rmcache` are not touched, so a later skirmish and the deploy are unaffected. The deployed battle is generated from the same settings, so it is the map the preview shows. Limits: `[General] TechStructureSpacing=` in rules and other rules data that the generator reads are not part of the key; a change there keeps the old pictures until a revision bump.

## Launch voices

The original tour spoke as its map opened (`wdtsel.cpp` `Selection::Start` and `Do_Target_Selection` queued them through `Voices::Queue`): the side's `Startup` line from `WDTMAP.INI [VoiceOvers]` (`GDIStartup` for EVA, `NODStartup` for CABAL), then one `Status` line by how much of the map the side holds: `StatusLose` at or under `LosingThreshold`, `StatusWin` at or over `WinningThreshold`, `StatusDraw` between, with the matching `...Emphasis` line added past `MegaLosingThreshold` or `MegaWinningThreshold`. The v2 tour screen plays the same: once on opening when a side is already chosen, or right after the side is picked. Each line is a random pick from its list (presentation only, from the tick count), the file is `00-W<n>.v00` (GDI) or `01-W<n>.v01` (Nod) in `WDTVOX.MIX`, and the lines play one after another at the voice volume, 0.7 s after the screen opens and 0.4 s apart. The thresholds count one continent of 30 territories, so they are scaled by the number of theatres (three since 26.12.13, 90 territories). `WDT.MIX` and `WDTVOX.MIX` are opened for the screen's lifetime when they are not already registered. A battle-result line (`WDT_Take_Pending_Line`) takes precedence: the launch lines wait until it has finished. `DebugString` logs `WDT: launch voices queued: n (held m)` and any line not found.

## Drawing fixes (2026-11-19)

- The selected territory's name plate is drawn after every other marker, and is placed right of its marker, else left, above or below, taking the first spot that keeps clear of the other markers and their tags. Before, the next marker drew over the plate (`GREAT PLAINS` under `2 NA 14`).
- The latitude and longitude labels of the grid have a dark backing, so coastlines and borders no longer run through them. This applies to the campaign mission-select screen too, which shares the grid.
- The contested-territory list shows a scroll bar in its right margin when it holds more rows than it shows (four of eight in the report).


## Coast-fitted territories and the East Asia theatre (26.12.13)

The territory rings in `Shell\WDTMAP_V2.TXT` came from `tools/wdt/extract_wdt_map.py`, which fitted the original click maps to the Earth. That fit was off by a median 33 km (p80 79 km), and it stopped short of the coast in many places: the North American west coast ended 4 to 5 degrees inland. The screen draws the rings as they are, so the fault was in the data. `tools/wdt/snap_wdt_map.py` rebuilds the file on a 0.025 degree grid. It clips each territory to Natural Earth 1:10m land (lakes under 5000 km2 filled), grows the outer territories out to the coast where the open ocean lies beyond, gives every new cell to the nearest original territory, and simplifies the result as one coverage, so neighbours keep exactly shared borders (the screen fills even-odd and needs them). Run it with `TERRITORY_PYLIB` set as for `tools/territories`.

East Asia is the third theatre (`Asia` in the file, map id 3 in `WDTRULES.INI [Maps]`, slots 60 to 89). Its 30 territories are the Red Alert 2 Asian theatre named on the C&C wiki page "World Domination Tour", built from Natural Earth admin-1 provinces (the table `ASIA` in `snap_wdt_map.py`). `tools/wdt/gen_wdtrules.py` writes the `[Asia00]`..`[Asia29]` sections with seeds and neighbours from the shared borders and short sea links for the islands. A tour record with 60 owners still loads; East Asia starts unvisited. The provinces' winding borders do not match the stylised polygons of the other two theatres, so `snap_wdt_map.py` then straightens East Asia's inland borders (`angular()`, `--asia-angular off|half|full`, default full). Each border between two territories, or between a territory and land outside the theatre, is simplified once by Douglas-Peucker between the points where territories meet or a border reaches the coast; full (47 km) gives East Asia North America's median edge length relative to territory size. Coasts, islands, reticles and neighbours stay as they were.

## Territory voices and map sounds (26.12.13)

The original tour spoke when the pointer reached a territory (`wdtsel.cpp` `Selection::Select_Territory`): `TerritoryWin` for a territory the side holds, `TerritoryLose` for one the enemy holds, `TerritoryDraw` otherwise, and `TerritorySelect` when the pointer moved on, all from `WDTMAP.INI [VoiceOvers]` and `WDTVOX.MIX`. The v2 screen plays them again, half a second after the focus settles and only after the launch lines have finished. The focus is the territory under the pointer, else the selected one outside the overview. The screen also plays the original mission map sounds from `MAPSEL.INI` (`GDISFX`/`NODSFX`): `EnterRegion` when the focus changes, `TargetFlyIn` when a territory is chosen, `Overlay` when the side is chosen. `DebugString` logs `WDT: territory line <key> for <n>`, `WDT: voice <file> played` and `WDT: sound <name>`.

## Twelve theatres on the screen (wave 3300, 26.12.17)

The tour has 12 theatres of 30 territories (`WDT_THEATRES` in `code/wdttour.h`). The screen and the menu read the count, names and codes from that table. The layout is unchanged; only what no longer fit was changed.

- **Framing.** `Holo_Theatre` aims at the theatre's middle (`Theatre_Centre`): the mean latitude of its reticles, and the mean of their longitudes unwrapped round a circular reference (`WDT_Mean_Longitude`). The data cuts rings at +/-180, so the box from min/max longitude would span the whole world for Oceania (Fiji) and Russia (Chukotka). `Region_Centre`'s ring fallback and the flat map's `Frame_Selection` unwrap the same way. The aim of the first three theatres is unchanged. A theatre with no ring data is not on the globe, and the view stays where it was.
- **Keys.** F1 to F12 pick a theatre in table order (only as many as there are). Page Up and Page Down go to the previous and next theatre round the table. A theatre change scrolls the FRONT list to that theatre's first contested row. The footer hint reads "F1-F12".
- **Tally.** The theatre cards keep their look while all fit above the legend. When they do not (12 at 1080p), the theatre in view keeps the full card and the others are 80-unit cards (key, name, strip, no counts line). Cards run from 340 to 1532; the legend is at 1859.
- **W3N dispatch.** One front row per theatre while all fit. Otherwise the theatre in view comes first, then the next theatres round the table while they fit.
- **Texts.** The side cards read "across every theatre". The flat inspector's per-theatre totals are sized from the count, with the compact gap when they do not fit.
- **Main menu.** The tile is "THEATRES" (was "CONTINENTS"). The view chrome reads "12 THEATRES" and "30 TERRITORIES EACH" (it lists the names while there are three or fewer). The small world map marks each theatre at `MarkLat/MarkLon` from the table. Past three theatres, the marks are small (0.4) and labelled with the theatre code.
- **Previews.** The order is unchanged: the territory looked at, then the front, then the rest. "The rest" is now only the theatre in view (`Preview_Wanted`); a territory elsewhere is made when it is looked at. `Previews_Left` counts the same set. One preview takes about 0.7 to 1.1 s plus a 150 ms gap (wdtasia-2207 logs). Without the limit, a first visit would generate 360 maps, about 6 minutes. With it, a first visit generates the 48 front maps plus up to about 26 of the theatre in view, about 75 s. Files are cached on disk as before, one map at a time with input read between maps.
- **Rules parse.** `WDT_Tour_Read_For` and `WDT_Tour_Preview_Paths` used to parse `WDTRULES.INI` once per theatre: 12 parses each, 24 when the screen opens. A `WDTRuleFileBatch` now holds one parse for the whole read (worlddom.cpp).

Test hook: `[Benchmark] HoloShotSet=w3300` shoots the following:
- the menu's WDT row in GDI and Nod;
- the opening view;
- each theatre on its card, with the dome's hit-test of every reticle (`WDT: holo hit-test ...`);
- the last theatre's contested territory in GDI and Nod;
- the side choice.

It logs pass times and `HoloShot: the tour screen was built in n ms`. The flat `Shell_WDT_Shoot` also shoots and probes each theatre after the compiled three.

Cost, measured 2026-12-14 with isolated HoloShot runs at 1920x1080. "Base" is the installed 26.12.16 build with the shipped three theatres. "World data" is hand-made test data, not the staged data, which did not exist yet:
- a `WDTMAP_V2.TXT` of 2.3 MB: the shipped 90 territories plus stub geometry for the 9 new theatres;
- a grid `WDTRULES.INI` of 70 KB, giving 4 contested territories per theatre.

| | base, shipped | 12 theatres, world data, before the rules cache | 12 theatres, world data, with it | 12 theatres, shipped data |
|---|---|---|---|---|
| tour screen build | about 19 ms (log stamps) | 67.4 ms | 53.3 ms | 15.8 ms |
| rules parses at open | 3 x about 1 ms | 2 x 12 parses, about 12 ms each batch | 2 x 1 parse, about 2 ms | - |
| overview frame (still / page) | - | 1.18 / 5.41 ms | - | 1.35 / 6.09 ms |
| theatre view (Oceania, still / page) | - | 1.11 / 4.95 ms | - | 1.38 / 5.57 ms |
| scroll pass, r5 tour | 1.18 ms | 1.24 ms | 1.24 ms | - |
| dispatch page pass, r5 | 4.09 ms | 4.99 ms | 5.94 ms | - |
| menu pass | 1.77 / 1.80 ms | 1.80 / 1.83 ms | 2.23 / 1.90 ms | 2.08 / 2.04 ms |

Most of what is left of the open time is loading the map file (about 45 ms for 2.3 MB).

Measured again by part V (2026-12-15) on the staged data (`WDTMAP_V2.TXT` 2,335,808 bytes, 135,792 points; the
staged file came out at 2.3 MB, not the 4 MB budget), exe at 25a9f36b, isolated HoloShot `w3300` runs:

| | 1920x1080 | 3840x2160 |
|---|---|---|
| tour screen build | 61.5 ms | 53.5 ms |
| overview frame (still / page) | 1.31 / 5.83 ms | 4.18 / 17.96 ms |
| theatre view (Oceania, still / page) | 1.22 / 5.54 ms | 4.21 / 19.72 ms |
| menu pass (GDI / Nod) | 2.08 / 2.42 ms | 6.43 / 7.33 ms |

The base (26.12.16, three theatres) built the screen in about 19 ms; the difference is the map file, as with the
hand-made data. The dome's hit-test found every one of the 360 reticles at both sizes; the flat map's probes found
every reticle in view in all 312 probe lines. Test hook `HoloShotSet=w3300b` starts one tour battle (first contested
territory of the last theatre) and logs its seats and its challenge facts at frame 300 (`WDT_Challenge_Probe`). Pass times differ between runs by about 1 ms with no code change in between. "Still" is a frame with nothing moving; "page" is a full repaint including the panels.

## Commanders in tour battles (wave 3300, 26.12.17)

Each territory section of `WDTRULES.INI` names `CommanderGDI=`, `CommanderNod=` (commander roster names, `code/aiprofile.h`) and `Style=` (the six styles of `aipersonality.cpp`); `tools/wdt/gen_wdtrules.py` writes them for all 360. `code/wdtcommanders.h` (tests `tests/wdtcommanders`) turns them into seats; `WDT_Seat_Bots` (worlddom.cpp) applies them.

- **Seats.** One against one: the enemy is the territory's commander of the other side. Two against two (the capitals): the ally is the territory's commander of the player's side, the enemies its commander of the other side and the next one in that roster. A name the roster does not hold (a roster renamed by `[AI] AICommandersGDI/Nod`, a rule file without the keys) takes roster entry `slot % roster size`. `[AI] AICommanderNames=no` gives generic seats. Nothing is random.
- **Path.** `WDT_Seat_Bots` sets `Player.Personality` of the enemy seats to `Style=` (the ally keeps the session's style) and arms `AIProfileControl::Arm_Skirmish_Setup` with one roster index per seat, as the skirmish setup does; `Match_Start` names the houses and loads the memory. `Session_Allows_Memory` and `Match_Start` no longer refuse `Session.IsWDT`; the other guards stay (RememberHabits, AIFix, skirmish, no playback, observer, AI-only, spawner, bench, background, cheats, special modes, one human). Memory is read once before the first frame and written once at the end, as in a skirmish, so a tour battle keeps the determinism rules the memory was written under (the PROF record goes into saves and replays as before).
- **Shown.** The INFO panel (holotable and flat) has one line under the profile: `OPPOSED BY <name>[ AND <name>] . <STYLE>`, for the tour's side. `WDT_Describe_Continent` fills `WDTTourTerritoryType::Opponents[side]` and `Style`. The score screen names the houses by commander and notes what they saw, as after a skirmish. The battle's log has `WDT: territory <slot> seats <n> computer(s): commanders a,b,c (-2 generic), enemy style <style>`.

## Challenges in tour battles (wave 3300, 26.12.17)

Each territory section of `WDTRULES.INI` names one challenge, `Challenge=<Type>[,<number>]`; `tools/wdt/gen_wdtrules.py` writes it for all 360 from its `POOL` table, and `code/wdtchallenge.h` (tests `tests/wdtchallenge`) holds the engine's copy of the types, their texts, which need a base or aircraft, the judge and the record list. `code/wdtchallengectl.cpp` is the glue.

- **Types.** `Blitz,n` (won within n minutes of `Scen->ElapsedTimer`, the HUD clock), `IronWall` (`HouseClass::BuildingsLost` 0), `FewLosses,n` (`UnitsLost` at most n), `KillCount,n` (enemy units destroyed, `UnitsKilled[]` over enemy houses), `Exchange,n` (kills at least n times losses, one kill at least), `GroundWar` (no aircraft produced, `PAQuantity`), `NoDefences` (no `IsBaseDefense` structure produced, `PBQuantity`), `Frugal,n` (structures produced at most n; walls, pavement, firestorm sections and upgrades left out), `Tycoon,n` (`HarvestedCredits`), `Elite,n` (the player's units alive at the end that are elite). Every figure is part of a saved game, so the judge needs no state of its own and a saved and loaded battle is judged alike; no save stamp. Dropped from the brief's pool because a save does not keep their facts: Decapitate, Capture, HarvesterHunt, CrateRun, Conventional (an old file naming them gives no challenge).
- **Fit.** A type that needs a base is no challenge where `Bases=no`; `GroundWar` is none where no aircraft type has a `TechLevel` at or below the territory's (`WDT_Challenge_Aircraft_At`). The generator applies the same rule and more (no `KillCount` in Strike Force, no `IronWall` in Capital Siege).
- **Path.** `WDT_Challenge_Sample` (main loop, after the achievements' sample) names the challenge on the message line two game seconds into the battle and again after a load (`WDT_Challenge_Match_Loaded`), and logs `WDT: challenge for territory <slot>: <value> (<text>)`. `WDT_Challenge_Judge` runs in the win and loss paths of `scenario.cpp` right after `Achievements_Match_End`, only for the local player of a tour battle that is not a playback, not watched and not unrated by cheats; it logs `WDT: challenge <value> for territory <slot>: met|missed; facts won=.. seconds=.. slost=.. ulost=.. kills=.. air=.. def=.. built=.. harvested=.. elite=..`. It only reads the game. The score screen adds `Challenge met|missed - <text> (<figure>)` as a moment before "Battle ends". `WDT_Note_Outcome` takes the met slot and `WDT_Save_Local_Progress` adds it to `[Tour] Challenges=` (ascending slots), dropped with `Log=` when the cycle changes; a restart writes a fresh record. A met challenge changes nothing on the front.
- **Shown.** The INFO panel (holotable and flat) has `CHALLENGE . <TEXT>[ . MET]` under the commander line; each theatre card shows `CH <n>` (met in that theatre) on its name row, the header line ends `. <n> CHALLENGES MET`, the flat panel's theatre rows end `CH <n>`, and the W3N dispatch and the main menu's tour news add "Challenge met" to the newest battle when its challenge was met.
- **Judging without a match.** `wdtchallengetest "<Challenge= value>" "<a facts line from the debug log>"` prints met or missed with the figure; `wdtchallengetest --rules <WDTRULES.INI>` checks that every `Challenge=` reads and fits its section's rules and counts the types.
- **Achievements for challenges** are not built: the catalogue test pins 110 entries and `ACH_MAST_TACITUS_COMPLETE` counts all others, so three new entries change both. Follow-up: `ACH_WDT_CHALLENGE_FIRST`, `ACH_WDT_CHALLENGE_THEATRE` (all 30 of one theatre), `ACH_WDT_CHALLENGE_50`, retroactive from `[Tour] Challenges=` in `Read_Wdt_Facts`/`Other_Progress`.
