# aimatch: computer-player matches in the isolated harness

`aimatch.py` plays computer matches nobody sees and turns their logs into tables. Every game run goes through
`modernization/bench/run_isolated.ps1` (found through `modernization/paths.json`, or `SUN_DEV_DIR`), with
`run_match.ps1` as the inner script. It runs from any worktree against any exe. Use `py -I`.

Default data folder: `<WORK>/_scratch/aiov/base-261213` (the 26.12.13 data, read only). The live game folder is
refused as `--data`. Each match writes `<out>/results/<label>.txt` (checksum, decision and bench lines), `.log` (the
whole debug log), `.json` (the arguments, seats, exit code, CPU load before and after), `_isolation.txt` and, when the
profiler ran, `_frameprof.txt`. Run folders are `<out>/runs/<slot>`.

## One match

```
py -I tools/aimatch/aimatch.py match --label gc_2110 --exe <Game.exe or its folder> --out <WORK>/_scratch/<lane>/m \
    --map g_canyon.map --seed 2110 --frames 12000 --seat gdi:hard:steamroller:new --seat nod:hard:steamroller:classic
```

- `--seat side:level:style[:mode]`, one per computer seat (Multi2 onward): side `gdi|nod`, level `easy|medium|hard`,
  style `balanced|rusher|turtle|guerrilla|steamroller|urbanist|random|-`, mode `new|classic|-`. The mode is written as
  the `[Benchmark]` key `AIMode<n>` (`MODE_KEY` in aimatch.py, n the Multi number; lane `aibase-2400`); `-` leaves the
  seat to the engine's default.
- Starts are drawn by the seed (the engine's `Assign_Start_Positions`) unless `--starts 3,0` fixes them (local seat
  first when it plays, then the computer seats; `-1` leaves one drawn).
- `--standin NAME` makes the local seat a player that never gives an order, with the preset's buildings and units
  placed relative to its start (`code/benchplay.h`, keys `Stand<n>`, `StandRing<n>`, `StandFar<n>`, `StandDeploy`,
  `StandReport`, `StandWatch`):

  | preset | what the computers face |
  |---|---|
  | `sits` | a base (construction yard, two power plants, barracks, refinery, war factory) that never moves |
  | `scoutkill` | a Nod base with two more advanced power plants, eight powered laser turrets 10 cells out and eight armed units on aggressive stance 9 cells out: what comes to the edge of the base dies there. `StandWatch=16:15` logs every enemy vehicle or soldier that comes within 16 cells of the start (the turrets' reach: `ENTERED`) and whether it dies there (`KILLED`) or gets more than 18 cells out alive (`ESCAPED`). As GDI (`--standin-side gdi`) it has the guards only, no towers. `--bench StandProbe<n>=TYPE:dx:dy:frame` sends a single rival unit from start + (dx,dy) to the start: the check that scouts die at the edge (probe runs of fix round 1) |
  | `walled` | the base inside a closed ring of walls 10 cells out |
  | `stealth` | a Nod base under a stealth generator, with the power it needs, all placed at frame 300: the stress case, a base cloaked from the start, which no player can build |
  | `stealthlate` | the same base; the stealth generator and its two advanced power plants come at frame 8,000 (`STEALTH_LATE_FRAME` in `aimatch.py`), the first frame a player could have one: the search's `AISearchCloakFrame` (8,000 at the frozen rules' build speed) is the shortest build path to a generator, 11,100 credits at 0.72 frames per credit. Its stand report comes at 8,300 |
  | `corneryard` | the base and a second construction yard in the map corner farthest from it |

  `--standin-side gdi|nod` picks the stand-in's side (default GDI; `stealth`, `stealthlate` and `scoutkill` default to Nod).

  The stand-ins of stage 2 react: the base of `sits` and the scripted player (`code/standplayer.h`, `[Benchmark]
  Player=`), which looks at the game only on decision frames one human reaction delay apart (`PlayerReact`, 1,000 ms by
  default), turned into frames at `--speed` (`default` = 20 frames per real second, `fastest` = 130, or a number). It
  sees only what its house sees (mapped cells, no cloaked objects) and gives its orders through the game's order queue,
  as clicks do. It remembers what a person would: every enemy building it has seen (until it sees the cell again
  without it, so a base a stealth generator hides stays known) and the starts it has looked at (its cell mapped, or a
  squad within 4 cells of it). Goals: a remembered building first, then the nearest start not looked at; a raider with
  no harvester in sight heads for a remembered refinery, then a start, then the remembered base. Its units are made by the harness beside its start on frame 600 (`PlayerFrom`) and again 1,800 frames
  after a squad is wiped out (`PlayerRebuy`; `PlayerWaves` caps the waves). Tables show such a stand-in as
  `name@fps` (`poke@130`).

  | preset | what the computers face |
  |---|---|
  | `poke` | one heavy unit that pokes the nearest known enemy building (else the nearest start it has not seen), fights 200 frames or until below 60 % of its strength, pulls back home (the 200 frames count only within 25 cells of its goal: a fight on the way that it is not losing goes on, then the march), rests 450 frames, returns |
  | `group` | five heavy units doing the same, fighting until below 40 % |
  | `artillery` | three deploy-to-fire guns (Juggernaut, Nod artillery) that stop at their range from the nearest known enemy building, shell the defences first, run home when an armed unit comes within 5 cells |
  | `ambush` | four heavy units holding a third of the way from home to the enemy, and a bait unit that pokes for 60 frames and runs home past them |
  | `raider` | three fast units (hover MLRS, Nod bikes) hunting harvesters: a harvester within reach (8 cells) is struck first, for 150 frames or until the raiders fall below half strength; only then, or at once when there is nothing to strike, an armed enemy unit within 5 cells sends them home (buildings do not count as danger: they cannot follow); rest, come again |
  | `rush` | eight fast units on frame 600, straight at the enemy, never pulling back, one wave |

  `--bench PlayerType=X`, `PlayerCount=n`, `PlayerFlee=percent`, `PlayerRest=frames`, `PlayerReach=cells` change the
  first squad. The player's log lines are `[BENCHPLAY] frame=F player squad=S WAVE|PHASE|ORDER|LOSS ...`.
