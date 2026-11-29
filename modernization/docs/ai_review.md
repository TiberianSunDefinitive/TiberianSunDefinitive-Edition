# Computer player review (all difficulty levels)

Date: 2026-11-16. Read-only review: no source, rules or data file was changed, and neither the game nor any benchmark
was run. It combines seven lane reports in `modernization/docs/_triage/ai-review/` (difficulty, economy-base,
army-teams, unit-tactics, modern-ai, evidence-logs, reference). I checked the claims that matter most against the
code and data myself. Those checks are marked "checked" below.

An adversarial verification pass on the same date re-checked about forty file:line citations against
`OpenTS-src/code` and the INI files. Statements it changed are marked "corrected in verification". The citations it
confirmed, and what it added, are listed in section 9.

Evidence tags used throughout:

- **(code)**: read from source. Paths are under `OpenTS-src/code/`.
- **(data)**: read from an INI file. `rules.ini` is the loose copy at `C:/Westwood/SUN/rules.ini`. It is not stock:
  the project changed it (for example `BaseUnit=MCV,NMCV` and a new `[NLPST]`), but every AI key cited here
  matches the archived `PATCH.MIX`/`TIBSUN.MIX` `RULES.INI` (lines 62-96, 266, 1494-1526). Definitive reads the loose
  file; Classic and CnCNet read the archived one (`gamemode.cpp:284-297`). `FIRESTRM.INI` and `CNCNET.INI` set none
  of these keys (corrected in verification). `AI.INI` and `AIFS.INI` are the extracted archive copies in
  `modernization/tools/mix/ini/`; the `PATCH.MIX` and `EXPAND01.MIX` copies of `AI.INI` are identical, the
  `TIBSUN.MIX` copy differs.
- **(log)**: measured from `C:/Westwood/SUN/Debug/DEBUG_*.LOG` (294 logs, 6-16 Nov).
- **(reasoned)**: an inference from the above that has not been seen in play.

Frames are game frames. At normal speed there are 15 per second, so 900 frames make one nominal game minute
(`stimer.h:45`). The logged sessions ran at a median of 82 frames per wall second, so wall time was much shorter (log).

Difficulty names: "Easy / Medium / Hard" always means the opponent the player asked for. The engine counts the other
way round (section 1, last paragraph).

---

## 1. How the computer player works today

**Start of a skirmish or multiplayer match.**
- `Multiplayer_Last_Minute_Fixups` gives every computer house bonus credits of `MultiplayerAICM[d]` percent of its
  starting money. It also starts the enemy-pick timer at `AIHateDelays[d]` (`scenario.cpp:1977-1987`; checked).
- `Assign_Houses` sets IQ to `MaxIQ` (5), resolves the personality, and applies the difficulty table
  (`scenario.cpp:2785-2798`; checked).

**Buildings.**
- When the construction yard deploys, `Make_Base_Nodes` (`house.cpp:7175`) writes the whole base plan once. The plan
  is a fixed list in prerequisite waves: yard, power, barracks, refinery, extra refineries, war factory, radar, tech,
  helipads and super-weapon structures, with defence slots at the end.
- `AI_Building` (`house.cpp:4625`) builds the first missing node. It builds one structure at a time through the
  yard's factory, so the computer has no second build lane, while a human has the BLD and DEF queues.
- A power plant is put in front of any node that would overdraw power (`house.cpp:4688`).
- Defence types come from `AI_Build_Defense` (`house.cpp:7728`), which picks by coverage gaps.
- The computer ignores prerequisites, except the Mutant Hovel (`house.cpp:985-999`).
- Silos, walls, gates, Firestorm and the EMP cannon are never built, except by the Urbanist personality (data).

**Money.**
- Refineries come with a harvester. Lost harvesters are replaced up to 2 per refinery, or 1 on Easy
  (`house.cpp:4777-4796`).
- Harvesters pick fields by trip cost and field value, with no danger term (`foot.cpp:4931`, `5022`).
- Below 3,000 credits the computer alternates between structures and units (`house.cpp:8656`). With no income at all,
  it sells buildings from the end of its plan (`house.cpp:4382`, `4511`).

**Units are built only for teams.**
- `AI_Unit`, `AI_Infantry` and `AI_Aircraft` build only what an unfinished team still lacks
  (`house.cpp:4777-5090`). There is no free army production.

**Teams.**
- Every `TeamDelays[d]` frames, `Suggested_New_Team` (`teamtype.cpp:333-431`; checked) makes a weighted random draw
  of one AI trigger from `AI.INI`/`AIFS.INI` and creates that trigger's one or two team types.
- A trigger is eligible only when all of these hold (`aitrig.cpp:197-341`; checked):
  - its difficulty flag matches;
  - its condition holds (enemy owns N of X, house owns N of X, enemy power, enemy money);
  - every member can be built now;
  - and, for an attack trigger, the house has an enemy and at least `MinimumAIDefensiveTeams[d]` base-defence
    ("pool") teams.
- Above `MaximumAIDefensiveTeams[d]` pool teams, pool triggers are skipped. At the `TotalAITeamCap[d]` cap, the oldest
  pool team is deleted.

**From team to attack.**
- A team recruits free units or units from lower-priority pool teams. It launches only at full strength
  (`team.cpp:534`; checked).
- Its script (mostly `ATTACK quarry`, then `ATTACK anything`) picks a target with the leader's full-map
  `Greatest_Threat`. Only objects the house knows through `AIVision` count (`techno.cpp:2034`).
- The team walks straight there with no gathering step and no regrouping, and disbands when its script ends. A team
  that knows no target disbands at home.

**Enemy.**
- When `PickEnemyTimer` runs out, the nearest house becomes the enemy (`house.cpp:4198-4232`; checked).
- After that, the enemy is whoever has caused the most damage ("anger", `house.cpp:6974-7003`; checked).

**Defence, super weapons, units.**
- When a structure or a harvester is hit, `Base_Is_Attacked` (`techno.cpp:7370`) sends up to six free units.
- Ready super weapons are fired at once by `AI_Super_Weapons` (`house.cpp:8722-8757`; checked).
- Unit behaviour (guard area, scatter, crush, retaliation) is gated by IQ, which is always 5 in skirmish.

**Layers this project added (not gated to any ruleset).**
- `AIVision`: the computer knows only what it has seen. It already applies in the campaign: `AIVision::Governs`
  (`aivision.cpp:92-104`) has no session test, `HouseClass::AI` calls `AIVision::Update` for every house
  (`house.cpp:1338`), and target evaluation filters on it in every session type (`techno.cpp:2034`) (code;
  corrected in verification). `AIOpportunity` and the personalities do skip the campaign (`aiopportunity.cpp:444`).
  Since 2026-11-20 (bb22) a member of a campaign team that a trigger created (not `Autocreate`) is exempt from that
  target filter in `TechnoClass::Evaluate_Object`: mission scripts such as the `FSNOD02` rampaging lifeforms were written
  for a computer that knows the whole map, and their attack steps ended with "no known target" while targets remained.
- `AIOpportunity`: cliff-breaking, taking cover in buildings, capturing nearby tech structures.
- `AIPersonality`: six styles that scale delays, caps and defences.
- Per-mode helpers in `GameModes::AI` (`gamemode.cpp:3260-3330`).

**Where difficulty enters.** Every per-difficulty value is read with the house index `d`, and `d = 0` is the
*strongest* computer: the arrays in `rules.ini [General]` are commented "from hardest to easiest", and `[Easy]` is the
table that gives bonuses.
- The LAN lobby, CnCNet room and Tour convert the player's choice with `CDifficulty = 2 - choice`
  (`scenario.cpp:2038-2039`; checked).
- The main skirmish setup screen does not convert it (section 3, item 1).

Difficulty reaches six places:
1. starting money;
2. the combat and build multipliers from `[Easy]`/`[Normal]`/`[Difficult]` (`house.cpp:638-669`);
3. which trigger set is eligible, `H_`, `M_` or `E_` (`aitrig.cpp:250-266`; checked);
4. team cadence, caps and the defence minimum and maximum;
5. the enemy-pick delay;
6. a few base-plan and unit details: refineries, harvesters, defences, crush, walls, Ion Cannon.

---

## 2. What actually differs between the levels

The values below are for a correctly mapped seat: LAN lobby, CnCNet or Tour, and since b35 the skirmish screens
too. **In builds before b35, on the main skirmish screen, swap the Easy and Hard columns** (section 3, item 1). The values are those of Classic and
CnCNet, and of Definitive before b35-ai-data. Since that change Definitive differs in the money bonus, the
enemy-pick delay, the defence minimum and the Easy attack teams (section 5 A, items 4, 7 and 10).

| | Easy | Medium | Hard | Source |
|---|---|---|---|---|
| House index / rules table | 2 / `[Difficult]` | 1 / `[Normal]` | 0 / `[Easy]` | (code, data) |
| Damage taken (1/`Armor`) | 125% | 100% | 83% | `Armor=.8/1.0/1.2`, `techno.cpp:5144` |
| Reload time (`ROF`) | 120% | 100% | 80% | `techno.cpp:3827` |
| Build time (`BuildTime`) | 100% | 100% | 80% | `techno.cpp:817` |
| Repair start delay (`RepairDelay`, min) | .05 | .02 | .02 | `building.cpp:9034` |
| Attacks walls on its own (`DestroyWalls`) | no | yes | yes | `techno.cpp:2501` |
| Vehicles auto-crush infantry | never | yes | yes | `unit.cpp:7102` (checked) |
| Starting money bonus (`MultiplayerAICM`) | +100% (x2) | +200% (x3) | +250% (x3.5) | `scenario.cpp:1986` (checked); skirmish/MP/Tour only |
| Team check interval (`TeamDelays`) | 3600 (4.0 min) | 2700 (3.0 min) | 2250 (2.5 min) | `house.cpp:1508` |
| Team cap (`TotalAITeamCap`) | 10 | 12 | 14 | `teamtype.cpp:357` |
| Pool teams before any attack (`MinimumAIDefensiveTeams`) | 2 | 3 | 4 | `aitrig.cpp:210` |
| Pool teams max (`MaximumAIDefensiveTeams`) | 4 | 5 | 6 | `teamtype.cpp:358` |
| Enemy picked if not attacked (`AIHateDelays`) | 4050 (4.5 min) | 4500 (5.0 min) | 5400 (6.0 min) | `scenario.cpp:1983` |
| New unit fills the oldest team (`FillEarliestTeamProbability`) | 60% | 80% | 100% | `house.cpp:4871` |
| AI trigger set | `E_` | `M_` | `H_` | `aitrig.cpp:250-266` |
| Typical attack team | 1 unit, `Suicide=yes`, not Aggressive (e.g. `E_GDI vehicle attack 1` = 1 Titan, listed twice) | 3-4 units, the same team types as `H_`, mostly one team per pick | 3-4 units, `Aggressive=yes`, `AvoidThreats=yes`, team listed twice, so 2 teams per pick (e.g. `H_GDI vehicle attack 1` = 2 x 4 Titans) | `AI.INI` lines 12959, 13049, 13235 (checked) |
| Units per trigger (avg) / start weight (avg) | 2.2 / 32 | 4.5 / 42 | 5.8 / 52 | (data, difficulty lane) |
| Harvesters per refinery | 1 | 2 | 2 | `house.cpp:4784-4794` |
| Extra refineries in base plan (Balanced) | 0 | 1 | 2 | `house.cpp:7295` |
| End-of-plan defence slots, GDI / Nod (Balanced) | 3 / 2 | 6 / 4 | 9 / 6 | `house.cpp:7341` |
| Ion Cannon may target a unit still in the enemy factory | no | no | yes | `house.cpp:8785-8792` (checked) |
| First team created (frames) | 3,775 predicted | median 2,875 (n=43) | median 2,425 (n=10, played as "Easy Enemy" seats) | (log) + `house.cpp:666` |
| First attack team created (frames) | about 7,375 predicted (8.2 min) | median 11,324 (n=17, 12.6 min) | median 6,927 (n=5, 7.7 min) | (log, reasoned) |

On the last two rows: the measured "Hard" values come from seats labelled "Easy Enemy", which ran index 0. The timing
matches `175*HeapID + TeamDelays[d]` exactly, which is how the lanes showed the label swap (log). The Easy column is
predicted only: the one game with a "Brutal Enemy" seat came from an older build.

**The ladder is not monotonic (reasoned from the code, confirmed by the measured rows).** Medium launches its first
attack *last*. Its pool triggers mostly make one team per pick, so it needs a fourth pick to reach 3 pool teams. Hard
and Easy pool picks make two teams each, so they reach their minimum sooner.

**What does not differ, although a player would expect it to** (code unless marked):
- Firepower, ground speed and unit cost: 1.0 at every level (data).
- IQ is 5 for every skirmish computer (`scenario.cpp:2785-2787`). Scatter, guard area, auto-crush and content scan are
  therefore identical.
- What the computer can see: one `AIVision` rule for all levels. Units are remembered 450 frames after sight;
  buildings are remembered once seen (`aivision.h:20-36`).
- Super weapons: fired the moment they are ready, at every level. They ignore vision at every level (section 3,
  item 6).
- The prerequisite bypass applies at every level.
- The base plan's order, the single build lane, power logic and placement are the same at every level.
- Target choice, retaliation, the response to base attacks (`ComputerBaseDefenseResponse=3`) and team scripts are the
  same at every level.
- Mode AI is the same at every level: the King of the Hill force (4/7/10), zone garrisons, Orbital Drop manifests,
  the `Derrick_AI` engineer count and Sole Survivor crate reach. `gamemode.cpp` never reads difficulty or personality.
- Alliance behaviour (`Paranoid=yes`) is the same at every level.
- These settings do nothing at any level: `Airspeed`, `BuildDelay`, `BuildSlowdown`, `[General] AttackDelay`,
  `AttackInterval`, `[IQ] Aircraft` and `FineDiffControl`. The same is true of
  `[AI] PowerSurplus/PowerEmergency/...Ratio/...Limit/BaseSizeAdd/InfantryReserve`: they are parsed but never used.

**Campaign.** The player's choice sets the human's table as well as the computer's, and the effects stack. On Hard
the enemy deals about 1.25 x 1.25 = 1.56x normal damage per second to you, and you deal about 0.69x to it. Easy is the
reverse (`init.cpp:1602-1603`, `house.cpp:5683-5688`; reasoned arithmetic). Campaign map triggers barely change with
difficulty: 3,288 of 3,289 are enabled at all levels (data).

---

## 3. Weaknesses and bugs, ranked by how much they hurt play

### Proven

1. **The main skirmish screen swaps Easy and Hard.** Levels affected: Easy and Hard (Medium is correct). Evidence:
   code, checked; log. Fixed 2026-11-16 in b35 (section 5, item 1); the text below describes the build before it.
   - The seat cycler stores `DIFF_EASY` for "Easy AI" (`shellsetup.cpp:838`, `1406-1408`).
   - `bot->Player.Handicap = entry.Status` (`shellsetup.cpp:2040`) passes that value straight through.
   - `Assign_Houses` then applies it without converting it (`scenario.cpp:2795-2798`). So "Easy AI" plays the
     strongest table, with 3.5x money and the `H_` trigger set, and "Hard AI" / "Brutal Enemy" plays the weakest.
   - The old dialog does the same (`skirmish.cpp:261`).
   - Logs: every "Easy Enemy" game creates `H_` teams in pairs, and its first team appears at 2,425 frames, which is
     `TeamDelays[0]`.
   - Knock-on effects: `Session.Options.AIDifficulty` takes the raw value from the first seat (`shellsetup.cpp:2079`).
     The debrief, `RECORD.INI` and the `ACH_SKIRM_HARD_AI` achievement all follow the label, not the strength played.
   - You have played "Easy Enemy" seats in 18 sessions (log), so you have been facing the strongest computer.
   - The LAN lobby, CnCNet and Tour are correct.

2. **Some matches never attack.** Levels affected: seen on Medium and on index 0; no data for Easy. Evidence: log for
   the pattern; the cause is suspected.
   - 5 of 18 Medium games longer than 20,000 frames created only pool teams (24 teams in each, 8 per AI) and then no
     team at all for the rest of the match.
   - One "Easy Enemy" game created nothing between frames 10,000 and 50,000.
   - The most direct code path is: `Enemy == HOUSE_NONE`, so attack triggers are refused (`aitrig.cpp:210`), and
     more than `MaximumAIDefensiveTeams` pool teams, so pool triggers are refused too (`teamtype.cpp:358`). It is not
     the only one (corrected in verification). Other paths that end in the same silence, all read from code and none
     seen in a log:
     - every attack trigger fails `Can_Create_Team`, which in skirmish needs a live factory for every member type
       and ignores units already owned (`house.cpp:8623-8645`). A computer whose war factory was never placed (the
       placement stall in weakness 8) or was destroyed and not rebuilt can make no vehicle team;
     - the team cap lock described in weakness 4;
     - a drawn trigger whose team type already has an unlaunched team of this house is thrown away whole
       (`teamtype.cpp:406-423`).
   - Why `Enemy` would stay unset is **not determined**. The enemy loop (`house.cpp:4205-4226`; checked) does not skip
     allies. `Add_Anger` then refuses an ally (`house.cpp:6990`), so a computer whose nearest house is an ally gets no
     enemy, and because `PickEnemyTimer` stays 0 the same ally is picked again on every pass (reasoned). The same
     happens after `Computer_Paranoid` allies the computers: `Make_Ally` clears `Enemy` (`house.cpp:2273-2275`), and
     a computer whose nearest house is now an allied computer stays without an enemy until it is hit (reasoned;
     added in verification). Observers are already excluded, because they are flagged defeated
     (`scenario.cpp:2699-2701`; checked).
   - The stalled logs show 3 Medium computers and no defeats, but the logs do not record alliances or styles, so the
     cause is unproven. 8 pool teams per computer is more than a Balanced Medium computer can hold (it stops drawing
     pool triggers above 5, so it peaks at 6-7). That points to a style with a positive `DefenseTeamBonus` (Turtle +2,
     Urbanist +1, `aipersonality.cpp:30-35`), or to a count that includes replaced teams (reasoned; added in
     verification).

3. **Target choice is close to arbitrary.** Levels affected: all; the second defect also affects human units. Evidence:
   code, checked.
   - (a) Full-map scans (hunting units and team leaders) measure distance in leptons against a range in cells
     (`techno.cpp:9396-9404`). Each cell costs about 2,560 points against about 1,100 for every other term together,
     so the nearest known object always wins. Past about 39 cells every score drops to the floor of 1
     (`techno.cpp:2362`), and the first object in list order wins.
   - (b) The ring scan used by guard, area guard and move-scan never stores `bestval` (`techno.cpp:2759`, `2778`,
     `2803`, `2822`; line numbers corrected in verification), so the last candidate scanned wins, not the most
     dangerous one. The aircraft part of the same function does store it (`techno.cpp:2703-2706`).

4. **The computer attacks in a trickle, with single-type squads.** Levels affected: all. Evidence: data and code.
   - At most one trigger is picked per team period.
   - Each squad launches on its own when full, with no gather step. The catch-up routine `Lagging_Units` never runs,
     because nothing sets `IsLagging` (`team.cpp:1972`; checked by grep).
   - 602 of 633 attack-team references are a single unit type.
   - No skirmish team has `Reinforce=yes`, so none regroups or retreats.
   - A part-filled team waits forever: it is dissolved only when it has no members (`team.cpp:562`; checked).
   - Part-filled teams can also lock the house out of new teams for good (code, reasoned; added in verification).
     When the house holds `TotalAITeamCap` teams and fewer than half are pool teams, `Suggested_New_Team` takes the
     first branch at `teamtype.cpp:357` and then skips the draw at `teamtype.cpp:382`, because the count is not below
     the cap. Nothing deletes a team in that state. Attack teams that never fill (a member type that can no longer be
     built) therefore stop all team creation. Not seen in a log.
   - Wave size never grows: task forces are fixed, and about 70% of trigger weights are fixed.

5. **Hidden bonus money at every level.** Levels affected: all, including Easy (+100%). Evidence: code (checked) and
   data.
   - The computer starts with 2x, 3x or 3.5x your money (`MultiplayerAICM=250,200,100`). Nothing in the UI says so.
   - This is the opposite of the Tiberium Wars pattern you named, where only the top level gets a bonus.

6. **Super weapons see everything.** Levels affected: all; Hard has an extra case. Evidence: code, checked.
   - `AI_Ion_Cannon`, `AI_Multi_Missile` and `AI_Chem_Missile` loop over every enemy object. `AIVision::Is_Known` is
     called only once in `house.cpp`, at line 5510, which is not in these handlers.
   - On Hard the Ion Cannon may also aim at a unit still inside a factory (`house.cpp:8785-8792`).
   - This breaks your 2026-11-13 rule: "AI must seek, cannot see stealth".
   - Team targets of the building-property kind, `Pick_Building_With_Property` (`team.cpp:3601-3659`), also skip the
     vision check.
   - `Check_Enemy_Owns` reads the enemy's true building counts (`aitrig.cpp:365`).
   - The multi-missile and chemical-missile picks rank enemy buildings by `Map.Cell_Threat`
     (`house.cpp:8915`, `8960`), and the Ion Cannon only considers objects of the current `Enemy`
     (`house.cpp:8781`) (code; added in verification).

7. **`Paranoid=yes` breaks the mode rules.** Levels affected: all. Evidence: code, checked; not seen in a log.
   - When any computer is defeated, `Computer_Paranoid` (`house.cpp:3445`, `5984-6011`) allies every surviving
     computer with every other and makes all of them enemies of every human, including a human they were allied with.
   - It ignores `Teams=None/Fixed` and the lobby's Allies rule: `Is_Allowed_To_Ally` checks only for an existing
     alliance, defeat, observers and "no enemy left" (`house.cpp:5909-5965`; checked in verification).
   - It also clears `Enemy` on every new ally (`house.cpp:2273-2275`), which can leave a computer without an enemy
     (weakness 2).
   - Free For All, Duel and King of the Hill (where allied computers share hold time), Team Alliance and Tour 2v2
     battles are all affected. In a Tour 2v2 your allied bot turns on you.