- `--units N` gives every house N starting units (`[Settings] UnitCount`, default 0; the owner plays 10). The
  stand-in's own starting units stand at its base on guard, as an idle army would: `StandDeploy` deploys construction
  vehicles only, and the scripted squads are made apart from them and use only their own units.
- `--player` makes the local seat play with no stand-in keys; `--campaign NOD7A.MAP` plays a campaign mission.
- `--bench Key=value` adds `[Benchmark]` lines, `--setting Key=value` replaces `[Settings]` lines, `--ini Section/Key=value`
  edits the run's SUN.INI (the Discord keys are refused), `--loose FILE` copies a data file loose into the run folder.
- Defaults: 1280x720, `[Benchmark] DrawEvery=4`, frame checksums on (`--no-checksum` turns them off). The `FCRC` line
  is written on drawn frames only; use `--draw-every 1` for a value on every frame.

## A queue

```
py -I tools/aimatch/aimatch.py queue q.txt --workers 2
```

One `match` argument line per run (`#` starts a comment). A label whose `.json` records exit 0 and a finished run is
skipped, so a stopped queue resumes. No new run starts after the first exit 97 (the watcher stopped a run) or 98 (the
harness refused one); the queue log `q_queue.log` names it. A resumed queue skips the labels that ended 97 or 98 and
lists them; `--retry-void` plays them again (only after reading their `_isolation.txt`, and for the owner's own volume
or display change after a wait of a few minutes). A lane runs at most two game processes at a time. Each run's
SPAWN.INI is kept as `results/<label>.spawn.ini` (the slot folders are reused).

## Tables

```
py -I tools/aimatch/aimatch.py sum <out> --md table.md --csv table.csv
```

A third table lists each scripted stand-in's squads: waves, units made, the stand-in's own units lost, sorties, the
frames spent fighting (from entering ENGAGE to leaving it) and the stand-in's own losses per game minute of fighting
(900 frames: a game second is 15 frames, plan "How to read the numbers"). These are the stand-in's losses, not the
computer's. A fourth table gives the scout killer's edge (`StandWatch`): per run the enemy units that came within its
radius, how many died there and how many escaped, and the frame of the first escape.

### The measurement lines (round 2)

Every match of `aimatch.py match` sets `[Benchmark] AIWatch=yes` (`--no-watch` leaves it out; the cost bench always
does). The game then writes these lines through the decision log (`code/ailog.cpp`). They read the game and change
nothing (the three proofs stay equal on `sim=`), are the same for "new" and "classic" houses, and are written only with
the key:

| line | when | fields |
|---|---|---|
| `LOST` | a house (computer or human, not a spectator or civilians) loses a unit, soldier, aircraft or building (`TechnoClass::Record_The_Kill`) | `kind type id at=x,y base=` cells and `lep=` leptons from the house's base (its centre `HouseClass::Center`, which the defence's leash is measured from; else its nearest construction yard; `from=` says which; -1 none) `beyond=` 1 past the leash (`AIDefenceLeash`, 15 cells, compared in leptons as the defence does) `how=killed|sold|captured` (sold: a building whose `WhoLastHurtMe` the sale set to none; captured: from `TechnoClass::Captured`) `counted=` 1 when the game's own loss count counts it (every unit; a building not sold and not insignificant), so the counted lines of a house equal its match summary's losses `side=computer|human` `by=` the killer's house id (-1 none) `byname` `killer=` its type |
| `HARVSTATE` | every 150 frames per computer house | `owned working idle` and the working ones by state: `field` (harvesting), `tofield`, `home` (to a refinery or waiting at it), `unload` (docking, unloading). A raid's flight (a move order), a harvester held at home, one out of work are idle |
| `FIRSTHIT` | the first time units (vehicles, soldiers, aircraft) of one house damage a building of another, per pair of houses, anywhere | `by on` house ids (`byname onname` beside them: every computer house is called "Computer"), `unit id building at base` |
| `FIRSTHITSIZE` | 900 frames later (or at the match end) | `by on first units=` different attacking units that damaged a building of `on` in those 900 frames |
| `FIRSTBASEHIT` / `FIRSTBASEHITSIZE` | the same for buildings within 25 cells of the victim's base only (the plan's "first attack that reaches your base, its frame and size"), with its own 900-frame window | as `FIRSTHIT` / `FIRSTHITSIZE`, and `from=` |
| `FIRSTHARV` | the first time units of one house damage a harvester of another, per pair | `by on` ids, `unit id harvester at base` |
| `HARASSON` / `HARASSOFF` | a fight between a human house (the stand-in) and a computer house in which the computer's own object is within 25 cells of its base opens a harassment span; 450 frames without such a fight close it (at the latest at the match end) | `by=` the human house id; `start end frames total spans` |
| `WATCHSUM` | the match end, per computer house | `lost` (counted) `lost_beyond_leash harass_frames harass_spans` |

An exe from before the fix round of round 2 named the houses in these lines (`by=Computer`) and had no `how`, `counted` or
`lep`: `sum` reads such a log with a building lost with no killer and no killer's house taken as a sale, but its first
hits cannot be told apart between computer houses.

The scripted stand-in also writes `[BENCHPLAY] frame=F player FORGET buildings=n known=m` when it sees that buildings
it remembered are gone.

### The tables of round 2

`sum` adds, from those lines and the decision lines:

- **Stage 2, harassment**, one row per computer seat of a run with a scripted stand-in. Harassment time is the total of
  the harassment spans (from the first fight with a stand-in unit within 25 cells of the computer's base until 450
  frames after the last). The computer's losses are its counted `LOST` lines (sales are left out, captures counted, as
  the game counts them): inside the spans, all, within 25 cells of its base and farther (farther is mostly its own
  attack teams dying at the stand-in's base, 40 to 150 cells out); **defenders lost beyond the leash**: losses inside
  the spans between 15 cells (leptons, as the defence) and 25 cells of its base; the defence's own count beside it, its
  `DEFENCE_LOSS` lines inside the spans beyond the leash ("new" only: a classic house writes no defence lines, so the
  column is `-`); each per game minute (900 frames) of harassment; its losses over the whole match (beyond the leash;
  sold buildings in brackets, not counted); attack picks (`TEAM+ ... defence=0`) inside the spans ("left out" when the
  match has no span) and in all; the share of its harvesters working (`HARVSTATE`) inside the spans (for the raider:
  while the raider is about) and over the whole match; whether its base survived (not defeated, and its buildings
  lost); its units lost and kills (match summary); the frame the stand-in's base fell. The CSV's `lost_equals_summary`
  is 1 when the counted `LOST` lines equal the summary's `lost_units + lost_buildings`.
- **Stage 1, scouts and the first hit**, one row per computer seat: frames with no scout out while no enemy base is
  found, split into "before the first scout" (from `SEARCH begin` to the first `SCOUTSENT`) and "between scouts" (after
  it, not covered by a scout from `SCOUTSENT` to its `SCOUTLOST`, `SCOUTFREE` or `SCOUTSTUCK`); empty for classic, which
  has no search lines. The first hit of the seat's units on an enemy building anywhere and on a building within 25 cells
  of an enemy's base (`FIRSTBASEHIT`: the plan's "first attack that reaches your base"), each with the units in its first
  900 frames, keyed by house id (the earliest over the houses it fought), beside the first attack launch and the enemy
  building first seen.