8. **Economy and base defects.** Levels affected: all. Evidence: code; the effect in play has not been seen.
   - One structure at a time, so the full plan takes about 17-20 nominal minutes even with unlimited money
     (reasoned).
   - `PowerSurplus` is never set, so the computer plans with zero power headroom (`house.cpp:375`, `4688`; checked).
     A damaged plant inserts more plants.
   - `IsTiberiumShort` is set (`unit.cpp:4598`) and never cleared (checked). It is set when any one harvester finds
     no Tiberium it can reach and carries no load, not only when the map runs dry. From then on the house builds no
     replacement harvester (`house.cpp:4794`), and a computer harvester that drops into guard is not sent back to
     harvest (`unit.cpp:5662`). Harvesters still working keep working, so "stops harvesting for good" overstated it:
     the harvester fleet shrinks and is never rebuilt (code; corrected in verification).
   - When there is no building spot, `Where_To_Place_Building` returns `Cell(0,0)`. That converts to coordinate
     (128,128,0), so the `COORD_NONE` test (`building.cpp:4665-4666`) never fires (checked). The same plan node is
     retried forever and blocks everything after it.
   - There is no expansion and no forward refinery. Extra refineries may be placed after the tech centre
     (`house.cpp:7303`).
   - Losing the yard stops all building until a replacement MCV arrives.

9. **Computer retaliation has no range limit.** Levels affected: all. Evidence: code.
   - Any hit pulls a computer unit out of its team or post toward the shooter, however far away
     (`techno.cpp:5445-5451`).
   - A deployed computer artillery, tick tank or juggernaut undeploys when given an out-of-range target
     (`building.cpp:4263-4271`). A long-range unit can therefore unravel a computer defensive line.

10. **Defence response gaps.** Levels affected: all. Evidence: code.
    - A shot harvester pulls up to six defenders from anywhere in the movement zone. `Rescue_Mission` has no distance
      limit.
    - Aircraft attackers get no response (`techno.cpp:7399-7401`). Engineers and spies get none either.
    - The defence-type choice ignores the enemy, because `Calculate_Enemy_Predictions` (`house.cpp:8074`) is a stub.
    - Drop pods land inside the computer's own base (`house.cpp:9521-9531`).
    - The Hunter-Seeker picks a uniformly random target (`fly.cpp:1676-1710`).
    - The computer never fires the Firestorm or the EMP: there is no case for them in `AI_Super_Weapons` (checked).

11. **The learning state leaks between matches.** Levels affected: all. Evidence: code (checked); the desync is
    suspected.
    - `AITriggerTypes` survive between scenarios: `Read_All` uses `Find_Or_Make` (`aitrig.cpp:575-590`).
      `TimesSucceded/TimesExecuted` are never reset.
    - `CurWeight` itself does not leak: `Read_INI` sets it from the file on every scenario load
      (`aitrig.cpp:802`, called through `scenario.cpp:2240`) (code; corrected in verification).
    - The counters do leak into it. `Record_Success`/`Record_Failure` add a track-record term built from
      `TimesExecuted`/`TimesSucceded` (`aitrig.cpp:1001-1052`), and `CurWeight` is in the sync CRC (`aitrig.cpp:172`).
      Two machines with different match histories in the same process can therefore diverge once the first team of
      such a trigger finishes. The risk is limited to triggers whose `MinWeight` and `MaxWeight` differ; the others
      are clamped back (reasoned).
    - Credit goes to every trigger whose first team is that type (`team.cpp:354-363`), so `M_` and `H_` share it.
    - Local triggers from an earlier map keep pointers to deleted team types (reasoned: freed memory).

12. **AI memory is not saved, and process state is not reset.** Levels affected: all. Evidence: code.
    - `AISeenFrame`/`AIEverSeen` (`techno.h:395-399`) are neither saved nor in the CRC. After loading a save, the
      computer has forgotten every base it scouted.
    - `AIVision` and `AIOpportunity` keep file-level state. It is reset only when "frame went backwards"
      (`aivision.cpp:165-168`, `aiopportunity.cpp:451-454`).
    - So a load can keep the previous map's `CliffsScanned=true` and its cliff list.
    - A multiplayer load could diverge between machines (reasoned).

13. **The game modes ignore difficulty, and have specific gaps.** Levels affected: all. Evidence: code and data;
    nothing measured.
    - Orbital Drop: computers never buy cargo, so they get exactly one `ENGINEER` per match (`DROPSHIP.INI` `Tier1A`).
    - Megawealth: the mode bars `PROC` (`gamemode.cpp:619-634`). `[GAWEAP]`/`[NAWEAP]` need `PROC` and `[GARADR]`/
      `[NARADR]` need `PROC` (`rules.ini`). `Make_Base_Nodes` drops barred types (`house.cpp:7205`) and
      `AI_Has_Prerequisites` needs every named prerequisite in the plan (`house.cpp:7100-7118`), so the war factory,
      radar and everything behind them never enter the plan. With no war factory, `Can_Create_Team` refuses every
      vehicle team (`house.cpp:8629-8630`). This is read from code, not only reasoned (corrected in verification); the
      effect in play has not been seen.
    - Meat Grinder (`MEATGRND.INI BuildSpeed=.3`): production is 2.7x faster, but team cadence is unchanged.
    - The mode clock runs on wall time in skirmish (`gamemode.cpp:184-200`), so truce end, hill force size and drop
      waves depend on frame rate.
    - The drop-pod crate claim ("granted only to `PlayerPtr`") is wrong (corrected in verification). At `cell.cpp:4163`
      `SuperWeapon[...]->Enable(true, false, false)` is evaluated before `object->IsOwnedByPlayer`, so the super weapon
      is enabled for whichever house took the crate, computer or human, on every machine. Only the sidebar icon
      (`Map.Add`) is local. No desync and no missing computer grant (code).

14. **Definitive mechanics are used only by chance.**
    - Tech capture happens only when an idle, team-less engineer is within 8 cells
      (`aiopportunity.cpp:480-523`).
    - The computer takes cover in a building 1 time in 3, and only when it is already fighting next to one.
    - The Chameleon Spy, medics, mobile sensors and carryalls appear in no AI task force (data). The
      computer has no way to detect cloaked units except its base defences and static Sensor Arrays it never plans.
    - Heals, the Armory and the Mech Bay work for it automatically once it owns them.

15. **Dead data.** Evidence: data and code.
    - Four triggers can never fire, because they test for `HORV`, a draw-only class: `H_GDI harvester attack 1/2`,
      `H_Nod harvester attack 2` and `E_GDI harvester attack 2`.
    - The six `replace MCV` triggers fire on "owns GACNST != 1", so they also fire with 2 or more yards.
    - In `YRPARITY.INI`, `[ScriptTypes] 900/901` are never loaded and use actions beyond the table's last entry
      (`tmission.hh`). `[GlobalControls] AllowParallelAIQueues` is read nowhere.

16. **Campaign side effects.** Evidence: code.
    - On a Hard campaign your own harvesters stop auto-crushing, because the `DIFF_HARD` test at `unit.cpp:7102` also
      applies to humans (checked).
    - Any change to `[Easy]`/`[Difficult]` also changes the human's campaign handicap.
    - An overlay that sets one key in `[Easy]` resets the section's other keys to code defaults
      (`rules.cpp:2094-2109`).

17. **Records.**
    - One win (Alps, `DEBUG_15-11-2026_20-19-56.LOG`) was recorded as a loss (log; cause not found).
    - Mixed-level skirmishes record only the first seat's level.
    - The score screens show neither difficulty nor style (code).

### Suspected, not proven

- **The `SAM Upgrade` abandon loop** (40 times in 5 minutes, `DEBUG_14-11-2026_12-29-59.LOG`). The first few abandons
  follow the player's `PRODUCE/PLACE` events within a second. Later ones have no event nearby (checked). The log does
  not name the house, and the lanes disagree on whose loop it is.
- **`replace MCV` repeating** while the computer holds two yards (reasoned).
- **Enemy chosen once and kept.** `AIHateDelays` and anger mean the computer hates whoever hurt it most "almost for
  good". Anger drops 1 per 100 frames, but never below 1 (`house.cpp:1345-1351`; checked).
- **`AI_Raise_Money` can sell the construction yard** as a last resort (code). Its effect has not been measured.

---

## 4. What each level should feel like, and the gap today

Your stated reference is the Tiberium Wars model: personality is a separate axis (already built: `aipersonality.h`),
and handicaps sit at the top. Outside practice says players accept a bonus at the top if it is disclosed and the
computer plays by the same rules (reference lane, cited there).

**Easy: an opponent you learn on.**
- Target:
  - your money, no bonus;
  - same fog rules as you;
  - small 2-3 unit teams that react to damage;
  - first attack at about 12 nominal minutes;
  - waits 1-2 minutes before firing a ready super weapon, and only at something it has scouted;
  - rebuilds slowly.
- Gap today:
  - +100% money;
  - 1-unit `Suicide=yes` teams that ignore fire, because a suicide team neither retaliates nor scans while moving
    (`techno.cpp:7749`, `foot.cpp:660`);
  - first attack predicted at about 8 minutes, earlier than Medium;
  - weaker through stat penalties (25% more damage taken, 20% slower fire) rather than through decisions;
  - never crushes and never breaks walls;
  - on the skirmish screen, "Easy" gives you the Hard computer.

**Medium: a fair fight.**
- Target:
  - your money and your rules;
  - mixed 4-6 unit teams;
  - first attack at about 8 minutes;
  - defends its harvesters;
  - regroups when beaten down;
  - short delay on super weapons.
- Gap today:
  - +200% money;
  - attacks last of the three (12.6 min measured);
  - single-type teams;
  - otherwise it is Hard's team set with lower weights. It has no behaviour of its own.

**Hard: plays well, with a small disclosed edge.**
- Target:
  - mixed 6-8 unit armies that gather before they move;
  - a second, smaller raid on harvesters;
  - first attack at about 5 minutes;
  - retreats and refills;
  - picks valuable, weakly defended targets;
  - uses every super weapon, including Firestorm, on scouted targets;
  - a modest bonus that the lobby shows (for example +50-100% start money, or the existing 20% build bonus, not
    both plus 3.5x).
- Gap today:
  - its edge is mostly money (3.5x) and +20% armour, fire rate and build speed;
  - it waits longest to choose an enemy;
  - its targets are effectively arbitrary at range;
  - it attacks in pairs of 4-unit squads that arrive one by one;
  - its super weapons see the whole map.

**A fourth level ("Brutal")?** Not yet. A fourth level needs:
- the five-slot arrays behind `FineDiffControl`, which is parsed but unused (`rules.cpp:1238`);
- new trigger flags;
- UI changes;
- a lobby packet change, since `AIDifficulty` travels in `netshare.cpp`.