- **The stealth stand-ins**, one row per run of `stealth` and `stealthlate` and medians per stand-in and mode: the frame
  the generator stood (`[BENCHPLAY] ... stand NASTLH ... made`), the frame the search found the base (`BASE
  state=found`, "new" only), the enemy building first seen, the first hit in the stand-in's base, whether and when its
  base fell, and its buildings lost (its counted `LOST` lines) in all and after the generator stood.
- **Groups**, one row per group (the label without mode, seed and seat order) and mode: medians. A value that did not
  happen (no hit, no attack, -1) is left out and the cell says `[n of m]`, the runs in which it happened. The last
  column says in how many runs the stand-in's base fell and the median frame (the match summary's human `defeated 1`;
  the computer's own `defeated` column is the computer's defeat).
- **Reach of the scripted stand-ins**, one row per run: the frame the squad that carries the preset's aim reached it,
  else why not (killed on the way, never within 25 cells of the computer's start: route or timing, came near but
  attacked nothing there: choice of target), and per preset, speed, starting units and mode how many runs reached it.
  The aims: poke, group, rush: a fight within 25 cells of the computer's base (`HARASSON`) or an attack order there;
  artillery: a hit on a computer building (`FIRSTHIT`) or an attack order within 25 cells; ambush: the bait fights
  within 25 cells, with the trap's fights beside it; raider: a hit on a computer harvester (`FIRSTHARV`) or an attack
  order on one. Runs of an exe without the measurement lines are judged by the orders only.

Not given: the plan's target compares the computer's losses per game minute of harassment with today's (classic);
the tables give both modes' figures and the comparison is the analyst's. "Defenders lost beyond the leash" for classic
is the 15-to-25-cell band only (classic has no defence incidents to say which units defended).

One row per run and computer seat: first sight, first enemy building seen, first attack, kills and losses (from the
match summary, which a run that ends by frame count also writes), teams launched and their mean size, and every
decision line of the form `EVENT key=value` counted with its first frame, whatever the event. The paired comparison
takes runs of one map, seed and frame count whose seats hold the same specs in another order (seats swapped) and
averages each metric per mode (`--pair-by spec` per whole seat spec), so a start's advantage counts for both sides.

### Stage 3: attacks

The decision log of both modes writes, per computer house: `SPARE credits= spare= idle=` every 150 frames (spare is the
credits above the fewest the house has held so far in the match; idle, a war factory or barracks with nothing in it; `AIWatch` runs only), `TEAMSENT size=
trigger=` once per attack team that leaves, `WEIGHT trigger= from= to= cause=` per weight change, and at the match end
`ATTACKSUM sent= median_size= rich_idle_frames=` ("new" seats add `sooner= deadline= deadline_how= first_sent=
weights_changed= start_money= low_money=`). `sum` prints the table "Stage 3" from them: per group and mode the medians of the first hit in the
stand-in's base (frame, and the units of its 900-frame window), attack teams sent per 10,000 frames and their median
size, frames with more than 4,000 spare credits and a factory idle, the computer's units lost and kills, and units lost
per game minute of harassment; "[n of m]" counts the seats in which the event happened. The last column gives how
often the stand-in's base fell.

`stage3.queue` is the 30-run stage-3 measurement on Grand Canyon (10 starting units, the stand-in at its fastest,
24,000 frames, seeds 2110, 4242 and 90125): `sits` against Hard Steamroller, Easy Steamroller and Hard Rusher, the group
stand-in and the raider against Hard Steamroller, each "new" and "classic". Every run loads the staged AI.INI of
`stage3_teams.py` loose (`--loose`): its new attack teams are listed in `[AINewSeatTriggers]`, so a classic seat never
springs them. Copy the built `Game.exe` to `<WORK>/_scratch/attack-2410/exe` first, then
`aimatch.py queue tools/aimatch/stage3.queue --workers 2` and `aimatch.py sum <WORK>/_scratch/attack-2410/measure`. The
queue writes to `measure`, a folder of its own: `stage3` holds the lane's runs from older builds, and a sum over it would
mix builds.

### Stage 4: armies