That is a large project (L), and it adds nothing until Hard plays well. Revisit it once benchmark set B
(section 7) shows that Hard reliably beats Medium. If it comes, make it "Hard plus an openly stated income bonus",
with no further information cheats.

---

## 5. Recommended changes, ranked

**Gating, for everything below unless an item says otherwise:**
- **Rules data** goes in `YRPARITY.INI`. That file is loaded only when `Rulesets::Is_Definitive()`
  (`rules.cpp:776`; checked), and the campaign is always Definitive.
- **AI team data** goes in a loose `AI.INI`/`AIFS.INI` in `C:/Westwood/SUN`. Classic and CnCNet read the archived
  copies (`gamemode.cpp:572-586`; checked), and today there are no loose copies (checked).
- **Code** goes behind a `RulesClass` bool with code default = today's behaviour, turned on in `YRPARITY.INI`. The
  new field is serialised behind a new save-format stamp (latest is `SaveFormat_DropBay = 0x000215`,
  `saveload.cpp:275`).

**Determinism, for all items:**
- Use only synced state and `Random_Pick`/`Scen->RandomNumber`. Iterate in index order.
- No `PlayerPtr`, `Options`, wall clock or render state.
- Any new per-object or per-house state is saved, loaded and added to the CRC next to its siblings.

**Multiplayer:** all machines need the same build, `YRPARITY.INI` and AI files. The rules identity already includes
the AI files (`rules.cpp:3145-3147`), and the legacy lobby compares the `AI.INI` checksum (`netdlg2.cpp:3124`).

**Caveat:** `TeamDelays`, `MinimumAIDefensiveTeams` and `MaximumAIDefensiveTeams` also apply to campaign computer
houses that use AI triggers (`house.cpp:1508`, `aitrig.cpp:210`). Changing them in `YRPARITY.INI` therefore reaches
the campaign too (reasoned). `MultiplayerAICM` and `AIHateDelays` are skirmish, multiplayer and Tour only.

**Campaign reach of every Definitive switch (added in verification).** The campaign is always Definitive
(`gamemode.cpp:521-523`), so it reads `YRPARITY.INI` and the loose `AI.INI`/`AIFS.INI`: global team types, scripts,
task forces and AI triggers are read from `Rulesets::AI_Rules()` on every scenario load, campaign included
(`scenario.cpp:2209-2244`). Consequences (code, reasoned):
- A switch turned on in `YRPARITY.INI` is on in the campaign. Code that should be skirmish-only must also test
  `Session.Type != GAME_NORMAL`. This matters most for items 6, 8, 11 and 15, which change shared targeting, super
  weapon, retaliation and team code.
- In the campaign the trigger difficulty flags follow the player's label (`aitrig.cpp:233-248`), so `E_` triggers
  are the Easy campaign's. Item 10(c) and the data parts of items 15 and 17 change the Easy campaign wherever a map
  turns AI triggers on.

**Saves (corrected in verification).** Under the gating rule above, every gated code item adds a serialised
`RulesClass` field, so each needs a save-format stamp; the table below listed several as "none". Either bundle the
switches under one stamp, or gate directly on `Rulesets::Is_Definitive()`: the active ruleset is already saved
(`SaveFormat_Rulesets = 0x000201`, `saveload.cpp:164`), so that needs no new field and no stamp.

### Ranked list

| # | Change | Levels | Kind | Saves / MP | Effort | Risk |
|---|---|---|---|---|---|---|
| 1 | Fix the skirmish seat swap | E, H | code (UI) | none / none | S | low |
| 2 | Log the computer's decisions | all | code, log only | none / none | S-M | none |
| 3 | Never leave a house without an enemy | all | code | no new state / same build | S | low |
| 4 | Rescale bonus money | all | data | none / same overlay | XS | low |
| 5 | Stop the computers ganging up (`Paranoid`) | all | data, or code | none / same overlay | XS-S | low |
| 6 | Fix target scoring (distance unit, ring scan) | all | code | rules bump / same build | S | medium |
| 7 | Make the first-attack ladder monotonic | all | data | none / same overlay | XS | low |
| 8 | Super weapons and building picks obey AI vision | all | code | none / same build | S | low |
| 9 | Four economy fixes (power headroom, Tiberium latch, placement stall, early refineries) | all | code | none / same build | S | low-medium |
| 10 | Fix the AI data (dead triggers, MCV rule, Easy teams) | E (+all for fixes) | data (loose AI.INI) | see item / same files | S | low |
| 11 | Limit computer retaliation; keep artillery deployed | all | code | rules bump / same build | S | low |
| 12 | Learning: reset per match, credit the right trigger | all | code | bump for part 2 / fixes a desync risk | S-M | low |
| 13 | Save and reset AI memory | all | code | save bump / required for MP loads | M | medium |
| 14 | Game-mode quick fixes (drop-pod crate part removed in verification) | all | data + code | none / same files; mode overlays also reach Classic and CnCNet | XS-S | low |
| 15 | Teams: timeout, gather, regroup | all | code + data | bump / same build | M | medium |
| 16 | Better base-defence response | all | code | none / same build | S-M | low |
| 17 | Armies: mixed task forces, per-level sizes, growth over time | all | data + small code | none / same files | M-L | medium |
| 18 | Easy and Medium wait before firing super weapons | E, M | code | save bump / same build | M | low |
| 19 | Second structure lane for the computer | all | code | save bump / same build | M | medium |
| 20 | Mode AI scaled by difficulty and style; Orbital Drop buying | all | code + data | none new / same build | L | medium |
| 21 | Defence that follows the enemy; harvesting that avoids danger | all | code | none / same build | M | medium |
| 22 | Campaign: stop Hard disabling your harvesters' crush | campaign | code | none | XS | low |
| 23 | Show difficulty and style; record the level actually played; fix win-as-loss | all | code (UI) | none | S | none |
| 24 | Remove dead YRPARITY AI entries | - | data | none | XS | none |
| 25 | Fourth level | new | code + data | packet and save change | L | medium |

The "Saves" column assumes the switches are gated through `Rulesets::Is_Definitive()`. If each gets its own
`RulesClass` field instead, every code row needs a save-format stamp (see "Saves" above; corrected in verification).

### A. Quick wins: rules data only

**4. Rescale bonus money.**
- Status: done 2026-11-16 (b35-ai-data, `_triage/done/b35-ai-data.md`) with the values below, Definitive only. Data,
  built, not run, not measured.
- Change: `YRPARITY.INI [General] MultiplayerAICM=150,50,0` (Hard, Medium, Easy). This is an interim value; set the
  final numbers after benchmark set B.
- Why: weakness 5. Easy plays on your money, and Hard keeps a smaller, still meaningful edge.
- Kind: data only.
- Saves: rules are serialised with a save, so an old save keeps its own values (reasoned from `rules.cpp:2519-2534`).
- MP: everyone needs the same overlay.
- Determinism: unaffected.
- Effort XS, risk low. It depends on question 2.
- Measure: with L2 (section 7), starting credits per house; win order in set B.

**5. Stop the computers ganging up.**
- Status: done 2026-11-16 (b35-ai-data) as data, `YRPARITY.INI [AI] Paranoid=no`. It also stops the band-up after
  a human allies another house, which reaches four campaign maps (see the note). The recording-replay path
  (`queue.cpp`, a leaving player) still calls `Computer_Paranoid` without the switch.
- Change: `YRPARITY.INI [AI] Paranoid=no`. The code alternative is to make `Computer_Paranoid` and its call at
  `house.cpp:3445` do nothing when the mode has `Teams=None/Fixed`, when the lobby's Allies rule is off, or when
  `IsAllianceFixed` is set.
- Why: weakness 7.
- Kind: data (one key) or code (about 10 lines).
- Saves: none. MP: same overlay.
- Effort XS / S, risk low.
- Measure: L5 shows no alliance changes after the first computer falls; a Tour 2v2 test.

**7. Make the first-attack ladder monotonic.**
- Status: done 2026-11-16 (b35-ai-data) with `AIHateDelays=4050,4500,5400` and, per the verification below,
  `MinimumAIDefensiveTeams=2,2,3`. Predicted first attack-team creation (Balanced, HeapID 1): Hard 4,675 frames
  (5.2 min), Medium 8,275 (9.2 min), Easy 10,975 (12.2 min; 14,575 if both early pool draws make one team). Hard
  falls back to 6,925 when its first pool draw makes one team (about a third of its pool weight). Not measured.
  Campaign (found in the b35-ai-data review): where a house can hold only 2 pool teams, the new minimums swap which
  levels make AI-trigger attacks. Secure Crash Site, Capture Umagon, Blackout and NOD 07 used to make them on Easy
  only and now make them on Medium and Hard only; Sheep's Clothing (3 pool teams) now also makes them on Hard. Keeping
  the original minimums in the campaign needs a code gate; that is for the user to decide.
- Change, both in `YRPARITY.INI [General]`: `AIHateDelays=4050,4500,5400` and `MinimumAIDefensiveTeams=2,2,4`.
- Why: weakness 4 and the non-monotonic ladder in section 2. Reordering `AIHateDelays` alone changes nothing for a
  Balanced computer (reasoned): its first attack comes at the third pick, which is after the hate delay anyway. The
  defence minimum is the real lever. Predicted first attack-team creation (Balanced, HeapID 1, reasoned):

  | Level | Today | After |
  |---|---|---|
  | Hard | 6,925 frames (7.7 min) | about 4,675 (5.2 min) |
  | Medium | 10,975 (12.2 min) | about 5,575-8,275 (6-9 min) |
  | Easy | about 7,375 (8.2 min) | about 10,975 (12.2 min) |

- Keep `MaximumAIDefensiveTeams` at or above the minimum (today 6,5,4, so this holds for Balanced). Styles change the
  maximum but not the minimum: `Max_Defense_Teams` adds `DefenseTeamBonus` (`aipersonality.cpp:114-117`), while
  `aitrig.cpp:210` reads `MinimumAIDefensiveTeams` unchanged. With the proposed Easy minimum of 4, an Easy Rusher
  (bonus -1) has a maximum of 3, so it reaches its attack threshold only by overshooting the pool cap by one team.
  Use Easy `MinimumAIDefensiveTeams=3`, or raise Easy `MaximumAIDefensiveTeams` to 5 (reasoned; added in
  verification).
- Kind: data. Saves and MP: as item 4. Campaign caveat above.
- Effort XS, risk low.
- Measure: L3/L6 first-attack frame per level in sets A and B.

**10. Fix the AI data** in a loose `AI.INI`/`AIFS.INI` (Definitive only).
- Status: done 2026-11-16 (b35-ai-data). `C:/Westwood/SUN/AI.INI` and `AIFS.INI` are the archived copies with
  (a) and (b) applied, and (c) as: every Easy attack team (174 team types) `Suicide=no`; 163 of the 165 one-unit
  teams point to 22 two-unit task-force copies added at the end of `[TaskForces]`; the nine six-unit APC teams keep
  their size. The Mammoth Mk II and mutant hijacker teams stay at one unit, because both units have `BuildLimit=1`
  and a team of two could never fill (corrected in the review of b35-ai-data). `Aggressive` was already `no` on all of them. Two Easy teams that campaign maps also name in their own AI
  triggers keep their stock definition and the Easy triggers use changed copies instead. Each Easy pick that lists
  its team twice now makes two teams of two.
- (a) Change `HORV` to `HARV` in the four dead harvester-attack triggers.
- (b) Make the `replace MCV` condition "owns GACNST < 1".
- (c) Easy attack teams: 2 units, `Suicide=no`, `Aggressive=no`. Copy the `E_` task forces and change only the
  counts.
- Safe form: edit fields in place, and add any new entries at the end of each list. Whether saves store team or
  trigger indexes is not determined.
- MP: the AI file checksum must match.
- Effort S, risk low.
- Conflict: the `YRPARITY.INI` header says the stock AI build lists apply (rule of 2026-11-08). That is question 7.
- Check that no campaign map relies on the global team IDs changed.
- Campaign: the loose files are read by the campaign too, and the Easy campaign uses the `E_` triggers
  (`aitrig.cpp:233-248`), so (c) also makes the Easy campaign's AI teams bigger wherever a map turns AI triggers on
  (corrected in verification). Whether campaign maps turn them on was not determined.
- Measure: L3 shows harvester-attack teams appearing, and Easy teams of 2.

**14 (data part). Game-mode quick fixes.**
- Status: not done (b35-ai-data). Neither part is a plain defect fix: the extra Orbital Drop engineer changes every
  player's second wave, and the Meat Grinder cadence is tuning. Both would also change Classic and CnCNet matches.
- Orbital Drop: add `ENGINEER` to `Tier2A` in `DROPSHIP.INI`.
- Meat Grinder: add `[General] TeamDelays=845,1015,1350` (3/8 of stock) to `MEATGRND.INI`.
- These overlays apply on every ruleset: the mode overlay is added after the ruleset (`rules.cpp:784-789`), and
  `MEATGRND.INI` says it is "applied on top of whichever ruleset the match is played on". A Meat Grinder or Orbital
  Drop match played on Classic or CnCNet would therefore change too. That conflicts with "Classic and CnCNet keep
  today's behaviour" unless you rule that new modes are exempt (corrected in verification).
- Effort XS, risk low.
- Measure: L3 team cadence in a Meat Grinder benchmark; spike captures per computer in Orbital Drop.

**24. Remove the dead YRPARITY AI entries** (`[ScriptTypes] 900/901`, `AllowParallelAIQueues`), and document the
dead keys from section 2 in `unit_behaviour.md`. Do not script actions beyond 52 in data until code for them exists.
- Status: done 2026-11-16 (b35-ai-data). Both entries are removed from `YRPARITY.INI`; the dead keys are listed in
  `unit_behaviour.md`, "Computer player levels in the Definitive rules".
Effort XS.

### B. Small code changes