A "new" seat (`AINewArmy`) writes, per army: `ARMY begin` (rally point, target), `ARMYJOIN` per team, `ARMYQUEUE` (a
team held at home while the army marches), `ARMYLEAVE where=home|stage present= of= spread=` (units at the point, the
frames between the first and last arrival), `ARMYCHECK value= defence= ratio= outmatch= verdict=go|wait`,
`ARMYWAIT`, `ARMYRETARGET turns=`, `ARMYRETREAT turns=`, `ARMYSHOT then=leave_early|turn_away`, `ARMYANSWER`, `ARMYHOP`,
`ARMYARRIVE present= of= spread=`, `ARMYRELEASE why=outmatched_cap` (outmatched again after `AIArmyMaxTurns` turns: the
teams' scripts take over), and at the match end `ARMYSUM sent= waves= median_sent= median_present= median_spread=
switches= checks= waits= answers= early= retreats= retargets= probes= raids= sensor_orders= sensor_taken= sensor_deploys=
caps= open_phase=`. Step 2 adds the
fight at the target: `ARMYFOCUS` (the building it fights, its score), `ARMYMODE from= to= why=` (a switch between
buildings and units with its cause, `quarter=` and `fall=` in frames), `ARMYPROBE` (part of the wave sent toward fire
from out of sight), `ARMYFOLLOW` (the next building), `ARMYRELEASE` (the teams' scripts take over); `ARMYNEWS` (the
target and the belief of its defence; `then=wait_one_more`); `ARMYRAID`/`ARMYRAIDEND`; `ARMYSTYLE`; `ARMYSENSOR
then=take|order|built|go|deploy|lost|free|none|cancel`. `stage4.queue` is the 6-run stage-4 measurement (the owner's setup: Grand Canyon, 10 starting
units, fastest, 24,000 frames; `sits` against Hard Steamroller "new" and "classic" and `stealthlate` against "new", seeds
2110 and 4242, the staged AI.INI of stage 3 loose). Copy the built `Game.exe`, `Game.pdb` and `Language.dll` to
`<WORK>/_scratch/waves-2420/exe` first, then `aimatch.py queue tools/aimatch/stage4.queue --workers 2`; it writes to
`<WORK>/_scratch/waves-2420/measure`.

## The save-and-load check

```
py -I tools/aimatch/aimatch.py saveload --save 3000 --label sl_gc --exe ... --out ... --map g_canyon.map --seed 2110 \
    --frames 6000 --draw-every 1 --seat gdi:hard:steamroller --seat nod:hard:turtle
```

Plays the match unbroken to `--frames`, then again with `[Benchmark] SaveLoadFrame=N:N+1` (save at the end of frame N,
load one frame later, play on), and compares every frame's checksum fields after the load with the unbroken run's:
the first frame and the fields that differ, the first frame of each field, and the first decision line that differs.
Any field on the `FCRC`/`SIMCRC` lines is compared, so a field added later (the computer's memory digest) is checked
with no change here. `cmp A.txt B.txt` compares two finished runs the same way.

### The pass mark after a load

A loaded match leaves the unbroken run at once today, for reasons that are not the computer's: `Load_Game` rebuilds
the Tiberium growth and spread queues after restoring the scenario and the rebuild draws from the scenario's random
numbers, so `rng=`, then `sim=` and `game=`, differ from the first frame after the load, with and without computer
seats (`docs/_triage/aiov-saveload-baseline.md`). Until that is fixed the pass mark of the computer's saved memory is:

1. the frame right after the load: the memory digest `ai=` equals the unbroken run's (the saved block came back whole);
2. for as long as `sim=` still equals the unbroken run's (when the save is made at a frame where the rebuild draws
   nothing, or once the rebuild is fixed): `ai=` equals on every frame and the `[AI]` decision lines match one for one;
3. after the first frame at which `sim=` differs, nothing is compared: the matches have gone apart by chance.

`saveload` prints the first frame per field: `ai` must not come before `sim` (and not at the load frame itself).

## The phase2 check

```
py -I tools/aimatch/aimatch.py phase2 --exe ... --out ... --md phase2.md [--frames 10000] [--workers 2]
```

The local key `[Benchmark] Phase2Opt` picks one of two ways the game computes a computer's sight (and a few path and
combat details, plan C32). The check plays three maps (Grand Canyon, Springs, Forest Fires with four computers) and
three seeds twice each, `Phase2Opt=yes` and `=no`, every frame drawn, and compares every field of every frame (`sim=`,
`ai=` ...) and the decision lines. It reports where they differ and fixes nothing.

## The slice matrix

```
py -I tools/aimatch/aimatch.py matrix --exe <exe> --out <WORK>/_scratch/aiov/slice1r2 --file slice1r2.queue [--tenth]
py -I tools/aimatch/aimatch.py queue slice1r2.queue --workers 4
py -I tools/aimatch/aimatch.py sum <WORK>/_scratch/aiov/slice1r2 --md slice1r2.md --csv slice1r2.csv
```

What stages 1 and 2 measure, five seeds (2110, 4242, 90125, 1337, 31415), "new" against "classic"; the queue
file's header gives the run count per group and the time estimate:

| group | runs | what |
|---|---|---|
| `find` | 80 | the stand-in that sits against one computer: Grand Canyon (24,000 frames) at Easy, Medium and Hard, Steamroller and Turtle; Forest Fires, eight starts (30,000 frames), Hard only |
| `trick` | 50 | the walled base, the base under a stealth generator (from frame 300), the scout killer, the second yard in a corner, against Hard Steamroller (Grand Canyon, 24,000); last in the queue, the 10 against `stealthlate` (generator at frame 8,000) |
| `two` | 10 | the two-start map Springs (20,000) |
| `reach` | 2 | Tread Lightly, whose starts 6 and 7 ground units cannot reach: the stand-in on a reachable start; shows the search does not stall (no "first seen" target: stage 1b) |
| `versus` | 20 | computer against computer, seats swapped (the seat order decides the start): Grand Canyon two Hard Steamrollers, Forest Fires two Steamrollers and two Turtles (30,000) |
| `harass` | 120 | the six scripted stand-ins at the default speed and the fastest against Hard Steamroller (Grand Canyon, 24,000) |
| `find10` | 30 | round 2: matches that start as the owner's do, ten starting units per house (`--units 10`): `find` on Grand Canyon for Hard Steamroller, Hard Turtle and Easy Steamroller (labels end `_u10`) |
| `harass10` | 10 | round 2: the heavy group at the fastest speed with ten starting units |

Cut to fit about three hours with four workers: the eight-start map plays Hard only, the stand-ins with a trick and
the scripted ones play Hard Steamroller only, one two-start map, two Tread Lightly runs, no Medium/Easy on the
scripted stand-ins. `--tenth` writes every tenth run (the dry run; with five seeds innermost it holds seeds 2110 and
1337 only) and the partner of its first `versus` run, so the dry run also gives one row of the paired table.

`slice1r2.queue` (322 runs: the 272 of the first measurement, the 40 of round 2 and the 10 `stealthlate` runs of its fix round) is written for the round-2
integrated exe (`<WORK>/_scratch/aiov/exe-slice1r2`) and the measurer's folder (`<WORK>/_scratch/aiov/slice1r2`).
`slice1.queue` is the first measurement's queue, kept as it was played.

Sizing: the dry run of the tenth (28 runs, two workers, under other lanes' load) took 84 s per run on average (3.4 s
per 1,000 frames all in); the estimate in the header (15 s + 4 s per 1,000 frames: 2.2 hours with four workers for
the 272 runs) leaves a third for the slower runs of four workers at once. `slice1.queue` here is the matrix written
for the integrated exe (`<WORK>/_scratch/aiov/exe-slice1`) and the measurer's folder (`<WORK>/_scratch/aiov/slice1`).

## Maps

`maps` prints every stock map's start count (waypoints 0 onward without a gap, as `Assign_Start_Positions` reads an
official map). `maps --queue q.txt --exe ... --out ...` writes one short run per map in which a ground vehicle (BGGY)
and a hover vehicle (HVR) are made at each start and ordered to start 0 (and from 0 to 1) with `[Benchmark] Go<n>`;
`maps --reach <out>/results` adds the movement zone of each start to the table. Starts in different zones cannot reach
each other.

## Cost bench

```
py -I tools/aimatch/aimatch.py prof --exe ... --out ... --label ref --runs 3
```

`sup_bh_r.map`, seven medium computers on starts 0 to 6 and a spectator, seed 12345, 36,000 frames, `ShortGame=no`, no
checksum, `DrawEvery=4`. `profsum` (run at the end) gives per window (early 300-6,000, middle 6,000-18,000, late
18,000-36,000) the
mean, p99 and largest per-frame time of `sim_total` (the game logic), `sim_ai`, `ai_houses` (the computer houses'
`HouseClass::AI`), `ai_teams` (the team pass) and `body`, median over the runs, from each run's `FRAMEPROF.TXT`. An exe
older than the `ai_houses`/`ai_teams` stages shows only the others. The `.json` of each run records the CPU load before
and after.