**1. Fix the skirmish seat swap.**
- Status: done 2026-11-16 (b35, `_triage/done/b35-ai-seat-swap.md`), every ruleset per decision 1 in section 10.
  Built, not run. `code/computerlevel.h` `Computer_Handicap(level)` now owns the level-to-handicap conversion and
  every path uses it: the v2 setup and the old dialog convert the seat (`SKIRMISH.INI` keeps the label);
  `Session.Options.AIDifficulty` keeps the first seat's label (the same value as before, so `SUN.INI [HostGame]
  AILevel` and `Scen->CDifficulty` are unchanged); the session, campaign, CnCNet room, spawner and AI takeover
  conversions call it with unchanged results. `RECORD.INI` (and so `ACH_SKIRM_HARD_AI`) records the hardest enemy
  computer's played handicap as a level. `Assign_Houses` and the campaign house setup log one line per computer
  house: `[AI] Computer house <HeapID> "<name>": level <Easy|Medium|Hard> (<seat|session|campaign>), handicap <0-2>,
  rules table [<Easy|Normal|Difficult>]`. Test: `tests/computerlevel`.
- Change:
  - store `bot->Player.Handicap = DIFF_COUNT - 1 - entry.Status` at `shellsetup.cpp:2040` and `skirmish.cpp:261`;
  - set `Session.Options.AIDifficulty` from the label (`shellsetup.cpp:2079`, `skirmish.cpp:324`);
  - record the hardest seat in `playstats.cpp:575` and for `ACH_SKIRM_HARD_AI`.
- Levels: Easy and Hard.
- Kind: code, setup screen only. No simulation code changes.
- Saves: none. Houses already store `Difficulty`, and old saves keep theirs. `SKIRMISH.INI` seat values keep their
  label meaning.
- MP: none, since the skirmish screen is local and the LAN, CnCNet and Tour paths are unchanged.
- Gating: this is a UI bug and the setup screen is shared by every ruleset. Fixing it everywhere changes Classic and
  CnCNet skirmish, which is question 1.
- Old "HARD" skirmish wins in `RECORD.INI` were against the weakest computer and cannot be told apart afterwards.
- Effort S, risk low.
- Measure: L1 prints the handicap per seat. In set B, handicap 0 should beat 2.

**2. Log the computer's decisions** (minimum set L1, L2, L3, L4, L5, L12; section 7).
- Status: done 2026-11-16 (b54-ai-targets, `_triage/done/b54-ai-targets.md`), every ruleset, built, not run.
  `code/ailog.h` writes `[AI] f=<frame> h=<id> <name>: ...` lines: `MATCH` (L1, after `Read_Scenario`), `AIS` every
  900 frames per computer house (L2), `TEAM+` and `TEAMCHK` (L3, L4, the latter on a change of reason only), `ENEMY`,
  `ALLY` and `PARANOID` (L5), `SUMMARY` at match end (L12, with first-sight and first-launch frames), plus `TEAM ...
  targets/launched/scouts` and `SEEN first sight` lines. Not done: the `[Benchmark] AILog` switch and the coarse
  normal-play mode; the lines are always on and already rate-limited.
- Print only. No random draws, no state changes.
- Saves and MP: none. Every machine prints the same content.
- Effort S-M.
- This comes first: without it, every other change is a guess.

**3. Never leave a house without an enemy.**
- Status: done 2026-11-16 (b54-ai-targets), Definitive only (`AIFix::Enemy_Never_None`), built, not run. The
  nearest-house pick skips allies, observers and houses with no objects left, ranks a house with no base last, and a
  house that has lost its own base measures from its start position. This also closes the paranoia path: an ally
  made by `Computer_Paranoid` is no longer picked. Skirmish and multiplayer only, as before.
- Change: in `Expert_AI` (`house.cpp:4205-4226`), skip allies and houses with no buildings and no units. If the
  chosen candidate cannot become the enemy, try the next one.
- Kind: code, Definitive-gated.
- Saves: no new state (`PickEnemyTimer` and `Enemy` are already saved).
- Determinism: houses in index order, synced alliance flags only.
- Confirm the cause of the stall with L4/L5 first. This item fixes only the no-enemy path; the factory, team-cap
  and idle-team paths in weakness 2 need items 9(c) and 15 (added in verification).
- No campaign effect: the pick runs only outside `GAME_NORMAL` (`house.cpp:4199`).
- Effort S, risk low.
- Measure: in sets A and C, no house has `Enemy=NONE` after 9,000 frames, and every run of 30,000+ frames has attack
  teams.

**6. Fix target scoring.**
- Status: done 2026-11-16 (b54-ai-targets), Definitive only, campaign included, built, not run. (a)
  `AIFix::Threat_Distance_In_Cells`: `Target_Threat` measures the firing-position distance in cells, and the
  full-map ground scan breaks a tie by nearness. `TargetDistanceCoefficientDefault` is not retuned: at -10 per cell
  a target 40 cells further costs as much as the enemy-house bonus, which already lets value decide. Only the full-map
  ground scan passes a firing position, so retaliation (`Target_Threat` with no position) was never affected, contrary
  to the note below. (b) `AIFix::Ring_Scan_Keeps_Best`: the ring scan records the best score; early exits unchanged.
  Test: `tests/aitarget`.
- (a) In `Target_Threat` (`techno.cpp:9400-9404`), measure distance in cells in both branches. Then retune
  `TargetDistanceCoefficientDefault` (data) so that distance still matters but value, warhead match and the enemy-house
  bonus can decide. Add nearest-first as the tie-break in the full-map scan.
- (b) In the ring scan (`techno.cpp:2758`, `2777`, `2802`, `2821`), assign `bestval`, keeping the early exits.
- Part (b) changes human units' auto-targeting too. That is still gated to Definitive, and it is your call. Both
  parts also change the campaign unless they test `Session.Type` (added in verification).
- `Target_Threat` also decides computer retaliation (`techno.cpp:7757-7759`), so (a) changes when a computer unit
  switches to a new attacker (code; added in verification).
- Kind: code plus one rules value. A rules field is added (save bump), but no per-object state.
- MP: same build. Determinism: pure function of synced state.
- Effort S, risk medium: every engagement changes.
- Measure: P11 target lines from the unit-tactics lane (target type, reason); army value at 20,000 frames in set B.

**8. Super weapons and building picks obey AI vision.**
- Status: done 2026-11-16 (b54-ai-targets), Definitive only, built, not run. `AIFix::Super_Weapons_Need_Vision`: the
  Ion Cannon, multi-missile, chemical missile and air raid consider only enemy objects `AIVision` knows, and the Ion
  Cannon's in-factory case is off; with nothing known they hold fire. On in the campaign too (house AI, not scripts).
  `AIFix::Building_Picks_Need_Vision`: `Pick_Building_With_Property` skips unknown buildings for autocreated teams only,
  so campaign script teams still go where their missions send them. Not done: `Check_Enemy_Owns` and the
  `Map.Cell_Threat` ranking. Scouting rule (section 10): `AIFix::Attack_Teams_Scout_First`, see the b54 note.
- Change: in `AI_Ion_Cannon`, `AI_Multi_Missile` and `AI_Chem_Missile` (`house.cpp:8768-8976`) and in
  `Pick_Building_With_Property` (`team.cpp:3601`), skip objects for which `AIVision::Is_Known(obj, house)` is false.
  Remove the Ion Cannon's in-factory branch (`house.cpp:8785-8792`).
- Optional: make `Check_Enemy_Owns` (`aitrig.cpp:365`) count only seen buildings. This changes trigger timing, so
  measure it first.
- Kind: code, Definitive-gated. No new state.
- Determinism note: `AIVision` memory is not saved (weakness 12), so a loaded game and a continuous game can choose
  differently. Do item 13 before relying on this in multiplayer saves.
- Campaign: `AIVision` already governs campaign computers, and `Pick_Building_With_Property` serves campaign script
  actions too. Without a `Session.Type != GAME_NORMAL` test this item would stop campaign super weapons and scripted
  building attacks from reaching unscouted targets, which mission scripts may rely on (reasoned; added in
  verification). This ties to question 6.
- Effort S, risk low.
- Measure: L9 logs the target and whether it was known, and shows 0 unscouted targets.

**9. Four economy fixes**, each behind its own key:
- Status: done 2026-11-16 (b54-ai-economy, `_triage/done/b54-ai-economy.md`), each behind its own `code/aifix.h`
  predicate instead of a rules key; (c) drops the node only outside map-made base plans, (d) as written. The same note
  covers the team-cap lock, the factory path and teams that can never fill (weakness 2). Built, not run.
- (a) Set `HouseClass::PowerSurplus` from the rules value `[AI] PowerSurplus` (stock 50) in `Expert_AI`. The field is
  already saved (`house.cpp:6800`).
- (b) Clear `IsTiberiumShort` every 1,800 frames per house, staggered as `(Frame + HeapID*37) % 1800 == 0`. The flag
  is already saved (`house.cpp:6668`). The campaign reads the flag too (`house.cpp:4794`, `unit.cpp:5662` have no
  session test), so gate (b) to non-campaign play or accept the change there (added in verification).
- (c) In `BuildingClass::Exit_Object`, test the `Cell(0,0)` result, not the coordinate (`building.cpp:4665`, and the
  second call at `building.cpp:4675`, which has the same flaw and also writes `Cell(0,0)` into the node at 4684;
  added in verification). `Cell(0,0)` is `CELL_NONE` (`globals.cpp:99`), and `Coord(Cell(0,0))` is (128,128,0)
  (`coord.h:84-88`), never `COORD_NONE` (`globals.cpp:100`). On
  failure, retry within 12 cells of the base centre, then drop the node as defence nodes already do
  (`house.cpp:4660-4675`).
- (d) Put the extra refineries within the first four slots after the first refinery (`house.cpp:7303`). It uses the
  same number of random calls.
- No format change for (a)-(d) beyond the rules keys.
- Effort S each, risk low ((c) medium: a structure built away from the base is exposed).
- Measure: L2 power ratio and harvester count over time; L8 build order.

**11. Limit computer retaliation.**
- Status: done 2026-11-16 (b54, `_triage/done/b54-ai-defence.md`), Definitive only, built, not run. A computer team
  member answers a shooter it cannot hit only within the longer of its weapon range and sight plus 2 cells; units
  outside a team keep the old answer. A computer's deployed artillery, tick tank or juggernaut no longer answers a
  shooter out of range, so it stays deployed. No rules key: the switches are `AIFix::Retaliation_Reach` and
  `AIFix::Artillery_Stays_Deployed`. The crush shortcut in `Approach_Target` was left as it is.
- Change: retaliate only when the shooter is within weapon range plus a margin, or the unit is not in a team
  (`techno.cpp:5445-5451`, new `AIRetaliateReachCells`, 0 = today).
- In the same item: do not undeploy a computer artillery building for an out-of-range target
  (`building.cpp:4263-4271`). Route the crush shortcut in `Approach_Target` (`unit.cpp:6304-6322`) through
  `Should_Crush_It`.
- Effort S, risk low.
- Measure: team member spread at the attack target (L6).

**12. Learning.**
- Status: 2026-11-16 (b54-ai-defence), built, not run. (1) needs no change: every scenario start and every load
  calls `Clear_Scenario`, whose `Delete_All_Objects` deletes every `AbstractTypeClass`, AI triggers included, so
  triggers, their counters and local triggers never outlive a match and there is no desync from that source
  (weakness 11's first point is wrong). (2) is done without new state, Definitive only (`AIFix::Trigger_Credit_By_Level`):
  a finished team credits only the triggers its house's level could spring, so `M_` and `H_` triggers no longer
  share credit. Per-house weights and a stored creating trigger were not added. (3) not done.
- (1) Reset `TimesSucceded`/`TimesExecuted` in `AITriggerTypeClass::Read_All` for the global scope. `CurWeight` is
  already re-read from the file there (`aitrig.cpp:802`; corrected in verification). Delete local-scope triggers when
  the scenario is cleared. This is a correctness and determinism fix (desync and
  freed-memory risk), so I recommend it for every ruleset. That is question 9.
- (2) Definitive only: store the creating trigger on the `TeamClass` (saved, CRC'd, save bump), credit only that
  trigger, and keep weights per house.
- (3) In data, add `SUCCESS` after the first `ATTACK` in attack scripts and widen `MinWeight/MaxWeight`, so that what
  works gets picked more.
- Effort S for (1), M for (2) and (3).
- Measure: set D (determinism) after two different preceding matches in one process.

**14 (code part). Game-mode fixes.**
- Status: done 2026-11-16 (b54-ai-economy) on every ruleset, in `AI_Has_Prerequisites` and also in `Can_Build`: the
  human player could not build the War Factory or Radar in Megawealth either. Built, not run.
- Megawealth: treat a prerequisite the mode bars as satisfied in `AI_Has_Prerequisites` (`house.cpp:7096-7118`;
  the plan loop that calls it is `house.cpp:7254-7293`). Building the war factory needs no further change, since the
  computer already ignores prerequisites when it builds (`house.cpp:985-999`).
- The drop-pod crate fix is withdrawn: computers already receive the crate (weakness 13; corrected in verification).
- Effort XS.
- Measure: L8 Megawealth build order.

**16. Better base-defence response.**
- Status: done 2026-11-16 (b54-ai-defence), Definitive only, built, not run, except the engineer and spy answer:
  `Base_Is_Attacked` runs only on damage, which an engineer or spy never deals, so that needs a new detection hook.
  Rescue reach 25 cells and at most half (rounded up) of the able defenders for a unit outside the base; aircraft
  are answered by anti-air units on guard area at the attacked object; drop pods land by the nearest seen enemy
  harvester or refinery; a computer's Hunter-Seeker picks among seen targets weighted by cost.
- Change in `Base_Is_Attacked` (`techno.cpp:7370`):
  - cap the rescue distance for `ToProtect` objects outside the base (about 25 cells) and take at most half of a pool;
  - answer aircraft attackers with anti-air units if the house has any;
  - answer an engineer or spy near a structure with at least one infantry unit.
- Drop pods: land them near a known enemy harvester or refinery (`house.cpp:9521`).
- Hunter-Seeker: a value-weighted pick among known objects, drawn with the sync random generator.
- Effort S-M.
- Measure: L6 rescue dispatches with distance.

**22. Campaign auto-crush.** In `unit.cpp:7102`, apply the `DIFF_HARD` test to computer houses only. No state. XS.
Status: done 2026-11-16 (b54-ai-economy), Definitive. Built, not run.

**23. Presentation.**
- Status: 2026-11-16 (b54-ai-defence), every ruleset, UI only, built, not run. The score screen and the Tab score
  card show each computer's level and the style it played (Random resolved). The level played was already recorded
  by b35. The Alps win recorded as a loss was the `IsToWin` branch of `HouseClass::AI` reading the defeated computer's
  ownership as the verdict; commit 27f74d47 (2026-11-15 22:12, after that match) already fixed it. Not done: one set
  of level names, and the money bonus in the lobby.
- Show difficulty and style on the score screen and the Tab scoreboard, reveal what "Random" drew, and use one set of
  names: today there are three ("Easy AI", "Easy Enemy/Brutal Enemy", "EASY").
- Disclose the money bonus in the lobby.
- Find why the Alps win was recorded as a loss (`scenario.cpp:1551`).
- UI only. Effort S.

### C. Larger projects

**13. Save and reset AI memory.**
- Call `AIVision::Reset` and `AIOpportunity::Reset_All` from scenario start and from load, not from the
  "frame went backwards" test.
- Save `AISeenFrame`/`AIEverSeen` (about 36 bytes per object) behind a save bump, and fold a per-house hash into the
  CRC.
- Needed before multiplayer loads or replays can be trusted.
- Gating: AIVision is ungated today (question 5).
- Effort M, risk medium.
- Measure: save, load and continue, then compare L-lines with an unbroken run of the same seed (set D).

**15. Teams that behave like armies.**
- Code (Definitive):
  - a timeout for part-filled teams, using the saved `CreationFrame`: launch at two thirds of strength, otherwise
    dissolve;
  - set `IsLagging` when a launched team spreads beyond twice `Stray`, so `Lagging_Units` (already written,
    `team.cpp:1963-2021`) holds the front;
  - a new script action, "gather at a point a fixed fraction of the way to the enemy base";
  - a default case in `TeamClass::AI` that skips unknown actions instead of stalling.
- Data: `Reinforce=yes` on attack teams. This turns on the engine's existing regroup at one third strength
  (`team.cpp:736-821`).
- Save bump only if a new team field is added. Effort M, risk medium.
- Campaign: `TeamClass::AI` runs campaign map teams too, and many of those are meant to wait part-filled until a
  trigger fires. Limit the timeout and gather step to teams made by AI triggers (`IsAutocreate`) outside
  `GAME_NORMAL` (reasoned; added in verification).
- `Reinforce=yes` has a cost the item did not name: `AI_Unit`, `AI_Infantry` and `AI_Aircraft` keep ordering units
  for any reinforceable team below full strength, launched or not (`house.cpp:4814`, `4918`, `5021`), and a team that
  regroups waits at home until it is full again before relaunching (`team.cpp:534`, `736-779`) (code; added in
  verification).
- Measure: L6 arrival spread, retreats and refills.

**17. Mixed armies and growth over time.**
- Data (loose `AI.INI`/`AIFS.INI`): mixed task forces. For example GDI 3 `MMCH` + 2 `E2` + 1 `HVR`, Nod 3 `TTNK` +
  2 `E3` + 1 `ART2`. Sizes: Hard 6-8 in one team instead of two copies, Medium 4-6, Easy 2-3. Hard's second team
  becomes a harvester raid.
- Code: a trigger condition "game frame >= N" (next `AITriggerEnum`, value 5, `aitrig.h:18-27`). Bigger task forces
  unlock at 15, 25 and 40 minutes. There is no save change, since the type and parameters are already saved.
- Effort M-L, risk medium. It depends on question 7.
- Measure: army value series (L11) and win order in set B.

**18. Slower trigger finger for Easy and Medium.**
- Change: a per-house timer. When a super weapon becomes ready, wait `Random_Pick(900,1800)` frames on Easy and
  `Random_Pick(300,600)` on Medium; Hard fires at once.
- Also give the Firestorm and EMP a case in `AI_Super_Weapons`. Firestorm: fire when a structure is under attack by an
  army above a threshold. EMP: fire at the largest known vehicle cluster.
- Saved and CRC'd next to `RepairTimer` (`house.cpp:6576`, `6686`); save bump. Effort M.
- Measure: L9 ready-to-fire delay per level.

**19. Second structure lane.**
- Change: a `BuildDefenseStructure` lane beside `BuildStructure` for defence, power and upgrade nodes.
- Saved and CRC'd; save bump. Effort M.
- Risk medium: it changes the pace of every skirmish. That is question 11.
- Measure: L8 time to radar, tech and super weapon.

**20. Mode AI by difficulty and style; Orbital Drop purchasing.**
- Move the hill force (4/7/10), zone garrison (4/2), engineer count (2) and crate reach (7/14) into mode keys with
  per-level values. Read `house->Difficulty` and `AIPersonality::Of`.
- Orbital Drop: build design section 4. Computers fill their bay through the same `Drop_Can_Load` path humans use, on
  their 75-frame tick, writing only the already-saved bay state.
- Tour: per-territory `AIDifficulty`/`AIStyle` keys read by `WDT_Commit_Territory`.
- Fix the skirmish wall-clock mode timer before tuning these values (`gamemode.cpp:184-200`).
- Effort L. It depends on question 10.

**21. Defence that follows the enemy; harvesting that avoids danger.**
- Replace the `Calculate_Enemy_Predictions` stub with shares from what the house has seen. The prediction fields are
  already saved (`house.cpp:6797`).
- Add a `Map.Cell_Threat` penalty in computer harvest scoring (`foot.cpp:4772`, `5022`), capped so that a field is
  never refused outright.
- Effort M each.
- Not recommended for now: sending engineers to tech structures on purpose. You ruled on 2026-11-14 that capture and
  garrison are abilities, not missions; question 8 checks this.

**25. Fourth level.** See section 4. Effort L. Not before items 1-17.

---

## 6. What to leave alone, and why

- **`[Easy]`/`[Normal]`/`[Difficult]` tables.**
  - They are also the human's campaign handicap.
  - A partial overlay resets the other keys.
  - Use `MultiplayerAICM`, the `[General]` arrays and AI data instead.
- **The prerequisite bypass** ("the computer can always build everything", `house.cpp:985-999`).
  - The base plan and `Can_Create_Team` rely on it.
  - Removing it risks stalled plans for little visible gain.
- **Extra war factories.** `MultipleFactory=0` gives no speed bonus, so they would only cost money and power.
- **`AIBuildsWalls`.** The Urbanist already builds walls. For other styles, walls would stretch the single build lane
  further.
- **Weight learning as a tuning tool.** Fix the leak (item 12), but control volume with weights and delays. The stock
  design already fixes most weights (`Min = Max`).
- **The AIVision rule itself.** It implements your 2026-11-13 decision. Fix its persistence (item 13), not its intent.
- **Personalities.** The table works, is saved and is deterministic. Making it data-driven (reference lane B2) is a
  nice-to-have, not a fix.
- **`BuildDelay`, `BuildSlowdown`, `AttackDelay`, `AttackInterval`, `[IQ] Aircraft` and the dead `[AI]` ratio
  keys.** Document them; do not wire them up. The one exception is `PowerSurplus` (item 9a).
- **The archived Classic and CnCNet AI files.** Never edit them. All AI data work goes into the loose Definitive
  copies.
- **Script actions 53 and above in data.** They do not exist in this engine.
- **Global retuning of `TeamDelays` and `TotalAITeamCap`.** Wait until set B has a baseline. The money and ladder
  items already move the levels apart.

---

## 7. Measurement plan (for you to approve)

### Logging to add (item 2)

All of it is read-only: no random draws, no new saved or CRC'd state. Lines are printed from the simulation at fixed
frame moduli, so every machine prints the same content. It is on in benchmark runs (`[Benchmark] AILog=yes`) and
coarse (every 900 frames) in normal play.

| Line | Where | Content |
|---|---|---|
| L1 `MATCH` | `scenario.cpp` near the "starts at waypoint" print | ruleset, mode, map, seed, credits, tech level; per seat: name, HeapID, side, handicap (raw and label), personality, alliance mask, start credits after the AI bonus |
| L2 `AIS` | `HouseClass::AI`, `Frame % 900 == HeapID` | credits, power in/out, refineries, harvesters, factories, unit counts, army value, `Enemy`, pool and team counts, `TeamTime`, current build per lane |
| L3 `TEAM+` | `teamtype.cpp:270` | add house, trigger name, weight, team count |
| L4 `TEAMCHK` | `Suggested_New_Team` | on a change of reason only: lost roll, at cap, `skip_base_defense`, enemy NONE, no eligible trigger |
| L5 `ENEMY` | `Expert_AI`, `Add_Anger`, `Computer_Paranoid` | old and new enemy, reason, candidates skipped; alliance changes |
| L6 `TEAM` | `team.cpp` state changes | filled, launched, target type and cell, regroup, disband reason, rescue dispatch distance |
| L7 `PROD` | `FactoryClass::Abandon`, `Begin/Abandon_Production` | add house and reason; this settles the SAM Upgrade loop |
| L8 `BUILD` | produced and placed | house, type, frame: build order and tech-up time |
| L9 `SUPER` | `AI_Super_Weapons`, `SuperClass` | ready frame, fire frame, target, whether the target was known |
| L10 `DEFEAT` | `MPlayer_Defeated` | frame, last attacker, self-destruct or killed |
| L11 `ARMY` | `shellscore.cpp` graph data | the 20-second army-value series per house at match end |
| L12 `SUMMARY` | match end and `BENCH_DONE` | per house: built, killed, lost, harvested, spent, first contact and first attack frame |
| L13 `PATHFAIL` | `astar.cpp:1818`, `1841` (release-safe counters) | failures and give-ups per house per 900 frames |
| L14 bench slot | around `HouseClass::AI` in `logic.cpp` | house-level AI cost |

Minimum set: L1, L2, L3, L4, L5, L12.

### Benchmark matches (computer against computer; nothing has been run)

Harness additions needed first:
- `[Benchmark] StopOnWinner=yes`;
- `AILog=yes`;
- per-seat `[HouseHandicaps]`, `[HousePersonalities]`, `Ruleset`, mode and seed parameters in
  `modernization/bench/run_bench.ps1`;
- `FrameChecksum=no`;
- a summary table built from the `SUMMARY` lines.

The spawner path already supports per-seat handicaps (`spawnerconfig.cpp:141-144`, `316-327`). Each run ends at a
winner or at 54,000 frames. At most about 11 wall minutes per run.

| Set | Question | Setup | Runs |
|---|---|---|---|
| A Mirror | variance, start-position bias | 1v1 DUEL, same handicap both sides (0, 1, 2), positions swapped, 2 seeds | 12 |
| B Ladder | does 0 beat 1 beat 2? | 1v1 DUEL: 0v1, 0v2, 1v2, positions swapped, 2 seeds | 12 |
| C Free-for-all | stall rate, pacing with 3 seats | G_CANYON and PENTAGRM, handicaps 0/1/2, seats rotated | 6 |
| D Determinism | identical sim lines | two set-B runs repeated with the same seed; also save, load and continue | 2-3 |
| E Ruleset | Classic unchanged | the set-B 0v2 pair with `Ruleset=Classic` | 1 |

A single-machine spawner run is `GAME_SKIRMISH` (`spawner.cpp:527-528`), and in skirmish the game-mode clock
follows the wall clock (`gamemode.cpp:184-195`). Runs that use a mode with a truce, hill or wave timer are therefore
not reproducible at benchmark speed, and set D must avoid such modes until that clock is fixed (code, reasoned; added
in verification). Sets A-C use Duel and plain free-for-all.

That is about 33 runs, up to about 6 hours worst case, much less with `StopOnWinner`. Run it once as the baseline,
then again after each group of changes (A, B, C in section 5).

**Success criteria after the changes:**
- set B win order 0 > 1 > 2 in at least 80% of runs;
- first attack-team frames ordered Hard < Medium < Easy;
- no house with `Enemy=NONE` after 9,000 frames, and no long run without attack teams;
- 0 super-weapon shots at unknown targets;
- set D identical;
- set E identical to its baseline.

---

## 8. Open questions for you

1. Fix the Easy/Hard seat swap on the skirmish screen for Classic and CnCNet too, or Definitive only?
2. May Hard cheat with money? How much: none, +50%, +100%, or keep +250%?
3. Should Hard keep its +20% armour, fire-rate and build bonus?
4. Should Medium play on your money (no bonus)?
5. Does "Classic and CnCNet keep today's behaviour" mean the current build (with AI vision, opportunity and styles)
   or stock Tiberian Sun?
6. The AI vision rule already applies in the campaign today (section 1; corrected in verification). Keep it there,
   or limit it to skirmish and multiplayer? (Unanswered since 2026-11-13.)
7. May the Definitive AI data differ from the stock AI build lists (a loose AI.INI with mixed teams, spies, medics)?
8. Should the computer ever send an engineer to a tech structure on purpose, or stay opportunistic only?
9. Fix the cross-match learning leak in every ruleset, since it is a desync and crash risk?
10. Should difficulty and style scale the game-mode AI (hill force, Orbital Drop buying)?
11. Do you want the computer to build its base faster (a second build lane)?
12. Computers ganging up on humans: turn it off everywhere in Definitive, or only in modes with fixed or no
    alliances?
13. Campaign: should Hard strengthen only the enemy, not also weaken you?
14. Add a fourth "Brutal" level later: yes, no, or after the three levels are right?
15. Do you approve the harness additions and the roughly 33 benchmark runs in section 7?

---

## 9. Verification pass

Read-only. No file other than this one was changed; nothing was run.

**Confirmed against code or data** (the claim stands as written):
- Seat swap: `shellsetup.cpp:838`, `1406-1408`, `2040`, `2059`, `2079`; `scenario.cpp:2791-2798`; `skirmish.cpp:261`,
  `324`; enum order `diff.hh:20-22`; `[Easy]` is `Diff[DIFF_EASY]` (`rules.cpp:2069-2071`); LAN conversion
  `scenario.cpp:2038-2039`. The spawner already treats a seat handicap as a house index (`spawner.cpp:236-238`),
  which agrees with the fix in item 1.
- Money and enemy timer: `scenario.cpp:1981-1987`; `rules.cpp:1251` reads `MultiplayerAICM`; values in
  `rules.ini [General]` lines 62-75, identical in the archived copies; no overlay sets them.
- Team cadence and caps: `house.cpp:666`, `1497-1509`; `teamtype.cpp:344-403`; `aitrig.cpp:210`, `250-266`;
  `team.cpp:314-316`, `365-367`.
- Enemy pick and anger: `house.cpp:4198-4236`, `6974-7003`, `1345-1351`.
- Paranoid: `house.cpp:3445`, `5984-6011`; `rules.cpp:1855` reads `[AI] Paranoid`, and `Addition` reads `[AI]` from
  every overlay (`rules.cpp:830`), so `YRPARITY.INI [AI] Paranoid=no` would take effect.
- Overlay order: base ruleset, `FIRESTRM.INI`, then `YRPARITY.INI` only when Definitive, then the mode overlay
  (`rules.cpp:761-789`).
- Target scoring: `techno.cpp:9394-9406` (leptons in the `firing_coord` branch, cells in the other), floor of 1 at
  `techno.cpp:2363-2364`, ring scan `techno.cpp:2748-2851`.
- Super weapons: `house.cpp:8722-8757` (no Firestorm or EMP case), `8785-8792`; `AIVision::Is_Known` appears in
  `house.cpp` only at 5510; `team.cpp:3601-3659`.
- Teams: `team.cpp:534`, `562`, `1972`, `2019` (`IsLagging` is set only inside `Lagging_Units`), `806-821`; 0 of 388
  `AI.INI` team types have `Priority` below `SuspendPriority=1`, so `Suspend_Teams` never strips an AI.INI team.
- Economy: `house.cpp:375`, `4688`, `6800` (`PowerSurplus`); `house.cpp:4784-4798` (harvesters);
  `house.cpp:7295`, `7303`, `7341` (refineries, defence slots); `house.cpp:985-999` (prerequisite bypass);
  `building.cpp:4653-4688` (placement).
- Retaliation and deploy: `techno.cpp:5444-5456`, `7749`; `foot.cpp:660`; `building.cpp:4263-4271`.
- Base defence: `techno.cpp:7381-7402`; drop pods `house.cpp:9521-9531`; Hunter-Seeker `house.cpp:8881-8886`.
- Campaign crush: `unit.cpp:7102`; the campaign human gets `Scen->Difficulty` (`house.cpp:5683-5688`).
- Learning: `aitrig.cpp:172`, `575-594`, `1001-1052`; serialised at `aitrig.cpp:143-144`.
- AI memory: `techno.h:395-399` (not serialised; grep finds no `Serialize` of either field);
  `aivision.cpp:165-168`; `aiopportunity.cpp:451-454`.
- Rules in saves: `rules.cpp:2511-2539`. Latest stamp `SaveFormat_DropBay = 0x000215` (`saveload.cpp:275`).
- AI file identity: `rules.cpp:3143-3150`. Classic AI files from the archive: `gamemode.cpp:299-317`, `572-587`.
  No loose `AI.INI`/`AIFS.INI` in `C:/Westwood/SUN`.
- Megawealth prerequisites: `rules.ini` `[GAWEAP] Prerequisite=PROC,GAPILE`, `[NAWEAP] Prerequisite=PROC,NAHAND`,
  `[GARADR]`/`[NARADR] Prerequisite=PROC`; `MODES.INI [Megawealth] Economy=Derricks`.
- `AI.INI` examples: `H_GDI vehicle attack 1` lists team `07ECD3B0-G` twice, `M_GDI vehicle attack 1` once,
  `E_GDI vehicle attack 1` lists `080CF910-G` twice (`EXPAND01.MIX__AI.INI` lines 13049, 13235, 12959).

**Corrected** (marked in place): the loose `rules.ini` is not stock; `AIVision` already governs the campaign;
`techno.cpp` line numbers for the vision filter and ring scan; the stalled-match cause has at least three other
code paths; `IsTiberiumShort` shrinks the harvester fleet rather than stopping all harvesting; `CurWeight` is
re-read each match; Megawealth is read from code, not only reasoned; the drop-pod crate claim and its fix were
wrong; the data part of item 14 is not Definitive-only; gated code items need a save stamp unless gated through
`Rulesets::Is_Definitive()`.

**Added:** the team-cap lock (weakness 4); the paranoia path to "no enemy" (weaknesses 2 and 7); the campaign reach
of `YRPARITY.INI` switches and loose AI files (section 5); the style bonus that can put an Easy Rusher's pool maximum
below the proposed minimum (item 7); the production cost of `Reinforce=yes` (item 15); the wall-clock mode timer in
benchmark runs (section 7).

**Not checked in this pass** (left as the lanes stated them): the measured log figures in section 2, the `AI.INI`
counts (602 of 633 single-type references, the four `HORV` triggers, the six `replace MCV` triggers), the
`[Easy]`/`[Normal]`/`[Difficult]` stat values, the Orbital Drop purchase claim, `Rescue_Mission`, `fly.cpp:1676-1710`,
`gamemode.cpp:3260-3330`, `foot.cpp:4931`/`5022`, `house.cpp:4382`/`4511`/`4871`/`8074`, `scenario.cpp:1551`,
`netdlg2.cpp:3124` and the spawner seat parser.

---

## Limits of this review (what could not be determined)

- Every behaviour claim is from code or data. No game was run. The logs record team creation but no AI decision:
  no enemy, no target, no launch, no build order, no super weapon, no economy.
- Why the stalled matches stall. The ally hypothesis needs alliances that the logs do not record, and the factory,
  team-cap and idle-team paths (weakness 2) cannot be told apart without L2/L4 lines.
- Whether any campaign map turns AI triggers on, which decides how far loose AI-file changes reach the campaign.
  Answered by b35-ai-data from the archived maps: 37 of 57 campaign maps switch AI triggers on (action 74), and 20 of
  those also allow the global triggers (`IgnoreGlobalAITriggers=no`). The maps are named in that note. Its review
  found five maps whose AI-trigger attacks change level because of the new defence minimum (item 7).
- Real attack launch times, win rates by level, and the Easy (index 2) level in practice. Only one old-build
  "Brutal" game exists.
- Whether the placement stall (weakness 8) has ever happened, and who caused the SAM Upgrade abandon loop.
- Whether saves or replays store AI team or trigger indexes, which affects how safely `AI.INI` can be edited.
- Whether the old Win32 skirmish dialog can still be opened.
- Where an Ion Cannon aimed at a unit inside a factory lands.
- Whether the second MCV deploys in Unholy Alliance, and whether computers ever attack in Tour territories without a
  base.
- Whether `AI_Infantry` can buy an engineer without a barracks (Orbital Drop).
- The cost of `AIVision::Update` and `Pick_Scout_Cell` on large maps.
- How the region threat map is built, and what rescue defenders do after the threat ends.
- Whether the forum-reported stock bugs (single refinery, naval-prerequisite stall, idle harvesters) occur in OpenTS.
- The ruleset, mode and personality of any logged session. These are not logged.

## 10. User decisions (2026-11-16)

Asked three questions after reading the summary of this review, the user answered:

1. Fix the Easy/Hard seat swap for every ruleset: "YES LOL".
2. "May the top difficulty keep a money bonus, or must every level play by the rules?": "Yes".
   Read as: the top level may keep a money bonus. Easy plays on the player's money and Medium
   takes a smaller bonus than Hard.
3. "Should computer-player changes also apply in the campaign, or only skirmish and
   multiplayer?": "Sure". Read as: they apply in the campaign too. Scripted missions must keep
   playing as designed, so a change that would alter scripted teams or triggers (team timeouts,
   regrouping, trigger weights) stays limited to the computer's own autocreated teams; each such
   limit is stated where it is made.

Benchmark matches were asked about and not answered: they are not approved, and none may be run.
The order agreed: the seat swap first, then the data-only changes, then decision logging and the
small code fixes, with the larger projects and a fourth level left for later.

Added by the user on 2026-11-16: "AI still should be scouting before sending attacks to a player if
that's not the case." This restates the standing rule that the computer must find a player before it
attacks them. The code-fix stage must establish whether a computer house can launch an attack team at
a player or base it has never seen, and if it can, make it scout first (send a scout, or attack only
what its own vision has found), at every difficulty, alongside the super-weapon vision fix.

## 11. Code-fix stage (2026-11-16)

Built, not run; no benchmark or computer match was run. Notes in `_triage/done`: `b54-ai-targets.md`,
`b54-ai-economy.md`, `b54-ai-defence.md` and the review `b54-ai-code-review.md`, which wins where it differs from a
status line in section 5. Every switch is a predicate in `code/aifix.h` beside `AIFix::Active()`
(`Rulesets::Is_Definitive()`); no rules key and no save-format value was added (newest is still
`SaveFormat_SupportPowers = 0x00021B`).

| Item | Predicates | State after review |
|---|---|---|
| 2 | none; every ruleset | `[AI]` decision lines through `code/ailog.h`. The "attack step ends" line is limited to once per 450 frames per house |
| 3 | `Enemy_Never_None` | Done; skirmish and multiplayer |
| 6 | `Threat_Distance_In_Cells`, `Ring_Scan_Keeps_Best` | Done; campaign and human auto-targeting included. The distance coefficient was not retuned |
| 8 | `Super_Weapons_Need_Vision`, `Building_Picks_Need_Vision` | Done; super weapons also in the campaign, building picks for autocreated teams |
| Scouting rule | `Attack_Teams_Scout_First` | Done for script actions 0, 46 and 47 (47 added in review): a 4500-frame (five game minute) scouting window per step, autocreated teams only (2700 frames until b56) |
| 9 | `Power_Headroom`, `Tiberium_Short_Recheck`, `Placement_Fallback`, `Early_Refineries` | Done. In review: map-made base plans keep the original placement path, and an unplaceable factory or refinery node goes to the back of the plan instead of being dropped |
| Stalled matches | `Team_Cap_Release`, `Team_From_Owned_Units`, `Launch_Unfillable_Teams` | Done; outside the campaign. The cap release takes only a team that never launched or filled |
| 11 | `Retaliation_Reach`, `Artillery_Stays_Deployed` | Done. In review: the reach binds only members of autocreated teams that have a target or a destination |
| 12 | `Trigger_Credit_By_Level` | Part (2) done without new state; part (1) needed no change; part (3) not done |
| 14 code | `Barred_Prerequisites_Met` (every ruleset) | Done in `AI_Has_Prerequisites` and `Can_Build` |
| 16 | `Base_Defence_Reach`, `Base_Defence_Air`, `Drop_Pods_At_Enemy`, `Hunter_Seeker_Known_Value` | Done except the engineer and spy answer. In review: the Hunter-Seeker waits rather than fall back to unseen targets |
| 22 | `Crush_Hard_Computer_Only` | Done |
| 23 | none; UI | Level and style on the score screen and Tab card; names and lobby bonus not done |

Also in review: `Clear_Scenario` now calls `AIVision::Reset()`, the first half of item 13's first step, so a load no
longer inherits another match's scouting memory.

Campaign: "autocreated" is the type flag `IsAutocreate`, set on every type an AI trigger draws. On the 57 archived
campaign maps, 18 team types on 6 maps are named by both a map AI trigger and a map trigger action; once the AI
trigger has drawn one, a map-made team of that type is treated as autocreated too. An exact per-team marker needs
saved state and is left for the stage that does item 12(2) and item 15.

Still open from section 5: items 13, 15, 17 to 21 and 25; the rest of items 2, 8, 11, 12, 14 (data), 16 and 23 as
listed in the review note.

Ruleset leaks (b55-leaks-world): four earlier computer-player changes ran under every ruleset and now have predicates
too. `Vision_Limits_Targets` gates `AIVision::Governs`, so outside Definitive the computer knows every object, its
hunters `Random_Animate` instead of scouting, and every `Is_Known` caller and `AIOpportunity` fall back with it;
`Seize_Opportunities` gates both `AIOpportunity` entry points; `Defences_On_Wall_Nodes` keeps the original use of
`Base.OuterCells` for every defence node; `Upgrade_Skips_Leaving_Hosts` keeps the original upgrade host search for the
computer. The table is in `unit_behaviour.md`.
