# Changes from OpenTS

Tiberian Sun Definitive Edition is a 64-bit Windows fork of [OpenTS](https://github.com/OpenTS-Developers/OpenTS), the
open rebuild of the *Command & Conquer: Tiberian Sun* and *Firestorm* engine. It adds the Definitive ruleset (keeping
the Classic and CnCNet rulesets for legacy saves), 16 active game modes, a 3D holographic menu shell and redesigned
faction and 16-house observer HUDs, a mandatory 32-bit GPU battlefield with HDR10, per-pixel lighting, synchronized
wind and bridge collapse physics, a unified 48 kHz miniaudio DSP engine, a 9-stage skirmish AI overhaul with named
commanders, a 360-territory global World Domination Tour, an Accessibility page, player profiles, in-game CnCNet, LAN
and Discord Social SDK lobbies, broad OpenTS and Vinifera modding parity, and added content. This document lists every
major difference from OpenTS at release `26.12.18`.

- **Baseline:** OpenTS commit `e7f25965` (2026-09-05, "Replace hardcoded AhandleInitParams size with sizeof in
  Open_Audio_Handler (#125)"), the merge base of `modernization` and OpenTS `main`. Later upstream fixes and features
  ported onto the fork are logged in `upstream-port-log.md` and tracked across all 281 open upstream issues from the
  2026-12-16 snapshot in `docs/OPENTS-ISSUES.md` (**262 Implemented**, **4 Already Handled / N/A**, **15 Out of Scope /
  Upstream-Only**).
- **State described:** Release **`26.12.18`** (2026-12-20; public repository `TiberianSunDefinitive-Edition` commit
  `8380afb1`, engine `OpenTS-src` commit `438a7761`), covering every release from `0.2.0` through `0.2.41` and
  `26.11.0` through `26.12.18`. Unmerged next-generation branches (`rollback-6301`, `recouple-6200`) are noted under
  "Not yet built and next-generation branches" and are not part of `26.12.18`.
- **Scale of divergence from baseline `e7f25965`:** **1,581** non-merge commits (**1,994** total commits), **4,259**
  files changed (`+747,950` / `-35,873` lines), **1,249** change records in `manual/changes/` (**1,094** added by the
  edition on top of **155** baseline OpenTS records), **2,158** extracted INI keys, **489** CTest checks, **25** added
  network events (`36`–`60`, 61 total), and consecutive save format stamps `0x000201` through **`0x000265`**.
- **Size:** **200** topic items across 13 chapters (synthesizing related incremental changes into single current-state
  entries). The Compatibility, Retired and disabled features, Not yet built and next-generation branches, Open points,
  and Sources chapters are summaries and are not counted.

How to read an item: **Name.** What is different, as the game is at `26.12.18`. [Scope] `owning document, change record or file`.

- **Definitive** is the ruleset used by every new match: the loose `rules.ini`, `firestrm.ini`, `AI.INI` and
  `AIFS.INI`, then `YRPARITY.INI`, then `TSPIKE.INI` and any active mode overlays. **Classic** (original archive rules)
  and **CnCNet** (Classic plus `CNCNET.INI`) remain in the engine to load older saves made on them.
- **Always** means no ruleset or lobby option switches it. **Modern HD** is the default visual mode on the mandatory
  GPU world view (`F11` toggles Classic 1999 visuals).
- Owning documents without a folder are in `modernization\docs`; change records are in `manual\changes`; engine code is
  in `code\`; text data sources are in `game\`.
- Hover labels and selection names in the game are short identifiers only (a name and at most one state word such as
  `(offline)`), so anything a structure or unit does beyond its name is explained here and in `BUILDTIP.INI`.

## At a glance

- **Definitive ruleset and 16 active game modes:** Battle, Free For All, Team Alliance, Duel, Meat Grinder, Siege,
  Unholy Alliance, Megawealth, Land Rush, King of the Hill, Sole Survivor (up to 16 players with Shrinking Zone), Sole
  Survivor: Deathmatch, **Reinforcements** (GDI Dropship Bay and Nod Tunnel Entrance/Montauk waves), Disc Arena, Horde
  Defence, and **Horde Defence: Continuous** — plus synchronized match-start dropship/Montauk deliveries, time limits,
  shared credits / Give Credits (`Ctrl+G`), friendly fire, and Ion Storms lobby controls.
- **Expanded units, structures and combat:** Nod MCV and Mobile Sensor Array, Chem Spray Infantry (healing Tiberium
  lifeforms and spawning visceroids), Limpet proximity EMP mines, Disc Thrower / Rocket Infantry deployable land mines,
  legless Cyborg refits at the Hand of Nod, Attack Cycle and Cyborg Commando anti-air, Mammoth Mk. II independent chin
  gun, C4 on bridge repair huts, capturable tech structures (Hospital, Mech Bay, Mutant Hovel, Armory, Civilian Array
  threat sensor, Abandoned War Factory with 8 First Tiberium War vehicles, Tiberium Spike), garrisoning 43 civilian
  buildings with flame/chemical clearing, universal rank bonuses, 7 three-level support powers, and weather realism
  (shifting wind, drifting gas, rain weakening fires, mud/blizzard penalties, moon-phase night accuracy).
- **Modern unit control and behaviour:** Four persistent stances (Guard, Aggressive, Hold Ground, Hold Fire),
  attack-move, reverse move, scout, prone hold, group move preview with 4-tier role formation, fire on the move, wheeled
  arc cornering and dedicated motorcycle locomotor, cliff leaping integrated into A*, smart multi-engineer dispatch,
  healer triage and persistent escort, passenger roster selective disembark, service depot waiting lines, per-factory
  build queues (up to 24 Barracks/War Factories with mirrored group production), selling individual upgrades, offline
  power plants, wall planning, and cell-priced levelling/painting pavement.
- **9-stage Skirmish AI overhaul:** Seen-only vision and saved AI memory, dedicated scouts, measured base defence,
  gathered armies, within-match counter learning, 6 playing styles, 12 named commanders with cross-match habit memory
  (`COMMANDERS.INI`) and optional text chatter, tactical superweapon/EMP/Firestorm use, silo storage management, and
  veinhole answers.
- **Campaign and Global World Domination Tour:** Earth operations map for Tiberian Sun and Firestorm, mission record
  continuations, Cutscene Archive, HD MP4 transmissions, and a local World Domination Tour spanning **12 theatres and
  360 territories** with named commanders, AI styles, and 10 optional challenge types.
- **HoloShell and Field / Observer HUDs:** 3D holographic Earth main menu with 30° graticule and orbital tracks,
  hardware-styled GDI and Nod Field HUDs (20-segment silo and power LEDs, weather/wind compass, collapsible left-edge
  superweapon block, notched command-bar tabs, radial menus for taunts, quick replies, beacons and donations), and a
  **16-house Observer HUD** with 4 comparison metrics, read-only house watching, and a 100-entry activity feed.
- **GPU battlefield and HDR10:** Mandatory bgfx Direct3D 11/12/Vulkan 32-bit renderer with native 4K/ultrawide and HDR10
  output, always-on sun shading and height-cast shadows, 9 baked `.MATP` material packs (1,100 sprites), realistic
  headlights and lamp colours, organic ground blending, 3D swaying grass with unit trails, water reflections, amphibious
  wakes, surface-based building collapses, vehicle destruction, falling elevated bridge impacts, smooth turning, and
  crisp 1×–4× integer zoom stops.
- **Unified 48 kHz miniaudio DSP engine:** Complete replacement of DirectSound with 10 mixing buses, 4 mix presets,
  5-space biome-adaptive FDN reverb, superweapon concussion, binaural headphone crossfeed, destruction/impact foley,
  combat-reactive dynamic music, 129 active new EVA/CABAL announcer lines (including defeated commander names), 5,885
  unit voice lines across 130 sets, 41 building select sounds, and a 155-track jukebox.
- **Accessibility, multiplayer and saves:** Single-page Accessibility options (57 WebVTT cutscene caption files, 912
  announcer caption rows, Piper neural / Windows SAPI chat read-aloud, expanded `ReduceFlashes`, off-by-default
  `ScreenShake`, pop-up background opacity), 64-bit x64 lockstep with strict `Match_Hash` rules/map/theatre verification,
  4-part `SyncParts` desync diagnosis, host-arbitrated drop consensus, CnCNet/LAN/Discord Social SDK lobbies, Quick Save
  (`F2`) / Quick Load (`F4`), rotating real-time autosaves, `REC2` skirmish replays, and full backward loading of OpenTS
  `0.1.0`, `0.2.0`, and stamps `0x000201`–`0x000265`.
- **OpenTS & Vinifera parity and modding platform:** **262/281** upstream OpenTS issues implemented, **2,158**
  extracted INI keys, **489** CTest checks with 4-rule `simlint`, INI `$Include`/`$Inherit`, 32,766 waypoints, 500
  signed integer trigger variables, data-driven `EVA.INI`, `MOUSE.INI`, `ACTION.INI`, `UI.INI`, `OPENTS.INI`, and
  `[ArmorTypes]` registries, Iron Curtain, aircraft and rocket/kamikaze spawners, naval `Ship` locomotor, and vehicle
  transports.

## Contents

- [Rulesets and game modes](#rulesets-and-game-modes) (36)
- [Structures and units](#structures-and-units) (39)
- [Orders and unit behaviour](#orders-and-unit-behaviour) (16)
- [Computer player](#computer-player) (12)
- [Campaign](#campaign) (8)
- [World Domination Tour and maps](#world-domination-tour-and-maps) (8)
- [Menus and HUD](#menus-and-hud) (19)
- [Graphics and effects](#graphics-and-effects) (18)
- [Audio](#audio) (10)
- [Accessibility](#accessibility) (4)
- [Multiplayer and saves](#multiplayer-and-saves) (14)
- [Engine, modding and tools](#engine-modding-and-tools) (11)
- [Added content and credits](#added-content-and-credits) (5)
- [Compatibility](#compatibility)
- [Retired and disabled features](#retired-and-disabled-features)
- [Not yet built and next-generation branches](#not-yet-built-and-next-generation-branches)
- [Open points](#open-points)
- [Sources](#sources)

## Rulesets and game modes

### Rulesets

- **Definitive is the ruleset for every new match.** OpenTS had only the archived ruleset. Definitive Edition keeps
  three internal rulesets (`Definitive`, `Classic`, `CnCNet`), but since `0.2.34` `Rulesets::Offered` exposes only
  **Definitive** for new skirmish, LAN, CnCNet, campaign and World Domination Tour matches (no lobby Ruleset picker; a
  `SPAWN.INI` requesting Classic or CnCNet logs a notice and runs Definitive). Classic and CnCNet remain in the engine
  solely so older saves made on them continue to load under their original ruleset. [Always] `original-rulesets-hidden`, `gamemode.cpp`
- **What Definitive applies.** The loose `rules.ini`, `firestrm.ini`, `AI.INI` and `AIFS.INI`, then `YRPARITY.INI`,
  then `TSPIKE.INI` and the active mode's `Rules=` files. Every Definitive-only rules key resets to its original code
  default at match start so values never leak across matches or into loaded Classic/CnCNet saves. [Definitive] `rules.cpp`, `movement-rules-definitive-only.md`
- **What Classic and CnCNet keep for legacy saves.** Classic reads `RULES.INI`, `FIRESTRM.INI`, `AI.INI` and `AIFS.INI`
  from the original archives without `YRPARITY.INI`, disabling Definitive unit, harvester, Tiberium, production, world
  and AI changes via `rulegate.h` and `aifix.h`. CnCNet applies the CnCNet Veteran Balance Patch v2.50 (`CNCNET.INI`) on
  top of Classic. Universal crash/desync fixes, the interface and presentation, and player-selected lobby options still
  apply, and King of the Hill keeps its hill guard post in every ruleset. [Legacy saves only] `gamemode.cpp`, `unit-behaviour-definitive-only.md`, `world-economy-definitive-only.md`
- **Choosing Tiberian Sun or Firestorm.** Skirmish setup and LAN/CnCNet rooms have a Game line (Tiberian Sun or
  Firestorm, remembered per place) that reloads the map list when switched; a guest without Firestorm installed cannot
  ready up in a Firestorm room. [Always] `lobby-game-choice.md`, `shellcncnet.cpp`
- **HTOL demo gated to Developer mode.** `HTOL.INI` (GDI Airstrip `GAAIRS` and Firehawk `FIREHAWK`) loads only in
  Definitive skirmish when Developer mode is active and `[Developer] HtolDemo=yes` (default off) or when running the
  HTOL benchmark; ordinary skirmish and multiplayer do not include them. [Definitive skirmish, Dev only] `firehawk-airstrip-htol`, `devoptions.h`

### The game mode framework and lobby rules

- **MODES.INI and 16 active modes.** `MODES.INI` defines game modes (name, summary, player limits, team rule, forced
  lobby rules, `Rules=` overlays and mode-specific keys). Seventeen sections are listed in `[Modes]`: **16 active modes**
  are offered in lobbies (`TacitusFragments` is code-disabled via `TACITUS_FRAGMENTS_ENABLED = false`; `MusicalChairs`,
  `SniperArena` and `TimedBattle` were retired). [Always] `MODES.INI`, `gamemode.cpp`
- **Fifteen forceable lobby rules.** A mode can lock any of 15 lobby rules on or off with `Force.<Rule>=`: `Bases`,
  `Crates`, `Fog`, `Shroud`, `Bridges`, `MCVRedeploy`, `ShortGame`, `MultiEngineer`, `HarvesterTruce`, `Allies`,
  `Weather`, `SupportPowers`, `MultipleQueues`, `FriendlyFire` and `SharedCredits`. Locked rules show as fixed and
  cannot be toggled; credit caps show `CAP`. [Per mode] `MODES.INI`, `gamemode.h`
- **New lobby rules.** Alongside the stock switches, lobbies add **Shroud** (unexplored ground starts black), **Active
  weather** (off gives clear skies), **Ion storms** (Auto / On / Off; on Auto, only crystal/swamp/blue-mold maps trigger
  storms, ignoring mutated flora), **Support powers** (default on), **Multiple build queues** (default on under
  Definitive), **Friendly fire** (default on), **Shared credits** (default off), **Shrinking zone** (Sole Survivor
  one-life) and **Time limit** (`Off`, `5`, `10`, `15`, `20`, `30`, `45` or `60` minutes; highest-scoring team wins on
  expiry, tie goes to sudden death, self/ally kills score nothing; applies to all modes except Disc Arena and the two
  Horde modes). [Always / Definitive] `session.h`, `ion-storms-lobby-rule`, `friendly-fire-lobby-option`, `team-credits`, `game_modes_crates.md`
- **Delivered match starts.** Under Definitive (`[StartDelivery] Enabled=yes` in `YRPARITY.INI`), skirmish and network
  starting armies arrive via GDI Dropship (`DSHP`) and Nod Montauk (`MNTK`) on a single synchronized timetable
  (`TouchDown=200`, `HatchOpen=20`, `SeatGap=10`, `Settle=20`, `GatherLimit=240`, `SurfaceFrames=140`). Orders, damage,
  AI and mode clocks stay locked until every unit stands in place ("Establishing battlefield control. Stand by.").
  Campaigns, Capture the Flag, Land Rush, Disc Arena, Horde Defence and Reinforcements keep their own starts; Sole
  Survivor uses invulnerable carriers for initial drops and Deathmatch respawns. [Definitive] `delivered-match-start`, `startdelivery.h`
- **Passive civilians stay neutral in skirmish and multiplayer.** Houses flagged `MultiplayPassive=yes` are excluded
  from AI attacks, raids, patrols, super weapons and house anger outside campaigns, preserving civilian towns,
  commandeerable parked cars and map Easter eggs. [Always] `civilians-neutral-skirmish`
- **Strict rules and mode verification.** Every peer's startup handshake hashes `MODES.INI`, active mode ID, mode
  `Rules=` overlays, `YRPARITY.INI`, `TSPIKE.INI`, `LATGEN.INI`, rules/art/AI/Firestorm files, map content, shroud art
  and theatre tile control files, refusing mismatches before launch. [Always] `match-rules-check`, `match-check-mode-rules`, `gamemode.cpp`

### Standard and arena game modes

- **Battle.** The standard game, always first in the mode list. [Always] `MODES.INI`
- **Free For All.** No teams and no alliances; alliances cannot be formed during play. [Free For All] `MODES.INI`
- **Team Alliance.** Fixed teams for the whole match, everyone on a team; teammates start side by side and computer
  allies resent attackers of their allies (`AlliesAssist=yes`). [Team Alliance] `MODES.INI`, `scenario.cpp`
- **Duel.** One-on-one only (`MinPlayers=2`, `MaxPlayers=2`), restricted to maps with 4 start positions or fewer, with
  no teams or alliances. [Duel] `MODES.INI`
- **Meat Grinder.** Faster production (`BuildSpeed=.3` vs `.8`) and veteran/elite starting units (`VeteranStart=yes`);
  a map's `[SpecialFlags] InitialVeteran=no` no longer overrides the mode's veteran start. [Meat Grinder] `MEATGRND.INI`, `meat-grinder-veteran-start`
- **Siege.** Five-minute opening ceasefire (`TruceMinutes=5`): no player may target, attack, damage, capture or
  infiltrate another player's units or structures; neutral and civilian houses are excluded, computers raise only
  defensive teams, and EVA/CABAL announce the start, last minute and end. [Siege] `MODES.INI`, `gamemode.cpp`
- **Unholy Alliance.** Every player begins with both GDI MCV and Nod MCV (`DualFaction=yes`), unlocking both tech trees,
  plus starting Forgotten soldiers with Forgotten units open without a Mutant Hovel (`Forgotten=yes`). Bases forced on.
  [Unholy Alliance] `MODES.INI`, `scenario.cpp`, `unholy-alliance-factory-cards`
- **Megawealth.** No refineries, harvesters or Tiberium (`Economy=Derricks`). At load every Tiberium tree and every
  unfed field of 8+ cells becomes a Tiberium Spike (`TSPIKE`), up to `SpikesPerPlayer=4` per player (keeping the nearest
  spikes to each start); all Tiberium and trees are removed and cannot regrow or spawn from crates, while veins and
  veinholes stay. War Factory and Radar waive their refinery prerequisite. Each spike pays 225 credits on capture and
  270 credits/game minute (`ProduceCashAmount=9` every 30 frames; `SpikeIncome=400` cap no longer binds). [Megawealth] `megawealth-tiberium-spikes.md`, `tiberium-spike-income-lowered`, `MODES.INI`
- **Land Rush.** Everyone starts clustered near the map centre (`Start=Cluster`) and races to claim start positions;
  computers move out to claim sites. Bases forced on. [Land Rush] `MODES.INI`, `scenario.cpp`
- **King of the Hill.** A 4-cell radius hill sits at the midpoint of active start positions; holding it uncontested for
  5 real minutes total wins (elimination still wins). Weapon-armed ground units guarding on the hill take a hill post,
  drop chasing targets that would leave the hill, and walk back while still firing at enemies in range (active in all
  rulesets). [King of the Hill] `MODES.INI`, `game_modes_crates.md`
- **Disc Arena.** GDI-only arena (`ForceSide=GDI`, `DISCARENA.INI`) with no bases and only Disc Throwers delivered by
  dropship on a timer (8 initially, then 4 every 45 s up to 12 alive). One point per enemy Disc Thrower killed; highest
  score after 10 minutes wins, with sudden death on a tie. Fixed lobby teams. [Disc Arena] `disc_arena.md`, `MODES.INI`

### Reinforcements (formerly Orbital Drop)

- **GDI and Nod wave mode.** Renamed from Orbital Drop to **Reinforcements** in `26.12.17` (`[OrbitalDrop]`
  `Name=Reinforcements`, `ForceSide` removed). No bases are built; GDI plays with the restored **Dropship Bay**
  (`GADROP`, 3,000 strength, heavy armor, 3×3, radar, unsellable, capturable) and **Dropships** (`DSHP`, 650 strength,
  speed 22, targetable), while Nod plays with the **Tunnel Entrance** (`NATUNL`) and tunnelling **Montauks** (`MNTK`)
  timed to arrive on the same wave schedule. Capturing an enemy bay converts it to your side's wave hub. Last team with
  units or structures wins. [Reinforcements] `dropship_mode.md`, `reinforcements-nod`, `DROPSHIP.INI`
- **Waves, stipends and drop zones.** Waves arrive every 60 real seconds (2 ships on wave 1 and from wave 4 on; 1 ship
  on waves 2–3, or 2 ships if holding two bays). Each intact bay pays a 200-credit stipend every 10 s provided its owner
  holds at least one Tiberium Spike (`StipendNeedsSpike=yes`). Starting credits are capped at `2,500` (`2500 CAP`).
  Three neutral drop zones pay 150 credits every 5 s (split among occupants) and advance the holder's wave clock by
  2.5 s per zone (up to 5 s). Losing all bays stops the stipend and limits reinforcements to single-ship waves while
  holding a drop zone. Unloaded dropships climb once and depart cleanly. [Reinforcements] `dropship_mode.md`, `orbital-drop-dropships-leave-in-one-climb`
- **Loadout bay screen and Set Landing Zone.** Pressing `K` opens the faction-styled loadout drawer (G.D.S.S.
  Philadelphia for GDI, Tunnel Entrance for Nod): two 8-seat/8-ton transports, 16-unit GDI catalog or 15-unit Nod
  catalog with Wave 2 and Wave 3 tech unlocks (limit 1 Ghost Stalker and 1 Mammoth Mk. II for GDI; limit 1 Cyborg Commando
  for Nod), 6 presets per side, Repeat Last, Hold, and a 10-second pre-launch lock. Pressing `L` sets a forward landing
  zone on explored open ground >= 6 cells from enemy bays (+200 credit surcharge unless holding two drop zones).
  [Reinforcements] `DROPSHIP.INI`, `reinforcements-nod`
- **Indestructible, fairly placed Tiberium Spikes and crate swap.** Mode spikes are indestructible (`Indestructible=yes`),
  untargetable, revert to Neutral on owner defeat, and spawn at fair path distances (6–14 steps) from each bay plus
  contested mid-map positions. ICBM crates become one-shot Drop Pod powers (or money in Tiberian Sun without Firestorm).
  [Reinforcements] `orbital-drop-spikes-and-credits.md`, `DROPSHIP.INI`

### Horde Defence and Horde Defence: Continuous

- **Horde Defence.** One to four players (humans or AI, Co-op default or Versus) hold their Construction Yards against
  escalating levels of infantry, vehicles and Banshee air raids entering from marked map edges (or dropships and flying
  infantry if bridges/islands block foot access). Players can build vehicles (except MCV), aircraft, helipads and support
  powers, while super weapons stay off and horde soldiers cannot be crushed. Tech rises 1 step every 5 levels (lobby
  shows `3 TO 10`), rank bonuses are disabled (`RankBonuses=no`), clearing a level pays `300 + 30 × level` per yard,
  and a 30-second break allows `Send Now` (`Alt+N`) or voting to raise difficulty (`Easy`, `Normal`, `Hard`, `Brutal`).
  Lobbies choose 30, 50, 100 or Endless levels, 6 curated maps (`Maps=`), difficulty, and Co-op/Versus. [Horde Defence]
  `horde_defence.md`, `HORDE.INI`
- **Exponential scaling, game-time clocks and difficulty bite.** Waves scale exponentially (`CountBase=16`, +12%/level;
  `VehicleBase=3`, +10%/level) with raised living caps (`LivingCap=200` + `80`/player, max 1,100 base and up to 2,048
  with Hard/Brutal `LivingCapPercent`; vehicles up to 256). Hard and Brutal also scale group size, spawn tempo, early
  vehicle/air bands, armour and damage. All clocks run on **game time** (15 frames/s, pausing with the match), attackers
  distribute across multiple defenders (`LeashCells=10`), and stuck horde units re-queue or clear cleanly.
  [Horde Defence] `horde-defence-exponential-waves`, `horde-defence-game-time`, `horde-defence-leash`, `horde-defence-routes-and-stuck-units`
- **Horde Defence: Continuous.** Added in `26.12.14` (`[HordeContinuous]`, `HORDECONT.INI`): 5-minute setup
  (`BuildupSeconds=300`), then Endless overlapping levels launching every 75 game seconds (`LevelSeconds=75`, or 10 s
  after an early clear) on top of whatever remains alive, with no rest breaks or Send Now. [Horde Continuous]
  `horde-defence-continuous`, `MODES.INI`, `HORDECONT.INI`

### Sole Survivor and Sole Survivor: Deathmatch

- **Up to 16 players and dedicated arenas.** Each player gets one hero unit (Ghost Stalker for GDI, Cyborg Commando for
  Nod) with no bases and crates forced on. Supports up to **16 players** (adding 8 player colours), ignores fixed map
  start waypoints in favour of spread open-ground spawns, supports dedicated `SS_*.MAP` arenas (`ALL`/`SOLE`/`STD` map
  filters) and 16-player random maps, and delivers starting heroes (and Deathmatch respawns after `RespawnSeconds=15` s)
  via invulnerable Dropships and Montauks. Deathmatch runs to 10 kills (`KillLimit=10`). [Sole Survivor modes]
  `sole-survivor-sixteen-players`, `delivered-match-start`, `MODES.INI`, `SOLESURV.INI`
- **Shrinking Zone.** One-life Sole Survivor features a 7-phase closing safe zone (`[ShrinkingZone]` in `SOLESURV.INI`,
  scaled to map size and player count, staying within playable bounds) that damages units left outside (`Warhead=Super`),
  shows an exposed countdown and HUD strip, triggers EVA/CABAL warnings, and steers AI survivors inward. Always forced
  on in CnCNet spawner matches. [Sole Survivor] `sole-survivor-shrinking-zone`, `SOLESURV.INI`
- **Super weapon and squad crates.** Sole Survivor replaces the ICBM crate with one-shot Ion Cannon, Multi-Missile and
  Chemical Missile crates (with launch warnings and kill credit for super weapon blasts), enables infantry `CrateGoodie`
  squad crates (1–3 soldiers), and disables money, MCV and Drop Pod crates. [Sole Survivor modes] `SOLESURV.INI`, `infantry-crate-goodie`, `one-time-missile-launch-warning`

### Crates and Cheats

- **Map crates kept and longer random crate life.** Under Definitive, overlay crates placed by maps remain active in
  skirmish and multiplayer (`MapCratesKept=yes`). Random crates live 1.25× longer (`CrateLifeScale=1.25` in
  `YRPARITY.INI`, 1,688–6,750 ticks at `CrateRegen=3`) and never waste spawn slots or play arrival FX over water or
  impassable cells. [Definitive / Always] `map-crates-in-every-game-type`, `random-crate-life`, `no-crate-arrival-over-water`
- **Super weapon kill credit.** Kills from Ion Cannon, Multi-Missile, Chemical Missile (including gas cloud),
  Hunter-Seeker and Firestorm walls credit kills and match score to the firing house (excluding self/ally kills).
  [Sole Survivor and timed matches always; standard tallies Definitive] `game_modes_crates.md`
- **Five single-player cheats.** Options > Game > CHEATS provides **God mode** (blocks shot damage plus crushing,
  Tiberium underfoot, crate traps and Firestorm walls across all player-controlled houses), **Moneybags** (balance
  never falls, minimum 1,000,000 credits), **Social Engineering** (both sides' trees at tech 10 ignoring prerequisites),
  **Manifest Destiny** (instant superweapon recharge and non-draining Firestorm wall for all controlled houses), and
  **I can see everything** (clears shroud). Set before a match (`SUN.INI [Cheats]`, read-only in-game) and applied at
  frame 0 via `CHEATS` in both local skirmish (`GAME_SKIRMISH`) and single-player campaigns (`GAME_NORMAL`), while
  blocked in multiplayer, spawner games (except benchmark flags) and observers. [Single-player skirmish & campaign]
  `cheats.md`, `cheats-cover-controlled-houses`, `god-mode-hazards`, `release-261216-playtest-fixes`, `cheats.cpp`
- **Cheated matches are unrated.** Any match started with a cheat records no statistics, medals, Hall of Fame entries,
  achievements or WDT progression, stamps saves `"CHEATS - UNRATED"`, and marks score/debrief screens unrated. A
  cheated campaign victory still unlocks the next mission (`Unrated=1`) without overwriting rated records. [Always]
  `cheats.md`, `cheats-set-before-match`

## Structures and units

Hover labels carry only a short identifier (and at most `(offline)`), while `BUILDTIP.INI` (129 entries) provides
concise sidebar descriptions. Everything a structure or unit does beyond its name is detailed below.

### New and changed units

- **Nod MCV and Mobile Sensor Array.** Nod builds a grey MCV (`NMCV`, tech 10, 1,000 strength, undeployed from Nod
  Construction Yards) and grey Mobile Sensor Array (`NLPST`, 950 credits, tech 6, deploying to `NADPSA`); GDI's sensor
  array is GDI-only. [Definitive] `rules.ini`, `definitive_credits.md`
- **Chem Spray Infantry.** Restored cut Nod trooper (`WEEDGUY`, Hand of Nod, tech 4, 300 credits, 130 strength, speed 4,
  immune to Tiberium and veins). Its 4.25-cell green splash stream (`45`/`65` elite damage) heals any Tiberium-friendly
  lifeform (`TiberiumFriendlyHeal=100` — mutants, cyborgs, fiends, visceroids, floaters, chem troopers, Umagon, Ghost
  Stalkers — automatically on guard, never auto-targeting or retaliating against them) and has a 25% chance to spawn a
  neutral baby visceroid from infantry kills (`VisceroidChance=25`). [Definitive] `chem_heal.md`, `chem-trooper-visceroid-kills`, `YRPARITY.INI`
- **Umagon and Orca Transport.** Umagon is trainable by GDI (tech 7, Barracks + Radar, 400 credits, limit 1); Orca
  Transport is buildable at GDI Helipads (tech 6, 1,200 credits, speed raised from 9 to 12). [Definitive] `rules.ini`
- **Limpet Drone proximity EMP mine.** In Definitive skirmish, multiplayer and WDT, a deployed Limpet Drone acts as an
  EMP proximity mine (`ProximityMine=yes`) instead of latching onto vehicles: any non-allied ground unit (including
  cloaked/neutral) within 1.5 cells triggers a 2-cell, 90-frame EMP disabling vehicles/structures and detonating nearby
  limpet mines (ignoring air, underground, tunnel, bridge and truce targets). Campaigns and legacy Classic/CnCNet saves
  keep the original latch-on drone. [Definitive skirmish/MP/WDT] `limpet-proximity-mine`, `unit_behaviour.md`
- **Disc Thrower and Rocket Infantry land mines.** Each carries 5 visible land mines (`MineType=LANDMINE`, `Mines=5`),
  laid via Deploy on open level ground (`LandmineRange=0.75`, 100 armor-ignoring damage). Only hostile ground vehicles
  detonate them; entering an own or allied barracks of matching side refills mines for free. [Definitive] `foot-soldier-mines-refit-cliff-jump`, `YRPARITY.INI`
- **Legless Cyborg refit.** A Cyborg or Cyborg Commando that lost its legs can enter an own or allied Hand of Nod and
  emerges walking at full health. [Definitive] `foot-soldier-mines-refit-cliff-jump`, `infantry.cpp`
- **Mammoth Mk. II independent chin gun.** Using `Tertiary=` + `TertiaryIndependent=yes`, the Mammoth Mk. II carries an
  automated `MK2Vulcan` chin gun (`Damage=5`, `ROF=6`, `Range=6`, ground-only) that tracks and fires on its own timer
  regardless of the Mk. II's main railgun target or movement. [Definitive] `tertiary-weapon`, `tertiary-independent`, `YRPARITY.INI`
- **Anti-air expansions (Banshee, Attack Cycle, Cyborg Commando).** Banshee Proton torpedoes hit air and ground with
  better homing (`ROT=6`, range 6); Nod Attack Cycle missiles (`BikeMissile`/`BikeSeeker`, `ROT=8`) and Nod Cyborg
  Commando plasma cannon (`CyCannonAA`) also engage aircraft and airborne jumpjets. [Definitive] `attack-cycle-anti-air`, `cyborg-commando-anti-air`, `YRPARITY.INI`
- **Cyborg Reaper web and Juggernaut burst.** Reaper web weapons only target unallied, non-web-immune, unheld enemy
  infantry; force-fire and attacks on vehicles, structures, cells or allies use rockets (`web-enemy-infantry-only`).
  Juggernaut burst cadence is evened out (`BurstDelay0=12`, `BurstDelay1=12`). [Always / Definitive] `web-enemy-infantry-only`, `YRPARITY.INI`
- **Stream weapons (Attack Buggy and Component Tower Vulcan).** The Nod Attack Buggy fires every 4 frames (`ROF=3`, 2
  damage via `DamageScale`/`DamageSplit` preserving total damage over time against every armor) and the Component Tower
  Vulcan fires 5 damage every 6 frames as a continuous stream. [Definitive] `warhead-damage-split`, `audit_gameplay_balance.md`
- **C4 on bridge repair huts.** Infantry with `C4=yes` (Ghost Stalker, Cyborg Commando) can plant C4 on bridge repair
  huts to demolish the connected bridge. [Always] `c4-bridge-repair-hut`
- **Montauk carrier and Mutant Soldier unification.** The subterranean Montauk (`MNTK`, 8 seats, `IsDropship=yes`) is
  Nod's delivery twin for match starts and Reinforcements. Forgotten Mutant, Mutant Soldier and Mutant Sergeant are
  unified into one **Mutant Soldier** entry (80 credits, randomizing across all three looks and voices). [Definitive] `delivered-match-start`, `reinforcements-nod`, `unit_behaviour.md`
- **Healer cadence and heroes seeing over walls.** Medic (`ROF=31`, `-20`) and Mobile Repair Vehicle (`Range=2.6`,
  `ROF=23`, `-15`) heal at a steadier cadence. Nine units carry `SeesOverWalls=yes` (`ART2`, `JUGG`, `TDARTY`, `HMEC`,
  `CYC2`, `GHOST`, `UMAGON`, `MHIJACK`, `SLAV`). [Definitive] `healer-triage-and-escort`, `heroes-see-over-walls`
- **Commandeering civilian vehicles.** Light Infantry and Engineers (`Commandeer=yes`) can take over neutral parked
  civilian vehicles (`Commandeerable=yes`) via the enter order. [Definitive] `commandeer-civilian-vehicles`

### New and changed structures

- **Buildable Light Tower and Light Post.** Both GDI and Nod can build the **Light Tower** (tech 1, 250 credits, needs
  Power Plant) and **Light Post** (`GALITE`, tech 1, 100 credits, needs Power Plant, defence tab, does not extend build
  area). Clicking/deploying a selected Light Tower steps through **6 modes** (Circle [default, tracks nearest enemy],
  Sweep North, Sweep East, Sweep South, Sweep West, Hold); its searchlight survives cloaking. Clicking/deploying an
  owned Light Post cycles **7 custom colours** plus Default (synced in MP). [Definitive] `light-tower-modes`, `w2000-light-tower-cardinal-sweeps`, `lamp-post-color-customization`
- **Sandbags, wall planning, rising walls and walls on slopes.** Sandbags are buildable by both sides (tech 1, 25
  credits, needs Barracks, crushable by tracked vehicles). Under Definitive, walls and pavement are **priced per cell**
  (concrete wall 10, pavement 5); dragging plans straight runs, `Ctrl+drag` plans boxes, and `Ctrl+click` rings the
  base with a 3-cell opening (`WALL_PLAN`). Walls rise smoothly from the ground without extending the build area, and
  concrete walls, sandbags and fences can sit on straight slopes. [Definitive] `construction_planning.md`, `wall-pavement-per-cell-price`
- **Levelling and painting pavement with Alt-remove.** Pavement (`GAPAVE`) replaced the retired Excavator: clicking
  paves 1 cell at per-cell cost, dragging levels and paints rectangles up to 16×16 cells (10 credits/levelled cell,
  `PAVE_PLAN`), paving under own structures and walls without moving them. Holding **Alt** while carrying Pavement
  switches the brush to **Remove Pavement** (no separate sidebar card). [Definitive] `pavement.md`, `pavement-alt-remove`, `pavement-under-walls`
- **Upgrade limits, auto-assignment and selling single upgrades.** `BuildLimit=1` counts Seeker Control and Drop Pod
  Node plugs across placed, building, queued and ready copies; `UpgradeQueueLimit` caps plug/tower-weapon orders to
  free host slots (`NO SLOT`). `[Options] AutoAssignUpgrades=yes` places finished turbines, Upgrade Center plugs and
  tower weapons onto the least-upgraded host automatically. In sell mode under Definitive (`UpgradeSell=yes`), clicking
  an individual Upgrade Center plug or Component Tower weapon sells just that upgrade for 25% refund and keeps the host.
  Upgrading no longer heals the host building. [Definitive / Always] `upgrade-queue-limit`, `auto-assign-upgrades-option`, `sell-one-upgrade`
- **Power plants offline, paused repairs and powered defences.** Under Definitive, Power Plants, Advanced Power Plants
  and captured dams can be switched offline (`PowerPlantToggle=yes`). Human repairs pause with a blinking wrench at 0
  credits and resume automatically when funds return (`PauseRepairs=yes`). Non-powered `Charges=yes` defences continue
  firing at low power (`ChargeThroughLowPower=yes`), while `Powered=yes` upgrades (`GACSAM`, `-30` power) properly shut
  down without power or under EMP. Laser fences no longer autocomplete beside a post under construction, and idle
  turreted defences sweep their turrets every 5–8 s (`DefenseIdleSweep=yes`). [Definitive] `power-plants-can-go-offline`, `pause-repairs`, `charging-defenses-through-low-power`, `laser-fence-no-autocomplete`, `idle_animations.md`
- **Building over own units and Firestorm wall damage.** Placing a non-wall structure on own/allied mobile units orders
  them clear (amber cells) and auto-places once open (20 s timeout). Injured Firestorm wall sections show fire, smoke,
  sparks and burn glow while hiding selection boxes, health bars and pips. [Definitive / Always] `construction_planning.md`, `firestorm-wall-no-bars`

### Tech structures and neutral objectives

- **Unsellable tech structures and capturable defaults.** Structures with `TechBuilding=yes` can be repaired but never
  sold (Hospital, Mech Bay, Mutant Hovel, Armory, Civilian Array sensor, Abandoned War Factory, plus Tiberium Spike in
  Megawealth/Reinforcements). Under Definitive, buildings with `Hospital=yes` or `Armory=yes` default to capturable
  unless `Capturable=no`. [Definitive; Spike in modes always] `tech-structures-unsellable`, `hospital-armory-capturable`
- **Tech Hospital and Tech Mech Bay.** Captured Tech Hospitals (`CAHOSP`) passively heal all owned infantry map-wide
  (10 HP every 75 frames per hospital, stacking up to 2, red cross mark, plus classic enter-to-heal). Captured Tech Mech
  Bays (renamed gas stations `ABAN16`/`CITY19`) repair all owned ground/naval vehicles map-wide (5 HP every 75 frames,
  stacking up to 2, wrench mark). [Definitive] `building.cpp`, `YRPARITY.INI`
- **Mutant Hovel and Civilian Armory.** Holding a Mutant Hovel (`CA0008`, Forgotten decal) unlocks the Mutant Soldier
  at your barracks (waived in Unholy Alliance). Holding Civilian Armories promotes newly produced units and
  Reinforcements waves: with `RankBonuses=yes`, 1–2 Armories produce **Veterans** and **3 Armories produce Elites**
  (`RankBonusesGrantedVeterancyCap=3`; `GrantedVeterancyCap=2` when `RankBonuses=no`, e.g., Horde Defence); infantry no
  longer enter Armories for promotion. [Definitive] `armory-grants-veterancy`, `rank-bonuses`, `cnc3_features.md`
- **Civilian Array threat sensor (`CASENSOR`).** Cloned from `CAARAY` into `CASENSOR` for skirmish, multiplayer and
  RMG (leaving campaign `CAARAY` a plain capturable objective). Holding it draws coloured dotted lines through shroud
  and fog from enemies attacking your structures (and fainter dashed lines to diamonds for enemies ordered within 8
  cells of your base), excluding hidden cloaked/subterranean units outside sensor coverage, shared with allies.
  [Definitive skirmish/MP] `civilian-array-sensor-clone`, `civilian_radar_threat_plan.md`
- **Abandoned War Factory (`CAOLDWF`).** Capturable ruined Tiberian Dawn factory (placed by RMG in a neutral concrete
  compound; uncapturable in Horde, Reinforcements and Disc Arena) letting its holder build **8 First Tiberium War
  vehicles** (`TD1TNK` Light Tank, `TD2TNK` Medium Tank, `TD4TNK` Mammoth Tank, `TDJEEP` Humvee, `TDM113` APC, `TDMLRS`
  MLRS, `TDARTY` fixed-barrel Field Artillery, `TDFTNK` Flame Tank), which disappear from the sidebar if lost. Excluded
  from normal AI production. [Definitive skirmish/MP] `abandoned_war_factory.md`, `field-artillery-fixed-barrel`, `rmg-symmetry-and-abandoned-war-factory`
- **Tiberium Spike (`TSPIKE`).** Loaded in every Definitive match using dedicated Tiberium Wars spike art (`CASPIK`),
  paying 225 credits on capture and 270 credits/game minute (`9` credits every 30 frames). [Definitive; also Megawealth
  & Reinforcements] `TSPIKE.INI`, `tiberium-spike-income-lowered`

### Garrisoning civilian buildings

- **43 garrisonable buildings and 8 occupier types.** Sixteen large structures hold 10 infantry, Sandberg and Son's
  holds 8, and 26 houses/shops/shacks hold 5 (`CanBeOccupied=yes`, `MaxNumberOccupants`). Eight infantry types may
  garrison (`E1`, `E2`, `E3`, `CYBORG`, `MUTANT`, `MWMN`, `MUTANT3`, `UMAGON`); occupants fire their garrison/primary
  weapon from windows at 120% range, earn experience, keep their own house in campaigns, and eject at Condition Red
  (25%) or destruction (mission-critical heroes survive building destruction, and campaign garrisoning never trips map
  triggers). [Definitive] `YRPARITY.INI`, `campaign-garrison-keeps-triggers`, `garrison-spares-mission-heroes`
- **Clearing garrisons and visual/audio feedback.** Disc Throwers and Ghost Stalkers (`Assaulter=yes`) clear enemy
  garrisons on entry. Warheads with `GarrisonDamage=` (`Fire` 20%, `Chemical` 50%, crediting kills to the firer; chem
  heals Tiberium-friendly occupants) burn/gas occupants out from outside. Occupied buildings display wall-hugging
  sandbag rings, house-coloured window barricades and roofs, roof flags (`GARFLAG`), occupant pips, window muzzle fire,
  and positional door/join/leave sounds. [Definitive] `garrison_clearing.md`, `garrison-damage-warhead`, `garrison-roof-colour-and-sound`

### Veterancy and rank bonuses

- **Universal rank bonuses and tuned veterancy.** Promotion occurs at 3× unit cost (stock 10×). `YRPARITY.INI` sets
  `VeteranCombat=0.1` (+10% damage), `VeteranArmor=0.5`, `VeteranSpeed=0.2`, `VeteranROF=0.667` and `VeteranSight=0.0`,
  and enables **`RankBonuses=yes`** so every trainable unit earns real class abilities (Infantry/Vehicles: Veteran
  `FIREPOWER,STRONGER,FASTER`, Elite `ROF,SELF_HEAL`; Aircraft: Veteran `FIREPOWER,STRONGER`, Elite `ROF`; Buildings:
  Veteran `FIREPOWER,STRONGER`, Elite `ROF,SELF_HEAL`; Harvesters/Weed Eaters gain Veteran `STRONGER` only; Jumpjets
  omit `FASTER`). Disabled in Horde Defence via `RankBonuses=no`. [Definitive] `rank-bonuses`, `YRPARITY.INI`

### Weapons, damage, weather realism and combat rules

- **Split damage, air-to-air scaling and SAM/flame fixes.** `DamageScale=` and `DamageSplit=` preserve fast-gun DPS
  across armor rounding and anger/ROF fractions. Aircraft deal 50% damage to airborne targets (`AirToAirDamage=50`).
  Flame streams require clear rising ground (`StreamNeedsClearGround`), and SAM sites track continuously while turning
  (`SAMTracksWhileTurning`). [Definitive / Always] `warhead-damage-split`, `unit_behaviour.md`
- **Ballistic, cliff, blast and bridge impact fixes.** Railgun beams and homing missiles no longer burst prematurely on
  cliffs/slopes between shooter and target; straight projectiles launch level; homing projectiles losing targets
  detonate in place; air blasts >1 level up leave ground/Tiberium/bridges alone while hitting airborne jumpjet/hover/
  levitate vehicles; low loaded Carryalls (≤100 leptons AGL) count as ground targets; overlapping EMPs keep the longest
  stun; `ImmuneToEMP=no` overrides `IsCoreDefender`; `MinDamage=0` permits zero damage; exact double-precision `Verses=`
  parsing prevents rounding loss; animations use their own `Warhead=`; firepower bonuses scale railgun `AmbientDamage`.
  In `26.12.18`, **falling elevated bridge sections kill infantry and deal 75% max-strength damage to vehicles
  underneath**. [Always / Definitive] `railgun-beam-over-slopes`, `homing-shots-over-cliff-edges`, `bridgeimpact.h`, `emp-stun-longest-wins`, `verses-keep-damage-point`
- **Weather realism mechanics.** Under Definitive with Active weather enabled (`weathersurface.h`, `weatherwind.h`,
  `YRPARITY.INI`):
  - **Shifting wind (26.12.18):** Synchronized wind turns with weather fronts, drifting veinhole/toxic gas clouds across
    cells (`WindGasDriftScale=100`, damaging occupants along their path), biasing fire spread, and deflecting unguided
    arcing shells (`WindBallisticDrift=100`).
  - **Rain, mud, snow, storms and moonlight:** Rain weakens and shortens fires up to 7× (dousing burning trees), washes
    out gas clouds (`RainGasWashoutPercent=50`), and cuts sight (`HeavyRainSightPercent=85`); wet mud
    (`MudWheelSpeedPercent=82`) and deep snow/blizzards (`BlizzardOffroadSpeedPercent=78`) slow off-road ground units;
    dust storms cut sight to 60% and blizzards to 45% while penalizing aircraft (`BlizzardAirPenaltyPercent=20`);
    moonless nights cut sight (`NightSightPercent=85`) and spoil non-homing aim modulated by the 8 moon phases, partly
    countered by nearby artificial lights (`LightCountersNightPenalty=75`); ion storms boost Tiberium growth/spread to
    140% and ground aircraft (triggering AI aircraft RTB); dry lightning can ignite flammable trees. [Definitive]
    `rain-weakens-fires`, `moon-night-accuracy`, `weathersurface.h`, `weatherwind.h`

### Spies and information

- **Trainable Chameleon Spy and RA2-style infiltration.** Nod trains the Chameleon Spy (`CHAMSPY`, tech 6, Hand of Nod
  + Tech Center, 700 credits). Infiltrating an enemy radar blacks out radar for 45 s (675 frames) and shares vision
  until the radar is sold or captured; infiltrating power cuts output for 30 s (450 frames); infiltrating a refinery or
  silo steals 50% of credits up to 5,000 (announcing `"Credits stolen."` to the victim and `"Enemy credits stolen."` to
  the spy's owner); infiltrating a GDI Upgrade Center secretly hijacks its next Ion Cannon to strike itself (and
  disables any Threat Rating Node). Selecting an infiltrated structure reveals factory progress, credits, superweapon
  charge and blackouts (shared with allies); capturing a structure sheds spies. Allied viewers always see friendly spies'
  real art and name (`#207`). [Definitive] `chameleon-spy.md`, `spy-infiltration-effects`, `spy-ion-cannon-hijack`, `spy-theft-message`

### Economy, Tiberium, veins and the map

- **Organic Tiberium, 3-stage Tiberium flora and Blue Tiberium explosions.** In Definitive skirmish/MP, Tiberium grows
  and spreads continuously one cell at a time (campaigns use reworked stepped passes). Twenty-five tree types mutate
  near Tiberium through **3 stages**: blighted (`TI`), crystallized (`TC`, seeding Tiberium), and Riparius blossom
  trees. In `26.12.18`, **Blue Tiberium explosions** chain-react rapidly (4–16 frames), throw explosive shards, and
  scale blasts up to 3 cells when `TiberiumExplosive=yes` vehicles carrying Blue Tiberium are destroyed. Veins grow
  across slopes up to `VeinholeSlopeReach=2`, Tiberium never spreads onto trees/monoliths, animation-planted Tiberium
  grows, gas visceroids spawn only from infantry/crewed vehicles, and Tiberium Silos store `120` bails (stock 60;
  refineries stay 80). [Definitive / Always] `tiberium.cpp`, `blue-tiberium-explosions`, `veins-grow-on-slopes`, `veinhole-slope-reach`
- **Fair starting armies.** Starting units are dealt from a shuffled per-side bag so every player of a side begins with
  an identical roster. [Definitive; Reinforcements fallback always] `scenario.cpp`

### Build queues and production

- **Per-factory queues, shared yard/helipad queues and mirrored production.** Under Definitive, **Multiple build
  queues** is **on by default** (and optional in campaigns via `[Options] CampaignBuildQueues=yes`). Each Barracks and
  War Factory owns a permanent numbered queue tab (up to **24 per kind**, `BuildQueue::MAX=24`, up to 30 queued units
  each; stock 4), and selecting 2–8 own Barracks or War Factories mirrors production, hold and cancel orders across all
  of them. Construction Yards share **1 Structure queue and 1 Defence queue** (5 deep each, building in parallel, sped
  up by extra yards); Helipads share **1 Aircraft queue** (capped to **1 pad aircraft per owned helipad**,
  `one-aircraft-per-helipad`). [Definitive] `build-queue-per-factory`, `build-queue-numbers`, `one-structure-queue`, `one-aircraft-queue`, `mirrored-factory-production`, `one-aircraft-per-helipad`
- **Batch orders, cancellations, prerequisites and held units.** `Shift+left-click` queues 5 units; `Ctrl+right-click`
  cancels up to 5 queued/held copies (`sidebar-ctrl-cancel-batch`); `Shift+right-click` cancels the whole queue. Losing
  the last structure a unit or building requires revokes the cameo and refunds queued orders (`PrerequisitesRevoke=yes`).
  Captured/dual-faction prerequisite factories stay on the build list past the first copy (`unholy-alliance-factory-cards`).
  Blocked finished units wait in the factory instead of immediately refunding, timing out with a refund after
  `HeldUnitTimeout=60` game seconds for human players under Definitive. Losing a factory mid-queue restarts remaining
  queued items cleanly, and production above the match tech level is rejected. [Definitive / Always] `shift-click-queue-five`, `sidebar-ctrl-cancel-batch`, `tech-lost-with-its-structure`, `held-unit-timeout`

### Super weapons and support powers

- **Seven three-level support powers.** GDI gains **Dropship Reinforcement** (Tech Center, 1,200), **Air Raid**
  (Helipad, 600) and **Radar Scan** (Radar, 150); Nod gains **Rapid Deployment** (Radar, 900, Subterranean APC), **Air
  Raid** (Helipad, 600), **Radar Scan** (Radar, 150) and **Seed Tiberium** (Tech Center, 500, Harpy seeding Riparius).
  Each power automatically upgrades at `10,000` and `30,000` match score (stronger/wider raids, tougher drop units,
  8/9/10-cell Radar Scan shroud reveal with travelling house-coloured wave, 2/3/4-cell Seed radius). Target prechecks
  run before payment with credit and recharge refunds on failure; unaffordable powers grey out; craft arrive from the
  owner's start side and depart off-map when finished; Air Raid, Seed Tiberium and Radar Scan hold during active ion
  storms; Support Dropships can be shot down in flight but are shielded while landed and unloading. Drop Pods and EM
  Pulse are excluded from rival superweapon alerts (`ShowInAlertList=no`). Dedicated HD cameos replace the old
  placeholders. [Definitive; lobby rule Support powers] `plan-support-powers.md`, `support-power-levels`, `support-power-prechecks-refunds`, `radar-scan-reveal-wave`, `alert-list-tactical-powers`

### Classic and CnCNet rulesets (legacy saves)

- **CnCNet Veteran Balance Patch v2.50 (`CNCNET.INI`).** Preserved verbatim (with 3-line header) for loading legacy
  CnCNet saves: +20% veteran combat/armor/speed/ROF at 3.5× cost, elite weapons/abilities across hero and vehicle
  rosters, Stealth Tank wood armor/turret, heavy-armor Tick Tank and Obelisk, 5-cell Waste Facility/pavement radius,
  upgraded Medic burst, and 7-entry crate table (Drop Pod, ICBM, Armor, Cloak, Speed, Veteran, Firepower). [Legacy
  CnCNet saves] `CNCNET.INI`

## Orders and unit behaviour

### Orders and persistent stances

- **Four persistent unit stances.** Replaced the standalone Hold Ground toggle with four persistent stances for armed
  ground units (`code/stance.h`): **Guard** (default; engages enemies in range including unarmed structures outside
  campaigns, returns fire, keeps guard leash), **Aggressive** (`Alt+G`; hunts enemies in sight, prioritizes
  vehicles/aircraft/defences over infantry over structures, ignores trigger-watched mission objectives), **Hold Ground**
  (`Alt+H`; stays put, shoots enemies in range including unarmed structures outside campaigns, never scatters, yellow
  `H`), and **Hold Fire** (`Alt+F`; never auto-fires or retaliates, manual attacks work, `F`). Stances survive move and
  attack orders; **Stop** resets to Guard and holds non-harvester ground units in place (`StopGuardsInPlace=yes`).
  [Definitive] `unit-stances`, `stop-holds-position`, `aggressive-stance-priority`, `guard-stance-engages-structures`
- **Attack-move, Reverse move, Scout and Prone hold.** **Attack-move** (`Alt+A`) sends armed ground units patrolling to
  a point, fighting enemies along the way (including zero-listed-damage weapons like Flame Tank, Reaper and Ghost Stalker)
  and ending on Guard (`PatrolGuardsOnArrival`). **Reverse move** (`Alt+D`) backs armed Drive and Mech vehicles rear-first
  at 75% speed with a 22.5° forward fixed-gun arc. **Scout** (`Alt+S`) sends selected combat units exploring unseen
  ground and stale fog (local move orders, not saved). **Prone hold** (`Alt+P`, `PRONE_HOLD`) pins infantry prone or
  releases them. [Definitive] `attack-move-and-hold-ground.md`, `reverse-move.md`, `unit_behaviour.md`

### Movement, wheeled turning, cliff leaping and fire on the move

- **Vehicles and infantry fire on the move.** Turreted player vehicles fire while moving at full speed; fixed-gun
  vehicles fire within 22.5° ahead and Tick Tanks within a 45° turret arc (half-cell moving scatter, 25% instant-hit miss
  chance; homing/beam/bomb/<2-cell weapons exempt; `MoveDropsTarget` prevents chasing out of range). Armed player
  infantry briefly pause to snap a shot on move orders when an enemy is in range and damageable (`InfantryFireOnMove`).
  [Definitive] `unit_behaviour.md`, `infantry-fire-on-move`
- **Wheeled racing-line turning and Motorcycle locomotor.** `BGGY`, `TRUCKA`, `TRUCKB`, `BUS`, `PICK`, `CAR` and `WINI`
  default to `WheeledLocomotionClass`, while `BIKE` uses `MotorcycleLocomotionClass` (`26.12.18`). Wheeled vehicles cut
  90° corners on a single wide arc without slowing, pivot around front wheels on stationary turns instead of spinning in
  place, and execute close reverse-turns or adjacent-cell forward U-turns; motorcycles never reverse and lean into turns
  while cars roll outward with Smooth turning. [Definitive] `wheeled-car-mode-default`, `wheeled-racing-line-motorcycle`, `wheel.cpp`, `motorcycle.cpp`
- **Cliff leaping integrated into A*.** Under Definitive (`CliffLeap=`), Attack Cycles and Hover MLRS (`down`, up to 4
  levels; Hover lands on water with splash) take a run-up, drop with dust/sparks and recover from 30% speed, while the
  Cyborg Reaper (`both`) crouches 15 ticks and springs up or down cliffs. A* expands directed cliff-leap edges up to 4
  cells horizontally, taking shortcuts saving ≥10 cells over ramps at 2% non-fatal landing damage. Separately, clicking
  below a cliff edge 10 times with a foot soldier sends them jumping off (`[Developer] CliffJump`, default on).
  [Definitive] `cliff-leap`, `cliff-leap-astar-routing`, `cliff-leap-motion`, `foot-soldier-mines-refit-cliff-jump`
- **Organized 4-tier group formation and Tiberium avoidance.** Holding the order button 0.3 s over open ground previews
  destinations (`MovePreview=yes`), and `GroupMoveFormation=yes` arranges mixed groups into 4 deterministic role tiers
  (heavy assault front, skirmishers, infantry, long-range/utility rear). Tiberium-vulnerable infantry route around small
  patches (`AvoidTiberium=yes`, `TiberiumPathCost=3.0`) and step off Tiberium when idle. [Definitive] `group-move-preview`, `organized-group-move-formation`, `tiberium-avoidance`
- **Responsive driving, hovercraft, jumpjets, tunnels and EMP recovery.** Drive units continuously re-check moving
  destinations (`ContinuousDestinationCheck`), halt cleanly on straight tracks (`InstantStraightTrackStop`), keep chase
  momentum without braking between spots (`Chase_Momentum`), re-path blocked cells after 15 frames (`BlockagePathDelay`),
  retry blocked same-zone paths up to 10 times (`blocked-path-retries`), open friendly gates up to 12 steps ahead
  (`AnticipateGates`), and yield/reroute at tunnel mouths (supporting >128 tunnels and coupled train cars). Hovercraft
  glide while firing (`PreserveGlideOnFire`), slide while turning (`HoverMoveWhileTurning`), and settle on land only
  after 5 quiet seconds (`RestsOnGround`). Idle jumpjets hover near known enemy structures (`JumpjetHoldsNearStructures`).
  EMP-stunned vehicles, cyborgs and aircraft resume their active move, patrol, dig or leash orders when stun ends
  (`emp-stun-move-recovery`). [Definitive / Always] `unit_behaviour.md`, `blocked-path-retries`, `emp-stun-move-recovery`

### Targeting, chasing and guarding

- **Smart chasing, crushers, retaliation and defences firing on structures.** Ground units drop terrain-unreachable
  targets after 12 s (`ApproachGiveUpFrames=180`), re-plan firing spots against moving targets (`ApproachReplanChase`),
  hold player attack orders past jams (`PlayerAttackKeepsTarget`), follow merged visceroids, and keep guard posts with
  weapon+4-cell leashes (`GuardLeash`). Player crushers auto-crush enemy infantry within `Crush=` cells on attack orders
  (`PlayerAutoCrush=yes`, except Hold Ground/Hold Fire). Free player units always fight back when hit (`Player_Answers_Fire`),
  and units engage hostile unallied Tiberium lifeforms (`tiberium-lifeforms-hostile`). Outside campaigns, armed
  structures, garrisons and deployed Artillery/Juggernauts/Tick Tanks auto-fire at seen enemy structures after units,
  aircraft and defences (`defences-fire-at-structures`). Area-guard units chase new targets directly. [Definitive / Always]
  `unit_behaviour.md`, `crushers-run-over-infantry`, `units-fight-back`, `defences-fire-at-structures`

### Engineers and healers

- **Smart multi-engineer dispatch (`26.12.18`).** Ordering 2+ Engineers onto a structure sends only the exact quota
  needed (1 normally, or exact wear-down + capture count under Multi-Engineer), fans surplus Engineers onto visible
  same-category targets within 8 cells (with route uncrossing), holds leftovers (peeling 1 backup on repeat clicks),
  cancels redundant inbound allied Engineers on completion, and turns away Engineers reaching intact bridges or
  full-health structures. Engineers can also capture allied neutral/passive campaign objectives. [Definitive / Always]
  `smart-multi-engineer-dispatch`, `engineerdispatch.h`, `campaign-tech-capture-and-rules`
- **Healer triage and persistent escort (`26.12.18`).** Medics and Mobile Repair Vehicles run multi-occupant cell triage
  with `ConditionRed` emergency preemption and Tiberium hazard avoidance. Healers escort on Attack, Attack-Move and
  Patrol orders, survive combat re-micro via `EscortCohort`, trail 3 cells behind the threat centroid, support `Ctrl+Alt`
  persistent leader shadow escort, and on Guard walk out to patients within `HealerGuardRange=6` before returning to
  their post. [Definitive] `healer-triage-and-escort`, `healertriage.h`

### Transports, aircraft and service depots

- **Passenger roster and selective disembark (`26.12.18`).** Selecting an own transport, commandeered vehicle or
  occupied garrison shows up to 12 passenger cards in boarding order above the command bar; clicking ejects that
  passenger (`EJECT_PASSENGER`), and `Shift+click` ejects all ready passengers of that type. Delivered transports nudge
  idle allies aside and retry unloading every second on all sides; passengers boarding on bridges survive unloading.
  [Definitive / Always] `passenger-roster-selective-eject`, `montauk-transport-unloading`, `passenger-boards-on-bridge`
- **Aircraft orders, hovering and Carryalls.** Aircraft accept queued movement orders (`aircraft-queued-moves`), route
  to free helipads/airstrips or wait when ordered onto a busy pad (`aircraft-busy-dock-order`), hover over water instead
  of landing (`aircraft-water-hover`), reveal once per cell (`AircraftLookPerCell`), fire while moving
  (`AircraftFireWhileMoving`), drop unfirable targets (`AircraftGiveUpFrames`), and honour `Cloakable=yes`. Carryalls
  drop toted vehicles in place when clicked (`carryall-drops-in-place`), separate vehicle cargo from infantry passengers
  (`#213`), refuse boarding while docked or carrying (`#206`), and preserve carried vehicle turn rates. [Definitive / Always]
  `aircraft-queued-moves`, `aircraft-busy-dock-order`, `aircraft-water-hover`, `carryall-drops-in-place`
- **Service Depot waiting lines.** Vehicles ordered to a busy Service Depot join a waiting line clear of the pad ring
  (`DepotLineFrame` order), tolerating brief low power and resuming repairs automatically. [Definitive] `service-depot-waiting-line`, `service-depot-join-busy-line`

### Harvesters

- **Drive-distance and value-per-bail field selection.** Within the active field (`TiberiumNearScan=6`), Definitive
  harvesters pick the nearest reachable cell by real drive distance (1/4 refinery bias, skipping >12-cell detours around
  cliffs). When switching fields (within 24 cells of the old field or nearest refinery), patch richness is ignored; the
  harvester minimizes `100 × trip / kind_value` (drive + 2× return + 30-cell harvest allowance divided by credit value
  per bail: Riparius 25, Aboreus 30, Vinifera 40, Cruentus 70) and rejects drives exceeding 1.4× scan radius. Far scans
  (`TiberiumFarScan=48` and map-wide) also use real drive paths and penalize congested tunnels. [Definitive]
  `harvkind.h`, `foot.cpp`, `unit_behaviour.md`
- **Silo waiting, refinery queues, yielding and proportional scatter.** Human players and new skirmish/Horde AI
  harvesters hold their loads when silos are full, parking at least 3 cells clear of refinery pad lanes until storage
  opens (Weed Eaters, campaign/classic AI and legacy Classic/CnCNet saves unload with overflow lost). Harvesters pick
  less-crowded refineries (`HarvesterQueuePenalty`), queue around structures, unload in 90 frames (84 for Harvester/Weed
  Eater), ask standing allies in their next 2 cells to make way, auto-seek when Tiberium regrows (`HarvesterAutoSeek`),
  scatter carried Tiberium types proportionally on death (`#267`), and suppress under-attack warnings when no attacker
  exists (`#274`). [Definitive / Always] `harvesters-wait-for-silo-room`, `ai-silo-storage`, `harvester-scatters-carried-tiberium`

### Selection and stealth

- **Smart drag-box selection and stealth rules.** Drag boxes skip harvesters by default (`BoxSelectSkipsHarvesters=yes`)
  and exclude types flagged `FilterFromBandBoxSelection=yes` when mixed with other units (`FilterBandBoxSelection=yes`,
  overridden by `Alt`). Empty drag boxes preserve current selection, and `Shift+click` never issues orders. `CloakStop`
  decloaks moving units (`#216`), units cannot recloak under enemy sensors (`#220`), walls block ground sight
  (`WallsBlockSight=yes`), and high-ground sight bonuses seed from true elevation (`#106`). [Always / Definitive]
  `box-select-skips-harvesters`, `filter-band-box-selection`, `empty-drag-box-keeps-selection`, `walls-block-sight`

## Computer player

Skirmish and multiplayer computer players under Definitive run a **9-stage Skirmish AI Overhaul** (`26.12.14`–`26.12.17`,
leaving campaign mission AI unchanged).

### Levels, money and AI files

- **True three-tier difficulty and clean AI files.** Computer seats play their chosen level (`Easy`, `Medium`, `Hard`;
  `MultiplayerAICM=150,50,0`, `AIHateDelays=4050,4500,5400`, `MinimumAIDefensiveTeams=2,2,3`). Loose `AI.INI` and
  `AIFS.INI` fix broken GDI defence pool teams (`SkirmishGroup=-1`), enforce faction/factory/power prerequisites, keep
  the Abandoned War Factory out of normal AI production, and reject invalid spawner seat handicaps (`< -1` or `> 2`).
  [Definitive / Always] `ai_review.md`, `ai-gdi-pool-teams-fill`, `release-261216-playtest-fixes`

### Playing styles, named commanders and cross-match habits

- **Six playing styles.** Every computer seat runs one of 6 styles (`Balanced`, `Rusher`, `Turtle`, `Guerrilla`,
  `Steamroller`, `Urbanist`, or `Random`) shaping opening deadlines, wave composition, target priority, expansion,
  defence density and garrison/tech appetite. [Definitive skirmish/MP/WDT] `aistyles.h`, `ai_review.md`
- **Twelve named commanders and text chatter.** Skirmish and WDT matches seat named commanders (**6 GDI**: Col. Traynor,
  Cdr. Mercer, Maj. Novak, Col. Sundiata, Lt. Col. Reyes, Cdr. Halvorsen; **6 Nod**: Brother Malachi, Sister Vesper,
  Brother Drakov, Cdr. Gideon, Sub-Cdr. Kael, Gen. Moros; randomly assigned in skirmish, fixed per territory in WDT).
  Observers see each computer's difficulty and style, EVA/CABAL name defeated commanders, and optional presentation-only
  style/faction text chatter (`[Options] AIChatter=yes`, max 8/house, ~3 min cooldown) adds personality. [Definitive]
  `ai-commander-profiles`, `announcer-names-defeated-commander`, `aichatter.h`
- **Cross-match habit memory (`COMMANDERS.INI`).** In single-player skirmishes (≥10 game minutes) and WDT battles with
  `[Options] RememberHabits=yes`, commanders remember only what they actually saw of your play (attack timing, unit
  mix, approach vector, early harvester raids, expansion speed, superweapons) and gently nudge early match preparation
  (capped at 10%/20%/30% across 1/2/3+ matches; Hard 100%, Medium 50%, Easy 0%; fades after 4 in-match sightings).
  Viewable and resettable in the **Commander Dossier** (`Statistics -> COMMANDERS`). [Single-player skirmish & WDT]
  `ai-commander-profiles`, `aiprofile.h`, `shellcommander.cpp`

### Scouting, search and seen-only vision

- **Dedicated scouting and saved AI memory (`AIMEMORY`).** Computers dispatch dedicated early scouts (exempt from
  attack/defence/KOTH recruitment) to check map starts nearest-by-ground first, escalate to hover/air scouts after 2
  losses, send a second look past walls or a sensor after stealth bases, search secondary Tiberium fields, and sweep
  unseen base pockets before declaring a base gone. All **9 AI memory blocks** (`SRCH`, `ATCK`, `ARMY`, `SGHT`, `KNOW`,
  `LERN`, `TACT`, `BASE`, `PROF`) persist across saves (`AIMEMORY` stream, `0x000248`). [Definitive skirmish/MP]
  `ai-search-record`, `ai-memory-kept-across-save`, `aisearch.h`
- **Strict seen-only intelligence (`AIKnow`).** Enemy trigger counts, power/money estimates, last-seen targeting,
  shot-origin reveals, danger heatmaps, Limpet targets and all superweapons (Ion Cannon, Multi-Missile, Chem Missile,
  Air Raid, Drop Pods, Hunter-Seeker, EMP) use only what the AI and its allies have observed. [Definitive skirmish/MP]
  `ai-knows-only-what-it-found`, `aiknow.h`

### Base defence, gathered armies and within-match learning

- **Measured base defence and harvester flight.** Nearby attacks count as one incident answered by a proportional group
  (≤50% free army unless Construction Yard or factory is hit) using only units dealing ≥50% damage against the attacker's
  armor. Raided harvesters flee home with 2 guards and resume once clear without stalling attack waves. Computer defences
  and deployed artillery engage enemies across full weapon range, not just sight range. [Definitive skirmish/MP & Horde]
  `ai-base-defence-incidents`, `ai-defence-armour-check`, `ai-harvester-flight-attack-lock`, `ai-defences-fire-in-range`
- **Gathered armies and per-house attack scoring.** Trigger weights track per-house value destroyed vs lost, accelerate
  production when spare credits climb (`1,500`–`8,000`), and enforce style/difficulty first-wave deadlines. Teams rally
  at home, stage ~25 cells from the target (splitting >12 units across routes), wait for ~70% arrival, check seen
  defence strength, advance together in 7-cell hops with mobile sensor escorts against stealth, and focus defences ->
  factories -> economy -> Construction Yard (Steamroller targets the yard early). [Definitive skirmish/MP]
  `ai-waves-gather`, `ai-waves-fight`, `ai-attack-signal-spend-deadline`
- **Within-match adaptation (`AILearn`).** Shifts trigger weights (50%–200%) toward counters for whatever kills its
  units (Easy 25%, Medium 50%, Hard 100% learning rate) and reinforces heavily attacked base approaches with defenders
  and up to 2 extra towers. [Definitive skirmish/MP] `ai-learns-within-match`, `ailearn.h`

### Tactical powers, retreat, base resilience, expansion and silos

- **Tactical powers and retreat.** Computers fire EMP at ≥1,500-credit enemy clusters avoiding allies, toggle Firestorm
  Defense when threats come within 5 cells (off after 120 quiet frames), Radar Scan walled/unknown starts and stale
  bases, synchronize Hard attack waves with superweapons, retreat wounded aircraft/fast raiders (<35% HP) and
  outnumbered slow units (<40% HP), group strike aircraft away from heavy AA, and RTB aircraft on ion storm warning
  (`IonStormAutoRTBAI=yes`). [Definitive skirmish/MP] `ai-tactical-powers-and-retreat`, `aitactics.h`
- **Base resilience, paving, expansion, silos and veinhole answers.** Computers interrupt non-power builds (<85%) to
  restore lost power, reflex-sell engineer-threatened structures (Medium/Hard), rebuild a lost yard once, keep 3-cell
  factory exits clear, scale harvesters to ore distance (up to 3/refinery, max 8; Easy max 2), pave against subterranean
  raids, creep toward secondary fields and expand via escorted MCV. Since `26.12.17`, skirmish AI and Horde defenders are
  bound by **Tiberium storage** and build up to **10 silos** whenever free storage falls below 2 harvester loads.
  Computers also dispatch 3–6 direct-fire vehicles to kill harmful veinholes (`AIVeinThreat`), finish Component Towers
  placed on own walls, and keep unsold walls in their base plan during fire-sales. [Definitive skirmish/MP]
  `ai-base-resilience-and-layout`, `ai-silo-storage`, `ai-veinhole-answer`, `ai-wall-tower-on-wall`

### In the game modes and AI fixes

- **Mode-aware computer behaviour and bug fixes.** Megawealth/tech engineers capture cash-producing tech structures at
  any health (`d6c7d6a3`); Reinforcements AI plays both GDI and Nod and holds drop zones cleanly; Sole Survivor AI moves
  inside the Shrinking Zone and fires crate superweapons at clusters; Firestorm CABAL AI never calls Nod subterranean
  drops. Upstream AI fixes prevent human houses from raising AI-trigger teams, keep computer healers on allied targets,
  rate anti-air secondary weapons, stop deployed structures without `UndeploysInto=` from self-selling, fix empty
  defence picks, and send raise-money AI to hunt when no base node remains. [Definitive / Always]
  `orbital-drop-computer-garrisons-hold`, `computer-healers-keep-targets`, `ai-anti-air-secondary`, `ai-raise-money-no-node`

## Campaign

### Operations map, briefing and mission record

- **Holotable Operations Map for Tiberian Sun and Firestorm.** Mission selection (titled **OPERATIONS MAP** for GDI and
  **DIRECTIVE MAP** for Nod) runs on the 3D holographic Earth using refitted coastlines and shared territory boundaries
  (`Shell\CAMPAIGNMAP.TXT`: 78 stages, 877 rings, 83 target reticles). Since `26.11.8`, **Firestorm campaigns also show
  the operations map** after won missions (`[Options] FirestormMissionMap=yes`), restoring Westwood's cut
  `[GDIBRIEF02]`–`[GDIBRIEF09]` and `[NODBRIEF02]`–`[NODBRIEF09]` text briefings from `MAPSEL01.INI`. The map turns
  calmly in a single smooth move (`1.2 s`–`6.5 s`; GDI 18 frames Hammerfest directly), displays the side's emblem beside
  the title, loops silent briefing video previews (including Firestorm and triggered feeds), plays `MAPS`/`FSMAP`, and
  provides a **MAIN MENU** button (`Esc`) that records the shown mission as the campaign resume point. [Always]
  `holotable-briefing-operations-map`, `operations-map-calm-turn`, `operations-map-emblem-and-lines`, `firestorm-mission-map`, `campaign-map-refit`
- **Mission briefing, debrief and mission record continuations.** The holotable briefing lets players go back before
  launching, loops silent briefing art, and opens each mission with its own `[Basic] Theme=` song first. Replaying any
  mission from the campaign mission record (which tracks rank, medal, time and difficulty in `CAMPAIGN.INI`, ordered
  chronologically by the mission branch graph rather than filename number) now **continues the campaign from that
  mission** on victory through the debrief, operations map and next mission (`mission-record-replay-leads-on`). A lost
  mission's debrief offers **MAIN MENU**, **LOAD GAME**, and **RETRY MISSION**, and player casualties always appear on
  the left in the player's side colour (`#273`). [Always] `mission-record-replay-leads-on`, `mission-failed-load-save`, `campaign-list-order`, `holotable-score-cards`
- **Saved Campaigns and Cutscene Archive.** The Campaign page lists 7 entries (`GDI TS`, `Nod TS`, `GDI FS`, `Nod FS`,
  `SAVED CAMPAIGNS` [`L`], `CUTSCENES` [`C`], `BACK` [`B`]). Single-player Save/Load/Delete screens split into separate
  `CAMPAIGN` and `SKIRMISH` tabs, and `CUTSCENES` opens the **Campaign Cutscene Archive**, unlocking intros, briefings,
  transmissions, victories and endings per completed mission with duration, caption status and HD MP4 indicators.
  [Always] `campaign-cutscene-archive`, `save-lists-by-kind`, `shellcutscenes.cpp`
- **Dropship loadout screen polish.** The pre-mission Dropship loadout screen queues `DSHPLOAD` (falling back to `MAPS`),
  prints `PRESS SPACE TO LAUNCH` on full redraw, and clears the theme on exit. [Always] `dropship-loadout-ui-music`

### Cutscenes, transmissions and loading screens

- **Native HD MP4 cutscenes and transmissions.** `mp4movie.cpp` plays rerendered HD MP4 cutscenes from
  `cutscenes\Rerender\` via Media Foundation (falling back to VQA) alongside upscaled menu clips in `cutscenes\_Upscale\`.
  In-mission transmissions fit HD clips within 60% of the battlefield without stretching past native resolution; pressing
  `Esc` in solo play pauses on the last frame with **REPLAY** and **RESUME**, and the end-screen faction emblem remains
  crisp over a clean wireframe grid. Two patched campaign maps (`NOD1A.MAP`, `NOD5A.MAP` in `SUNFIRST.MIX`) restore
  in-game movie playback for `NOD01_SB` and `NOD02_SB`. VQA decoding is hardened against malformed chunks/palettes.
  [Always] `gen-mp4-cutscenes-and-hud-viewport`, `transmission-window-fixes`, `vqa-decoder-hardening`
- **Campaign intro, side and loading screen modding hooks.** `BATTLE.INI` supports `IntroMovie=` (and main menu `INTRO`
  plays both distinct side intros before `SIZZLE1.VQA`) and presentation-only `Side=`. Scenarios support `[Basic]
  SidebarSide=` (decoupling sidebar art/UI colors from country and speech side, saved across loads), `[Basic]
  ScorePlayerColor=` / `ScoreEnemyColor=`, and resolution/house-aware `[LoadingScreens]` in `UI.INI` and campaign maps.
  [Always] `campaign-intro-movie`, `added-side`, `added-sidebarside`, `loading-screens`

### Definitive rules, triggers and mission fixes

- **Campaign-safe Definitive rules.** Campaigns always play Definitive (with stepped Tiberium passes, latch-on Limpet
  Drones, original campaign AI without skirmish styles/habits, and Guard/Hold Ground leaving unarmed structures to
  direct orders). Single-player campaign `[Options] CampaignBuildQueues=yes` enables per-factory queues in missions;
  single-player `[Cheats]` apply at frame 0; stock `CAARAY` is a plain capturable objective again (`CASENSOR` holds the
  skirmish threat sensor); garrisoning civilian buildings never trips `destroyed`/`entered` triggers and spares
  mission-critical heroes on building collapse; Engineers can capture allied neutral/passive objectives (fixing GDI 3B
  Train Station). [Definitive campaign] `campaign-civilian-array-capture`, `campaign-garrison-keeps-triggers`, `garrison-spares-mission-heroes`, `campaign-tech-capture-and-rules`
- **Firestorm and trigger fixes.** Edition-added teams live in `[TeamTypesAfterMap]` so Firestorm index-based team
  scripts work again (fixing FS Nod 1/2/6 and FS GDI 5/7/8); CABAL stays hostile in FS Nod 09 (*Core of the Problem*);
  FS GDI 06 runs stock triggers. Scripted non-`Autocreate` teams can target unseen units, campaign aircraft can fire
  from unrevealed ground, team missions pick only placed buildings and end attacks on destroyed targets, `Enable Trigger`
  preserves running `Elapsed Time`/`Random Delay` timers (`EnableTriggerKeepsTimer=yes`), `TEVENT_BUILDING_EXISTS` counts
  placed buildings only, scripted input locks block hotkeys/beacons/placement and restore cursor/buffer cleanly on load,
  map `[Lighting]` stays anchored under the day/night clock, `[AI] AIOneHarvesterInSingleplayer=yes` is configurable,
  and `[Debug] MissionTrace=yes` logs every trigger firing and speech queue decision. [Definitive / Always]
  `firestorm-team-numbers`, `cabal-final-mission-enemy`, `enable-trigger-keeps-running-timers`, `building-exists-placed-only`, `no-hotkeys-while-input-locked`, `mission-trace-log`

## World Domination Tour and maps

### World Domination Tour

- **Global 12-theatre, 360-territory campaign.** Expanded from 2 continents / 60 territories to **12 theatres × 30
  territories = 360 territories** (`WDTRULES.INI`, `Shell\WDTMAP_V2.TXT`: 2,229 coast-fitted rings; backward-compatible
  with legacy 60- and 90-territory `WDT.INI` saves). The 12 theatres are North America (`NA`), Europe (`EU`), East Asia
  (`AS`), Arctic (`AR`), Latin America (`LA`), North Africa (`NF`), Sub-Saharan Africa (`AF`), Middle East (`ME`),
  Central Asia (`CA`), Russia (`RU`), South Asia (`SA`) and Oceania (`OC`). Six battle profiles span the globe: **Border
  Skirmish** (120), **Low-Tech Recon** (84), **Ion Blackout** (48), **Strike Force** (48), **Mutated Hazard** (36) and
  **Capital Siege** (24). [Always] `wdt-global-tour`, `wdt-tour-screen.md`, `WDTRULES.INI`
- **Holotable globe, faction emblems and restored audio.** Opens on the 3D holographic globe (with Equal Earth
  projection including Antarctica on flat fallback), framed per theatre with `F1`–`F12` or `Page Up`/`Page Down` and
  drag/wheel controls. Contested fronts hatch **green** for GDI pressing and **violet/red** for Nod pressing; top-left
  shows the active side's emblem beside the title (`tour-emblem-title`). Hovering territories plays restored `WDTVOX.MIX`
  voice lines and `MAPSEL.INI` SFX alongside `FSMAP`/`MAPS` music; main menu preview falls back to VQA if MP4s are
  absent. On-demand preview generation limits renders to hovered/selected, active front and in-view theatre maps.
  [Always] `holotable-tour`, `tour-emblem-title`, `wdt-territory-voices`, `wdt-equal-earth-map`
- **Named commanders, AI styles and 10 optional challenges.** Every territory defines `CommanderGDI=`, `CommanderNod=`
  and `Style=` across all 6 AI styles (2v2 Capital Siege assigns an allied commander and two enemy commanders) and feeds
  cross-match commander habit memory. Every territory also assigns one of **10 optional challenges** (`Blitz` 38,
  `FewLosses` 38, `Elite` 37, `IronWall` 37, `Tycoon` 36, `NoDefences` 36, `KillCount` 36, `Exchange` 35, `Frugal` 35,
  `GroundWar` 32), announced at battle start, persisted in saves, tracked in `WDT.INI [Tour] Challenges=` and shown on
  theatre cards, score screens and W3N news. Tour RMG maps validate start reachability and preserve snow ice. [Always]
  `wdt-tour-commanders`, `wdt-tour-challenges`, `rmg-tour-and-ice`

### Random map generator, symmetry and terrain sets

- **Revision 10 generator with symmetry, half-height plateaus and Abandoned War Factory.** `RMG_OUTPUT_REVISION` is now
  **`10`** (`code/mapgen.h`). Adds layout symmetry (`[RandomMap] Symmetry=`: `Off`, `180°`, `4-Way`; defaults `180°` on
  2- and 4-player skirmish/MP maps; never mirrored in WDT), reserves a neutral ruined Abandoned War Factory (`CAOLDWF`)
  compound with concrete pad, places fair tech structures and Tiberium Spikes, places up to 16 free-standing
  **half-height plateaus** with 2–3 ramps (`rmg-half-plateaus`), supports up to **16 players** for Sole Survivor, places
  `CABHUT` bridge repair huts **only** beside intact destroyable low bridges (`rmg-bridge-repair-huts`), retries fresh
  terrain up to 5× when starts cannot fit, seeds veinholes deterministically, obeys the Ion Storms lobby rule, and builds
  previews 33%–50% faster. [Definitive / Always] `rmg-symmetry-and-abandoned-war-factory`, `rmg-half-plateaus`, `rmg-bridge-repair-huts`, `rmg-terrain-retry-and-vein-frames`
- **Half-height cliffs and autogenerated ground/slope tile sets.** Temperate and Snow theatres add fixed **half-height
  cliff set 100** (tiles `1300`–`1339`, 40 pieces, 2 height levels tall; units below see further onto tops than full
  cliffs) and **ramp set 101** (`1340`–`1347`, 8 two-cell ramps). `LATGEN.INI` autogenerates 16-tile flat ground
  transitions from 48×24 masks, 24 corner-ramp fix-ups, 35% stock sand variety, and placeable map-maker slope sets
  (`88` Sand Slopes, `89` Green Slopes, auto-exported to `Cache\LatGen\editor\`). Modders also gain theater
  `IsGenerateVeinholesInRMG=`, `RankedRandomStartPositions=`, and tile-set `AllowedSmudges=`, `AllowedTiberiums=`,
  `AllowVeins=`. [Always] `half-cliff-set`, `lat_generation.md`, `placeable-slope-sets`

### Bridges, collapse physics, tunnels and map limits

- **Four new bridge families and falling-bridge impact physics.** Adds 2-lane narrow wood low bridges (`NLOBRDG`),
  1-lane timber low bridges (`OLOBRDG`), 2-lane elevated concrete bridges (`NHBRDG`) and 1-lane steel truss elevated
  bridges (`THBRDG`). Destroyed bridge spans fall physically, leave deck rubble on land until repaired, sink in water
  with grouped splashes and break ice; in `26.12.18`, **falling elevated bridge spans kill infantry and deal 75%
  max-strength damage to vehicles underneath** with grouped 3×3 blasts (`bridgeimpact.h`). Modders also gain optional
  `UseBridgeHealth=yes` and `BridgeArmor=`. [Always / Definitive] `one-lane-low-bridges`, `narrow-elevated-bridges`, `bridge-collapse-rubble`, `PATCH-NOTES-26.12.18.md`
- **Tunnels, 32,767 waypoints and 32-bit zones.** Maps with `> 128` `[Tubes]` entries no longer wrap or break tunnel
  travel (`tunnel-index-wrap`); tunnel exits yield and reroute cleanly with coupled train cars; `WaterTunnel=yes` lets
  naval units use qualifying tunnels (`added-watertunnel`). Waypoints expand from 101 to **`32,767`** (`#295`), zone and
  subzone IDs widen to 32 bits (`0x000236`), damaged `[IsoMapPack4/5]` terrain maps fail cleanly instead of crashing
  (`0.2.41`), and remote preview packets enforce strict size/dimension bounds (`26.12.17`). [Always] `tunnel-index-wrap`, `waypoint-limit`, `wide-zone-ids`, `damaged-map-terrain`

### Map previews, caches and edges

- **Playable-area in-game previews (`v7`) and clean map edges.** Map previews (`PREVIEW_CACHE_VERSION = 7`, `_v7.pvw`)
  render true in-game terrain, cliffs, water, Tiberium, overlays and structures tightly cropped to the playable area
  (`Edge_Box`) with no borders or ruler ticks (`map-previews-rendered`, `map-previews-playable-area`). The playable area
  holds full brightness right to its edge, non-playable margin sits under soft shroud with a flat bottom border, camera
  scrolling clamps to playable bounds, `[Video] ShroudBorderWidth` defaults to `0.25`, and `ShroudFeatherWidth` extends
  up to `4.0` cells. [Always] `map-previews-rendered`, `map-previews-playable-area`, `map-edge-bottom-and-play-bounds`

## Menus and HUD

### Holotable main menu and shell

- **3D Holotable shell (`HoloShell`).** On GPU renderers (`[Options] HoloShell=yes`, default on; `[Options] ShellTheme`
  `Auto` / `Unassigned` / `GDI` / `Nod`), the main menu, Campaigns, WDT, Skirmish, Online, Options, Statistics,
  Commander Dossier, Achievements, Credits, Briefing, Debrief and Score screens run on a borderless 3D holographic
  projection (`open-menu-pages`). The main page places the tilted `57.9°` Earth globe in the open behind a 30° graticule
  and scanlines with **3 amber orbital tracks** and occluded labels (`GDSS PHILADELPHIA`, `ION CANNON`, `COMSAT`, with
  Nod labels/link-lost variants), plus live CnCNet relay arcs on Multiplayer hover. [Always, GPU shell]
  `holotable-menu`, `holotable-main-page-planet`, `holotable-planet-pose-graticule-scanlines`, `open-menu-pages`
- **Main menu layout, W3N bar and contextual cards.** Main menu drops row numbers (`01..09`) and boxed key caps in
  favour of 5 tall entries (`CAMPAIGNS`, `WORLD DOMINATION TOUR`, `SKIRMISH`, `MULTIPLAYER`, `OPTIONS`, plus dynamic
  `JOIN A FRIEND` on Discord invite), 3 short entries (`SAVES` [renamed from `ARCHIVE`], `STATISTICS`, `ACHIEVEMENTS`),
  and `QUIT`, topped by the one-line white wordmark (`TSDEFLINE.PNG`) and a floating advisor emblem (`EVA`/`CABAL` —
  clickable voice button and 10-click hidden EVA vs CABAL paddle duel, without waveform bars), profile selector (`P`)
  and `GDI`/`NOD` theme buttons. Four quick-action contextual cards sit beside the globe (only the Campaign sub-page
  plays a video feed); a single-line **W3N** ticker runs on the main page only. Footer links are `INTRO`, `CREDITS`,
  `VERSION`, and `BUILD 26.12.18` (no in-game "Changes from OpenTS" screen exists). [Always] `holotable-main-page-planet`, `one-line-menu-logo`, `release-261216-playtest-fixes`, `menu_duel.md`

### Skirmish setup

- **Separated Maps / Random Map tabs and 16-seat support.** Skirmish setup replaces the old `GEN` filter with **MAPS**
  and **RANDOM MAP** tabs above the map list (offering `SETTINGS`, one-click `NEW MAP` with the same parameters, and
  `SAVED RANDOM MAPS`), removes the hidden Ruleset cycler, displays **16 rule checkboxes** (`15` `SKR_COUNT` boxes adding
  `Multiple build queues`, `Friendly fire` and `Shared credits` plus `Ion storms`), `Time limit`, `Horde` / `Levels` /
  `Teams` and `Shrinking zone` controls, scales to a 2-column **16-seat** table in Sole Survivor modes, assigns named
  commanders randomly, and supports solo 0-AI practice launches. [Always] `map-setup-tabs`, `sole-survivor-sixteen-players`, `shellsetup.cpp`

### Statistics, Commander Dossier and 110 achievements

- **Statistics, APM and Commander Dossier.** Tracks lifetime wins, losses, streaks, units/structures/credits, per-match
  APM graphs (shown on the post-match `STATISTICS` score tab and recent games list), and adds a **COMMANDERS** (`C`)
  button opening the **Commander Dossier** (`ALL SKIRMISHES`, `PLAYING AS GDI`, `PLAYING AS NOD`) displaying noted
  player habits per commander with reset (`R`). [Always] `shellcommander.cpp`, `ai-commander-profiles`, `audit_gui_hud_ux.md`
- **110 achievements.** Expanded from 85 to **110 achievements** (`ACHIEVEMENTS.INI` v2) across 10 categories
  (`CombatEconomy` 23, `GameModes` 19, `Firestorm` 14, `WorldDomination` 10, `ExplorationEggs` 9, `CampaignGDI` 8,
  `CampaignNod` 8, `Skirmish` 7, `Mastery` 6, `Multiplayer` 6; 4 tiers, 4 hidden) with 45°-bevel badge plates and filled
  glyphs; end-of-match awards appear on the score screen rather than popping up in the next match. [Always]
  `w2003-achievements-expansion`, `achievement-badge-glyphs`, `achievement-notice-next-match`

### Credits, dialogs, score screens and network screens

- **Holotable score, out-of-sync, reconnect and credits screens.** Out-of-sync (`26.11.8`, naming differing `SyncParts`
  digests) and waiting-for-players reconnect screens (`26.11.17`) render in the modern shell. Score screens support up
  to 16 rows and colour 1v1 bars by house; the `Tab` score card adds a network `PING` column and Horde tech/wave tags.
  The Credits screen offers 3 tabs (`Westwood Studios`, `OpenTS`, `Definitive Edition` — with project author entries
  removed in `26.11.23`), pause, `0.5X`–`4X` speed, seek bar and section jump list. PNG screenshots post an on-screen
  status toast. [Always] `out-of-sync-screen`, `reconnect-screen`, `score-bars-house-colours`, `definitive-credits-owner-entries`

### Options and Developer options

- **Streamlined 7-page Options with hover help and in-game Video access.** Every options row shows hover help below the
  column/footer (`options-hover-texts`). **Video** (2 pages, accessible in-game except read-only `Resolution`, which
  lists exact `2x`/`3x`/`4x` desktop fractions with 12 s confirm countdown), **Audio** (2 pages, `AMBIENT` no longer
  tagged experimental, Mix/Acoustics & Immersion/UI on Page 2), **Game** (including `Campaign queue per factory`,
  `Firestorm mission map`, `Computers remember your habits`, `AI text chatter`, single `Auto-save` cycler, 5 Cheats),
  **Interface** (`HUD colours` [`Side` default / `House`], `House-colour logos`, `Pop-up background` `0%–100%` [default
  `75%`], `Holotable menu`, `Shell theme`, `Quick replies` editor, merged 4-choice `Health bars`, `HD unit indicators`,
  `Show hidden objects`, `Target lines`, `Targeting lasers`), **Controls** (`Hotkeys`, `Build grid keys`, `Hold the
  keyboard`, `Click scheme`, `Move preview`, `Box select skips harvesters`, `Filter box selection`, `Camera zoom`,
  `Starting zoom`, `HD cursor`), **Accessibility** (1 page, 5 groups, 24 rows), and **Online** (hidden in-game; CnCNet,
  other games, lobbies, LAN ports, and **Discord** RPC + Social SDK sign-in; XWIS removed). Settled picture toggles
  (`SunShading`, `Weather`, `SkyClouds`, `ContactShadows`, `SinkingLaserTurrets`, atmosphere presets, `GodRays`,
  `LightBlending`) were removed as fixed/retired settings. [Always] `fixed-picture-settings`, `shorter-options-pages`, `options-hover-texts`, `scaled-resolutions`, `shellsetup.cpp`
- **2-page Developer options (`[Debug] Developer=yes`).** Page 1 exposes **23 shader/effect strength sliders** (0–200%),
  tools (`Frame stats overlay`, `Log stuck infantry animations`, `HTOL demo`, `Soldiers jump off cliffs`, `RESET ALL`),
  and the in-process **Test & Net Benchmark** runner (`RUN SUITE` / `VIEW REPORT`, 6 network profiles). Page 2 exposes
  **12 experimental zoomed-world scalers** (`[Developer] WorldScaler`: `None`, `PixelAA`, `CatmullRom`, `Lanczos2`,
  vehicle-only variants, `xBR`, `xBRNoBlend`, `xBRDedither`, `xBRZ`, `HQ2x`, `HQ4x`), `WorldSharpen` (0–100%), and a
  side-by-side `FILTER DEMO`. [Hidden unless `[Debug] Developer=yes`] `developer_options.md`, `dev-net-bench`, `zoom-world-filters`

### Field HUD sidebar and build queues

- **Hardware-styled GDI and Nod Field HUD.** Full-height 440×2160 design-unit sidebar skinned with Cycles-baked metal
  casework (`HUD_PANEL_GDI.PNG`, `HUD_PANEL_NOD.PNG`, `HUD_METAL_GRAIN.PNG`) in side colours by default
  (`HudColours=Side`). The top `#funds` monitor combines credits, rolling net cashflow (`+N`/`-N`), clickable Local /
  Elapsed clock, a **20-segment curved LED Silo Storage meter** splitting Green vs Blue Tiberium with spare capacity
  (flashes red when `FULL`), and a **20-segment LED Power gauge** with net readout (amber ≥90%, flashing red on low
  power). Directly below the radar bezel sits the **Weather + World Clock (8-phase moon) + Wind compass** strip pointing
  downwind with 8-point cardinal heading. [Displays ≥700 lines tall] `hud-holotable-palette`, `hud-colours-side`, `hud-head-four-readings`, `PATCH-NOTES-26.12.18.md`
- **Captionless offline radar face and build grid.** Offline radar drops all text captions (`radar-offline-face-no-caption`),
  showing clean faction hardware art + live 120-frame spinning 3D eagle/scorpion emblems in standby and adding static/
  glitch lines only during Low Power or Ion Storm jamming. Below sit baked mode keycaps (Repair, Sell, Power, Waypoint
  flag), bevel-cut raised build tabs (Q/W/E/R), optional permanent factory queue tabs (6 per row for Barracks/War
  Factories), 3-column frameless build cards with **28 shortened common unit captions**, top-left state pill, top-right
  `xN` count, **15-segment LED progress bar** and price on hover (no price chip cluttering the cameo), a sill-separated
  6-slot queue strip, and auto-hiding pager. Items sort by role, tech and cost (`[SidebarGroups]`). [v2 HUD]
  `radar-offline-face-no-caption`, `build-card-names`, `audit_gui_hud_ux.md`
- **Collapsible left-edge superweapon block.** Superweapons and support powers sit in a collapsible block centred on
  the battlefield's left edge (up to 8 cards, 4 per row, 128×124u), collapsing charging/unaimed cards behind a reveal
  button with hidden count (240 ms slide, instant under `ReduceFlashes`). Double-clicking a power card no longer
  accidentally fires it on the map. [v2 HUD] `superweapon-cards-block`, `super-weapon-double-click`

### Command bar, passenger roster and radial menus

- **Notched command-bar tabs.** Bottom bar groups hardware keycaps into notched wells: `Options` alone | `Diplomacy`,
  `Give credits` (`Ctrl+G`), `Chat`, `Taunts`, `Beacon` (+ 4-bar latency meter in network games) | `Selection readout`
  (cameo, name, count, health, power — blank when empty) + `Select type` | `Stop`, `Scatter`, `Deploy` | `Attack-move`,
  `Reverse` | joined 4-cell **Stance bar** (`Aggressive`, `Guard`, `Hold ground`, `Hold fire`) | `Scout`, `Prone` |
  right-anchored **Control Groups `1..9`** (full-bleed cameos, grayscale unselected, red damage rim). [v2 HUD; combat
  order/stance buttons Definitive only] `command-bar-group-tabs`, `hud-beacon-with-comm`, `hud.cpp`
- **Passenger roster bar and four radial menus.** Selecting a loaded transport, commandeered vehicle or occupied garrison
  opens the up-to-12-card **Passenger Roster** (`PASSENGERS` / `GARRISON` / `DRIVER`) above the selection bar for single
  or `Shift`-click type disembark (`26.12.18`). **Taunts** (`Ctrl+T`, 22 side lines), **Quick Replies** (Chat button, 11
  customizable messages in `[QuickReplies]`), **Give Credits** (`Ctrl+G`, ally cash donations when `Shared credits` is
  off), and **Beacons** (`B` or click own beacon, 10 wedges: 8 preset messages, `Type...`, `Remove`) all use hold-drag-
  release or two-click radial menus with `1`–`0` key selection. In-game chat colours every human and AI speaker's name
  by house and sits on configurable `Pop-up background` backing (0–100%, default 75%). [v2 HUD]
  `passenger-roster-selective-eject`, `taunt-wheel`, `quick-replies`, `team-credits`, `beacon-wheel`

### Observer HUD (`26.12.18`)

- **16-house Observer sidebar, activity feed and bottom bar.** Uses a neutral grey skin (`0xA7ACB3`) and eye emblem
  (`OBS`), comparing up to **16 houses** in the standard sidebar footprint across 4 metrics (`ARMY`, `CR`, `+/MIN`,
  `HARV`; matches with ≤8 houses show cash, harvesters, unit counts, power status and AI difficulty/style together).
  Watching a house switches mode buttons to an Overview eye + 2-row `1`–`16` house switcher and shows read-only credits,
  storage, power, 4 build tabs, production cards (progress, counts, HOLD/READY) and queue paging while keeping the
  observer's omniscient map view. Clicking any map object inspects its name, health `%` and rank. The bottom sidebar
  **Activity panel** logs up to **100** timestamped events (engagements, losses, low power, power restored, eliminations,
  superweapon readiness) with `ALL`/`WATCHED` filtering, click-to-jump camera navigation and `BACK` return, plus docked
  clickable superweapon timers. A neutral observer bottom bar cycles houses and browses history (`OLDER`/`LIVE`/`NEWER`/
  `BACK`). [v2 HUD, skirmish & network] `observer-sidebar`, `observer-hud.md`, `PATCH-NOTES-26.12.18.md`

### Selection, indicators, move preview and battlefield overlays

- **HD unit indicators and battlefield overlays.** `[Options] HdUnitIndicators=yes` renders native-resolution health
  bars aligned to brackets, slanted isometric block structure bars, single Veteran chevrons, smooth gold 5-pointed
  Elite stars, yellow `H` hold-ground badges, and stock `WRENCH.SHP`/`POWEROFF.SHP` icons drawn cleanly on top.
  Harvesters always show load pips; selected refineries and silos split pips and dome crystals between blue and green
  Tiberium. Battlefield overlays include terrain-hugging placement grids, off-screen threat-direction glow, artillery
  min/max range rings, sensor/EMP/defensive placement range rings, MCV build-zone preview, support-power aim rings and
  arrival chevrons, `GroupMoveFormation` green ghost previews (`MovePreview=yes`), and travelling house-coloured Radar
  Scan reveal waves. [Always / GPU world view] `hd-unit-indicators`, `range_rings.md`, `move_preview.md`, `radar-scan-reveal-wave`
- **Whole-stop camera zoom (1×–4×).** Wheel and `Keypad +`/`-`/`*` rest on crisp integer stops (`1×`, `2×`, `3×`, `4×`)
  with smooth glides between stops (`[Options] CameraZoom=yes`, `CameraZoomStart=Auto/1x/1.25x/1.5x/2x`), keeping all
  HUD elements, dialogs and movies at native resolution and gliding back from an automatic 2× opening view during
  delivered match starts. [Definitive players; observers in all rulesets] `camera-zoom-whole-stops`, `observerzoom.h`

### Match readouts, banners and superweapon watch

- **Compact mode strips and superweapon watch.** Mission timers, King of the Hill, Reinforcements, Disc Arena, Horde
  Defence, Sole Survivor Safe Zone, Siege truce and Match Time Limit each render a compact top-centre strip while full
  details sit on `Tab`. `SUPERWEAPON WATCH` lists rival super weapons (excluding Drop Pods, EMP and support powers; tied
  timers keep steady order; rival ready voice announcements go only to observers/defeated players) and supports
  `ShowTimer=`, `[Options] ShowSuperTimers=yes` and `ToggleSuperTimers`. [Always] `v2-faction-hud.md`, `super-weapon-timers`, `alert-list-tactical-powers`

### Keyboard, mouse, cursors and classic fallback

- **Rebindable commands, modifier keys, keyboard hold and Hotkey Help.** Nearly all HUD, selection, quick-save (`F2`/
  `F4`), stance (`Alt+G`/`H`/`F`), order (`Alt+A`/`D`/`S`/`P`), mode (`K`/`L`/`Alt+N`), comms (`B`, `Ctrl+L`/`T`/`G`,
  `F5`–`F10`/`F12`), zoom (`Keypad +`/`-`/`*`), tab (`Q`/`W`/`E`/`R`, plus unbound `StructureTab`/`InfantryTab`/
  `UnitTab`/`SpecialTab`), `ToggleSuperTimers` and read-only `HotkeyHelp` commands are rebindable in `KEYBOARD.INI`,
  along with the 4 modifier keys (`ForceMove`, `ForceAttack`, `Select`, `QueueMove`). `[Options] HoldKeyboard=yes`
  captures Ctrl/Alt/Fn/Win shortcuts while focused. Click scheme (`Classic` / `Modern`) applies live. [Always]
  `rebindable-hud-and-selection-hotkeys`, `keyboard-ini-modifier-keys`, `hotkey-help-command`, `hold-the-keyboard`
- **Vector HD cursors, data-driven cursor registries and classic fallback.** Shaded native-resolution vector pointers
  (`[Video] VectorCursor=yes`, `CursorScale`) retain custom animations (with stock 20-frame repair wrench motion) and
  respect data-driven `MOUSE.INI` and `ACTION.INI` registries, `MOUSE_DEMOLITIONS` for visible engineer damage,
  weapon `CursorAttack=`/`CursorStayAttack=`, and EMP `ActionOutOfRange=`. Displays under 700 lines tall (or without v2
  canvas) keep the classic two-column sidebar and 640×400 fallback screens. [Always] `hd-cursor-toggle`, `mouse-cursor-registry`, `action-cursor-registry`, `v2-faction-hud.md`

## Graphics and effects

OpenTS draws every frame in software and uses bgfx only for presentation. Nothing in this chapter affects simulation
determinism, saves or networking unless explicitly noted.

### GPU renderer, HDR10 and display

- **Mandatory 32-bit GPU world renderer and Classic 1999 toggle.** The bgfx GPU world view and GPU post pass (Direct3D
  11, Direct3D 12 and Vulkan; **69 shader files**: 63 `.sc` + 6 `.sh`) are now the **only** world renderer (`GpuWorld`
  and `GpuPost` toggles and the software world fallback were retired; failure to initialize the GPU backend exits with
  a driver message). `F11` toggles between **Modern HD** (default) and **Classic 1999** visual modes on the GPU backend.
  Battlefield art renders in true 32-bit colour without 16-bit banding or 32-step voxel hue shifts; `IsoSort=yes` sorts
  ground objects in isometric depth order; sprite LUT capacity expanded from 252 to **4,032** dynamic colour tables;
  presentation caps quadrupled across sprites, lights, weather and ShaderFX pools. [Always] `gpu-world-only`, `true_32bit_colour.md`, `gpu-sprite-table-columns`
- **HDR10 output (`26.12.18`).** Full 10-bit ST 2084 / BT.2020 HDR10 swap-chain output on Direct3D 11, Direct3D 12 and
  Vulkan when Windows runs the display in HDR. Video Page 1 provides `[Video] HdrOutput` (`Auto` [default], `On`, `Off`),
  `HdrPaperWhite` (`0 = Windows` or `80`–`1,000` nits) and `HdrPeakBrightness` (`0 = Display peak`, `-1 = Off`, or nits).
  Expands bright world highlights past linear 0.75 while anchoring UI/menus at paper white and preventing lightning
  flashes from blowing out snow/terrain; supports live Windows HDR / monitor switches with a 16-frame probe watchdog.
  [HDR displays] `hdr_output.md`, `hdr10-output`, `hdr-option-steps`, `hdrencode.h`
- **Display scaling, resolution fractions, FPS cap and game-speed effect clock.** Resolution picker includes exact `1/2`
  (`2×`), `1/3` (`3×`) and `1/4` (`4×`) desktop fractions up to 8192×8192; `ScaleMode=PixelArt` keeps sharp flat texels
  at non-integer scales; `[Video] RenderFPS` caps render rate (`0 = Monitor refresh`) by sleeping rather than spinning.
  World shader effects (fire, smoke, water, foliage, weather, collapses, aurora) now follow **game speed** (`Game_Seconds()`)
  and freeze immediately when paused with subtle dimming. Vehicles, aircraft and projectiles glide between simulation
  ticks while **infantry step on simulation ticks** (`ballistic-shell-shader-fx-and-interp`) and sprite walkers step by
  distance walked (`smooth-sprite-walkers`). [Always / Modern HD] `scaled-resolutions`, `world-effects-follow-game-speed`, `ballistic-shell-shader-fx-and-interp`
- **Depth, clipping and low-power CRT interference.** Aircraft pass visibly over tall buildings (`aircraft-over-structures`),
  voxel projectiles depth-sort by height, rear structure selection brackets occlude behind cliffs/foreground objects,
  left-edge clipped art sorts per pixel, tall narrow buildings respect `BUILDNGZ.SHP` bounds, and `BarGate=yes` keeps
  clean gate depth. `[Video] LowPowerInterference=yes` adds subtle CRT scanlines, rolling bands and horizontal glitch
  bars while power drain exceeds supply, freezing powered ambient structure animations while leaving civilian buildings
  lit. [Modern HD] `aircraft-over-structures`, `clipped-art-depth`, `low-power-interference-and-audio`

### Lighting, shadows and baked material maps

- **Always-on sun shading, height-cast cliff/bridge shadows and contact shadows.** Sun shading is always on (no longer
  a player toggle), casting true height-geometry soft-penumbra shadows from cliffs, ridges, elevated bridges and
  structures across ground, slopes, rock faces and water following the sun and moon arc. Structure shadows sharpen near
  the base and soften outward; Modern HD ground infantry shadows re-project live from the sprite silhouette along the
  sun vector (`modern-hd-projected-infantry-shadows`). Fixed Low **contact shadows** softly darken cliff feet, wall
  bases and structure perimeters without stacking over sun shadows. [Modern HD] `fixed-picture-settings`, `cliff-shadows-true-geometry`, `contact-shadows`, `modern-hd-projected-infantry-shadows`
- **Per-pixel lights, lunar cycle, own-body lighting and custom lamp posts.** Lights evaluate per pixel across ramps and
  cliffs (spotlight blend style only; smooth 5%-step lamp tinting on objects; 3-second daylight ramps glide smoothly on
  the GPU; map `[Lighting]` tints stay anchored under the clock). An **8-phase lunar cycle** (`lunar.h`) varies night
  brightness, water moonlight glints and night aim. Building windows, lamps and signs glow at night (`BuildingNightLights=yes`,
  dimming on low power/EMP/damage); structure lamps, vents and refinery stack flames illuminate their own building
  bodies (`ownbodylight.h`) without flooding pads below; owned `GALITE` Light Posts cycle **7 custom colours** plus
  Default with soft 4.5-cell warm pools preserving nearby unit/building detail without snow white-out; Light Towers cast
  a shader spotlight cone that passes cleanly over the tower body and illuminates whole buildings; blasts and night
  lights relieve adjacent cliff faces and pavement. [Modern HD] `gpu_lighting.md`, `moon-phases`, `daylight-glide`, `lamp-post-color-customization`, `structure-lights-light-own-body`
- **Realistic vehicle and infantry headlights (`26.12.18`).** Round spotlight pools are replaced by tapered beams and
  wide soft nose washes (`headlight-wash`, `headlightlook.h`) across **8 beam archetypes** (including red Cyborg visor
  beams, cool infantry flashlights, dim prone-off stealth/mutant lights and warm civilian halogens), with staggered dusk
  switch-on, filament warm-up/cool-down tint, EMP sputter, damage flicker / blown single lamp at red health, slope/rock
  pitch, walk bob, idle infantry sweep and storm atmospheric shafts. Taillights are excluded from hovercraft, walkers,
  jumpjets and sprite units; parked idle aircraft turn lights off. [Modern HD; `[Video] HeadlightBeams=yes`]
  `headlight-wash`, `headlightlook.h`, `hover-units-no-tail-lights`
- **Nine baked `.MATP` material packs.** Expanded from 7 packs / ~884 sprites to **9 packs** (`INFANTRY`, `LOOSE`,
  `OBJECTS`, `SMUDGE`, `STRUCT`, `STRUCTX`, `TIBERIUM`, `TUNNEL`, `UNITS`) covering **1,102 entries / 1,100 unique
  sprites** with baked normal, relief, roughness and emissive data. [GPU world view] `gpu_material_maps.md`

### Terrain, ground blending, grass, Tiberium and veins

- **Organic ground blending, variation and soil settle.** `[Video] BlendGround=yes` replaces diamond tile borders across
  flat tiles, cliff ramps, corner ramps, snow slopes and shorelines with irregular 1-cell feathered transitions;
  `[Video] GroundVariation=yes` eliminates tile repetition across all open ground sets; tunnel roofs match plateau
  shading; road ends no longer bleed through building pads; terrain height changes animate as cracking/settling soil
  with dust and clods (`soil-collapse-and-raise`). [Modern HD] `gpu_ground_shading.md`, `blend-ground-tiles`, `ground-variation`, `soil-collapse-and-raise`
- **3D swaying grass blades and unit trails.** `[Video] GrassBlades=yes` draws wind-swayed 3D grass blades and shaded
  clumps on temperate grass (40 slots/cell, depth-sorted with unit feet, tinted from terrain beneath) that flatten along
  moving ground-unit and burrow paths, hold 4 s, and spring back over 30 s. [Modern HD] `grass-blades-and-clumps`, `gpugrass.h`
- **Crystal glow, Tiberium shimmer, living flora and braided vein tendrils.** Firestorm crystal ground and crystal
  cliffs glow and illuminate nearby terrain at night; green goop gets Riparius emerald shading; Tiberium fields shimmer
  smoothly by density without mutated semicircle artifacts (drifting Tiberium dust/pollen/motes removed outside tundra
  diamond dust and Mutated spores); Tiberium plants glow at night and breathe from their base while healthy trees sway
  structurally from the trunk. Veins connect cleanly up to the veinhole crater rim, flow continuously across slopes,
  pulse along Dijkstra branches (`VeinTree`) and wither tip-inward on death. The old veinhole monster glow and yellow
  vein-damage ring were removed, replaced by **3–6 braided multi-cord vein tendrils** (`VeinGrip`) that lunge, latch
  onto hulls/soldiers and snap back when torn loose. [Modern HD] `gpu_foliage_veins.md`, `vein-tendrils`, `vein-branch-flow`, `crystal-cliff-night-glow`

### Water, reflections, amphibious FX and waterfalls

- **Water reflections, depth, sun/moon glints and waterfalls.** `[Video] Reflections=yes` mirrors cliffs, structures,
  walls, trees, bridge abutments/undersides and inverted units/aircraft across water, wet pavement, puddles and ice
  (zoom-stabilized, without unit cutouts on bridge reflections). `[Video] WaterDepth` (default `no` pending 4K budget;
  `WaterDepthStrength` test key) reveals shallow seabeds and applies submerged vehicle waterlines. Water waves scale by
  body size and storm intensity, flow down rivers while keeping landlocked coves still, foam along real painted shores
  (including snow), and cast sun/moon glints following the clock arc (`WaterGlint`, dulling under cloud/storms).
  Waterfalls stay bright across their full face with foot mist and hand-made snow/ice masks. [Modern HD]
  `gpu_water_stealth.md`, `reflections-on-water`, `water-glint-follows-clock`, `water-depth`
- **Amphibious transitions and wake animations (`26.12.18`).** Amphibious vehicles smoothly pitch/roll across shorelines,
  swap hull voxels cleanly (`APC.VXL` <-> `APCW.VXL`, configurable via `WaterAlt=`), clip hulls at the waterline, show
  post-exit wet hull sheen, suppress dry dust while wet, and emit directional GPU splash plumes, droplet sprays, mist
  and surface foam (`amphibfx.h`). Modders also gain `WakeAnim=`, `WakeAnimRate=`, `IdleWakeAnim=` and
  `HideWakeWhenCloaked=`. [Modern HD / Always] `amphibfx.h`, `water-voxel-alternate`, `unit-wake-animations`

### Weather, sky clouds, wind and day/night

- **Five environments, sky clouds, surface weathering and synchronized wind.** Five distinct environments (`Tundra`,
  `Taiga`, `Temperate`, `Desert`, `Mutated` — warm rust-amber Red Zone grade with cool slate shadows, +60% daytime
  Tiberium haze and no purple cloud cutout; volumetric god rays retired) run always-on atmospheric events (dawn mist,
  acid drizzle, dust devils, sleet, dry lightning, ion charge) and high parallax sky clouds (`Light`, anchored during
  zoom stops). Heavy rain pools in bare hollows and dirt roads, stops wet pavement cleanly at dirt/snow edges, and
  weathers structures, bibs, walls, bridges and vehicles with rain sheen and snow dusting via `.MATP` maps (melted near
  powered or burning structures). Real ion storms apply a Tiberium-green/amber exposure grade, soft green-amber aurora
  curtains, brief electrical crackles and green-haloed lightning distinct from blue-white thunderstorm lightning. In
  `26.12.18`, **synchronized wind** turns gradually with fronts, steering rain, snow, smoke, exhaust, sky clouds and
  drifting veinhole gas (`weatherwind.h`). [Modern HD; wind & gas sync simulation-wide] `weather_audit.md`, `sky-clouds`, `ion-storm-aurora-softer`, `weatherwind.h`

### Structure collapse, vehicle destruction, bridges and damage detail

- **Surface-based structure collapse (`26.12.18`).** `[Video] BuildingCollapse=yes` and `[Video] CollapseStyle`
  (`Classic`, **`Crush`** [default, floor-by-floor crush + roof drop], `Fall` [walls split & topple outward]) split
  destroyed buildings into roof, wall and spire surfaces (`CollapseSurf`) across 4 physics profiles (sink, blowout,
  topple, implode), preserving dishes/turrets/upgrades, working during buildup, and emitting sun-lit smoke/dust,
  kind-specific electrical/Tiberium/C4 flashes and per-type shake. [Modern HD] `building-collapse-by-surfaces`, `collapsefx.h`
- **Vehicle destruction, bridge collapse, cliff collapse and damage detail.** `[Video] VehicleDestruction=yes` adds
  archetype-specific deaths (blast heave, turret pop-off, cook-off/chemical flashes, walker waist-shear topples,
  spiralling crashing aircraft with pulsing light and smoke ribbons, smouldering wrecks sinking after 5.75 s, and water/
  ice/swamp splash, bubble and oil-slick deaths). Bridges accumulate scorch/spalling from `Wall=yes` warheads (reset on
  sequential repair), fade broken embers after 20 s, and fall into land rubble/water splashes/cracked ice; destructible
  cliffs slide down in rock slabs with rolling dust (`cliffcollapse.h`); `[Video] DamageDetail=yes` adds per-stage
  cracks, chips, scorch and grime across structures, bridges, walls, fences, trees and rocks. Burning trees ignite
  progressively across their own sprite pixels with preheat glow, fissures, char, shader flames and downwind embers.
  [Modern HD] `added-vehicledestruction`, `bridge-collapse-rubble`, `cliff-collapse-event`, `gpu_damage_look.md`, `burning-trees-spread`

### Combat effects, weapons and shockwaves

- **Procedural shader combat FX, ground-hugging shockwaves and impact sparks.** Shader-drawn artillery/Juggernaut
  shells, Hover MLRS supersonic rockets, Devil's Tongue twin-nozzle blackbody flame streams, narrow Chem Trooper jets,
  directional heavy-cannon muzzle flashes with barrel smoke, glowing laser fence beams and bases, non-clipping Obelisk
  beams, glowing electro infantry deaths, and gleaming crates (amber pulse in final 12 s) replace flat legacy FX;
  conventional explosives with `Tiberium=yes` no longer leave green acid puddles (`26.12.16`). Explosion and Ion Cannon
  shock fronts conform to slopes, clip behind cliffs and scale with damage/spread (`shock-front-scales-with-hit`).
  `[Video] ImpactSparks` (`Off`, `Normal` [default], `Strong`) adds laser/railgun/cannon hit sparks and metallic bullet
  ricochets. Modders also gain `IsElectricBolt` jagged 3-line weapons, warhead `CombatLightSize` and presentation shake
  keys, and full animation `StartAnims`/`MiddleAnims`/`EndAnims`/`SpawnsParticle`/`Layer`/`Shadow`/`ZAdjust` controls.
  [Modern HD / Always] `gpu_combat_effects.md`, `impact-sparks`, `shock-front-scales-with-hit`, `electric-bolt-weapons`

### Units, smooth turning, structure life and stealth

- **Smooth turning, smooth animations, voxel supersampling and structure life.** `[Video] SmoothTurning=yes` renders
  vehicles, hovercraft and aircraft at exact 16-bit angles along cubic Hermite curves (motorcycles lean in, cars roll
  out). `[Video] VoxelSupersample=yes` 2×-supersamples voxels; `[Video] SmoothStructureAnims=yes` cross-fades radar
  dishes and soft smoke/steam/flame effects; `[Video] VehicleIdleAnimations` (`All` default / `Subtle` / `Off`) drives
  turret sweeps and gun lifts; Attack Buggies and pickups spin their wheels; jumpjets emit thrust jets/contrails and
  tumble when downed; idle Nod Laser Turrets sink smoothly into their plate after 6 s (always on); cooling towers,
  active War Factories, Construction Yards and unloading Refineries emit wind-bent steam with a living Refinery flare
  flame; structure upgrades drop smoothly into place in 0.6 s; unused stock animations (`GAFIRE_A`, `NAMISL_A`/`_AD`,
  `GADROP_A`/`_B`, `NAPOST_AD`, `GATECH_AD`) are wired up; underground vehicles suppress tracks, dust, headlights and
  wakes. Cloaked structures match cloaked vehicles' optical distortion (`26.12.16`), and `[Video] ShowHiddenObjects=yes`
  outlines units behind buildings/cliffs/bridges and marks known underground units. [Modern HD] `smooth_turning.md`, `sinking_laser_turrets.md`, `upgrade-drop-quicker-no-clipping`, `gpu_hidden_objects.md`

## Audio

### Unified 48 kHz miniaudio engine and DSP graph

- **Complete replacement of DirectSound (`AudioEngine`).** Zero DirectSound code remains. Every audio stream (SFX,
  music, EVA/CABAL announcer, unit voices, spatial emitters, UI cues, VQA movies and MP4 cutscenes) runs through one
  unified **miniaudio** engine (`48,000 Hz` stereo, 10 ms WASAPI callback with automatic device hot-swap recovery)
  routed across **10 mixing buses** (`BUS_AMBIENT`, `BUS_WORLD_DRY`, `BUS_WORLD_WET`, `BUS_VOICE`, `BUS_RADIO_VOICE`,
  `BUS_COMMS_VOICE`, `BUS_MUSIC`, `BUS_ANNOUNCER`, `BUS_UI`, `BUS_MOVIE`) and **13 live DSP nodes**, protected by a
  stereo-linked soft-knee master compressor and `-0.5 dBFS` true-peak limiter. [Always] `audioengine.h`, `audioengine.cpp`, `audiodsp.h`
- **Four mix presets and real-time acoustic DSP (Audio Page 2).** `[Audio] AudioMixPreset` chooses `Standard` (default),
  `Cinematic`, `Competitive` or `Headphones` (auto-enables crossfeed and `-6.0 dB` night limiter). Individual toggles
  enable **biome-adaptive outdoor FDN reverb** (`AcousticReverb=yes`, 4-tap early reflections + 4-channel Hadamard FDN
  crossfading across 5 spaces: `Temperate`, `Snow`, `Desert`, `Urban`, `Cave`), **superweapon & blast concussion**
  (`SuperweaponConcussion=yes`, 52 Hz sub-bass thump + momentary LPF sweep & dip), **binaural headphone crossfeed**
  (`HeadphoneCrossfeed=no`, 0–0.38 ms ITD + 4,200 Hz head-shadow LPF), **low-power music brownout & hum**, and an
  announcer presence **2,200 Hz mid-scoop** carving space under EVA/CABAL speech. [Always] `audiodsp.h`, `audioengine.cpp`

### Spatial sound engine, foley and ambient soundscape

- **Expanded spatial engine with world-space Doppler and propagation delay.** Spatial audio caps expanded to **384
  emitters**, **64 real mixed voices** and **512 profiles** (`SPATIAL.INI`: 236 sections, 225 profiles, 50 world swaps,
  728 ambient/Renegade WAVs). World-space Doppler projects emitter velocity relative to listener focus (`±8%` max, so
  camera panning never bends stationary engines); off-screen sounds apply smooth speed-of-sound propagation delay
  (`0`–`380 ms`); airborne/elevated units adjust level and treble cutoff; `SPATIAL.INI` reloads cleanly after archives
  mount, and `Ambience::End_Match` tears down all emitters/filters on scenario exit. [Always] `spatialaudio.h`, `audiodsp.h`, `spatial-profiles-after-archives`
- **Destruction, impact and idle foley (`FoleyDestruction=yes`).** Multi-cue timed foley sounds building collapses
  (metal/stone/rubble/creak/electrical/Tiberium/C4 cook-off), vehicle deaths (turret pop, hull buckle, water splash),
  crashing aircraft (positional spiral whine + ground/water impact), 11 surface/warhead hit materials (including
  zoomed-in brass shell casings ≥1.25×), transport enter/exit & Carryall pickup/dropoff cues, and vehicle idle servos.
  [Audio Page 2, default on] `fxaudio.h`, `ambience.cpp`, `transport-enter-exit-sounds`
- **Ambient soundscape promoted to default-on with zoomed terrain detail.** `IsAmbient` now defaults to **`yes`** (no
  longer marked experimental; fresh installs also ship updated balanced defaults: `SoundVolume=0.6`, `VoiceVolume=0.6`,
  `ScoreVolume=0.5`, `EffectsWeapons=0.65`, `EffectsExplosions/Other=0.60`, `EffectsIncome=0.40`, `AmbientVolume=0.70`,
  `AmbientEnvironment=0.75`). Adds continuous dawn-chorus / day / night ecological beds, 8-sector directional distant
  battle bed, zoomed-in (>1.1×) Tiberium Geiger/scintillation, swamp/coastal/cave/wreck-crackle layers, atmospheric
  weather cues (dust devils, acid drizzle, sleet, ion charge, dry lightning, strike-distance delayed thunder), and
  always-active (effects-bus) positional Tiberium lifeform sounds. Idle harvesters silence their engine loop; damaged
  sparking sounds stay limited to powered faction buildings; hovercraft suppress water splash on entry. [Default on]
  `ambient-not-experimental`, `terrain-zoom-ambience`, `lifeform-sounds-ambience`, `ambience.cpp`

### Music, jukebox and dynamic music director

- **155-track jukebox with shuffle-by-default and combat-reactive Dynamic Music.** Combines the stock soundtrack with
  134 added WAV tracks (`Music\`: 20 Renegade, 54 Tiberian Dawn Remastered, 60 Red Alert Remastered) with playlist
  editor, crossfades (`IsScoreFade=yes`), shuffle (`IsScoreShuffle=yes` default) and repeat-all (`ScoreRepeatMode=1`).
  Opt-in **Dynamic Music** (`[Audio] DynamicMusic=no`, Audio Page 2; `musicdirector.h`) classifies tracks into `CALM`,
  `TENSE` and `COMBAT` moods, tracks combat intensity, weights next-track picks, and surge-crossfades into combat music
  after ≥6 s sustained heavy fighting. Scenarios play `[Basic] Theme=` first; music resumes at exact position and keeps
  crossfades across alt-tab and ion storms; theme title matching is case-insensitive. [Always] `musicdirector.h`, `theme.cpp`, `mission-songs-first`

### Announcer lines (EVA and CABAL)

- **129 active new announcer lines, defeated commander names and neutral CABAL overrides.** Expanded from 115 lines to
  **129 active extended lines** (`00-I600`–`00-I730`, 307 WAVs in `EXPAND98\Speech`: 141 EVA, 136 CABAL, 30 Duel) plus
  CABAL's missing `VOX_DROP_PODS_READY`, **4 restored unused original lines** (`restored-announcer-lines`), **2 neutral
  CABAL defeat/resign overrides** (replacing *"Player 1 was defeated/resigned"*), **12 named defeated AI commander
  lines** (`VOX_DEFEATED_GDI_TRAYNOR`..`VOX_DEFEATED_NOD_MOROS`) + generic computer defeat, two-sided spy credit theft
  announcements, ion storm start/end lines, rally point confirmations (including rallying to objects), and mode/tech/
  garrison/capture/loss announcements. Unsolicited enemy Radar Scan audio alerts were removed in `26.12.16`. [Option
  `ExtendedAnnouncer=yes`] `announcer_lines.md`, `announcer-names-defeated-commander`, `cabal-neutral-defeat-line`, `restored-announcer-lines`
- **Multi-slot speech queue, focus replay, announcer ducking and `EVA.INI` registry.** Multi-slot FIFO queue replaces
  the single-slot buffer; alt-tabbed lines replay once on focus restore; priority alerts queue ahead of routine lines;
  envelope-following **Announcer Ducking** (`AnnouncerDuck=no` default, combined single slider up to `-8.0 dB` on music/
  effects/ambience and `-3.0 dB` on unit voices) tracks real speech energy. Data-driven **`EVA.INI`** (`evaregistry.h`,
  `26.12.18`) adds replaceable custom announcements with priority levels, control modes, per-side stems, volume, shift
  and subtitle categories (`[Options] SubtitleMode`). [Always] `speech-queue-mission-audio`, `announcer-duck-follows-voice`, `evaregistry.h`

### Unit voices, idle chatter and building sounds

- **5,885 unit voice lines across 130 sets, radio filter and spatial command panning.** Expanded from 3,384 lines / 77
  sets / 39 profiles to **5,885 recordings** across **130 voice sets** (41 Tiberium Wars `TW_*`, 23 Renegade `Ren_*`,
  GDI, Nod, Forgotten, Civilian) and **123 unit profiles**, covering Abandoned War Factory vehicles, deployed vehicles
  (with persistent `VoiceSeed` across saves and ion-storm radio breakup), Hunter-Seekers and Tiberian Fiends. Under
  Definitive (`YRPARITY.INI`), ~45 unit types clear stock `VoiceSelect/Move/Attack` to speak consistently through their
  assigned `CHATTER.INI` persona. **Radio voice filter** (`RadioVoiceFilter=yes`) applies 320 Hz–3.4 kHz comms bandpass
  + saturation to armored, air, vehicle and cyborg voices; **Spatial command voices** (`SpatialCommandVoices=yes`) pan
  responses subtly (`±0.30`) toward the unit on screen. Includes combat call-outs, 291 idle conversations, and **41
  building select sounds** (`BUILDSEL.INI`). [Options default on] `unitchatter.cpp`, `unit-voice-sets-consistent`, `deployed-voice-kept-after-load`

### Diegetic UI audio and modding audio hooks

- **Diegetic UI audio and pop-free credit ticks.** `[Audio] DiegeticUiAudio=yes` routes 15 shell/HUD cues (`select`,
  `rollover`, `back`, `toggle`, `tab`, queue add/cancel, zoom tick, radar scan, beacon, alert, chat types, holo sweep)
  plus the subtle holotable projector hum through `BUS_UI`. Short 2D sounds pad 8 ms leading silence with tail fades so
  credit ticks never pop. Modders gain per-type `CloakSound`, `UncloakSound`, `EnterTransportSound`, `LeaveTransportSound`,
  `GateUpSound`, `GateDownSound`, `VoiceCapture`/`Enter`/`Deploy`/`Harvest`, `ObjectTypeClass::AmbientSound`,
  `SingleBurstReport`, `StopSound` (anim & voxel anim) and `IronCurtainSound`. [Always] `shellscreen.h`, `order-voices`, `added-ambientsound`, `single-burst-report`

## Accessibility

Every Accessibility setting affects only local presentation, audio or input and never enters saves, replays or
network synchronization.

### Single-page Accessibility layout, vision and motion controls

- **Single-page 24-row Accessibility page (`SUN.INI [Accessibility]`, 25 keys).** All 5 groups (`VISION`, `CAPTIONS`,
  `MOTION`, `CHAT SPEECH`, `CHAT VOICE`) fit cleanly on **one page** (12 rows per column, 24 rows total), with hover
  help on every row. **Health bars** merged into one 4-choice row on Interface > Units (`Selected only`, `Damaged
  vehicles`, `Damaged units and structures`, `All visible`, writing both `HealthBars` and `DamagedHealthBars`) with a
  pointer row here; **`HudColours`** (renamed from `HudColour`, defaulting to **`Side`** instead of `House`) sits on
  Interface > Text and Hints with a pointer row here. Interface > Text and Hints also adds **Pop-up background**
  (`[Accessibility] HudPopupBackground`, `0%`–`100%` in 5% steps, default `75%`) behind chat and superweapon overlays
  and **House-colour logos** (`[Accessibility] HouseLogos=yes`); chat lines colour every human and AI speaker's name
  by house. Cursor size (`[Video] CursorScale`, `Auto` or `1×`–`8×`) updates live alongside HD vector cursors.
  [Always] `accessoptions.h`, `accessoptions.cpp`, `shorter-options-pages`
- **Off-by-default Screen Shake and vastly expanded Reduce Flashes.** `[Accessibility] ScreenShake` now defaults to
  **`Off`** (`false`) and suppresses **all** camera jolts (ion cannon, cliff collapse, building collapse, vehicle/Blue
  Tiberium/warhead destruction shakes and wall-rise shake). `ReduceFlashes=Reduced` halves lightning/explosion/meteor
  brightness, removes ion storm restrikes, ion-charge crackles and storm cloud flashes, scales collapse/destruction
  flashes (`0.35×`–`0.45×`), calms hit sparks, laser-fence flicker, damaged headlight sputter, grass flutter and
  visceroid pulses, disables flashing `LOW POWER`/`FULL` inversions, stops offline radar sweep and emblem spin, snaps
  the superweapon tray open/closed instantly, softens off-screen threat glow, and halts holotable/achievement
  background motion. Menu static (`Full`/`Reduced`/`Off`) and scanlines remain independently toggleable. [Always]
  `accessoptions.h`, `hud.cpp`, `collapsefx.cpp`, `ion.cpp`

### Cutscene captions, announcer captions and subtitles

- **Cutscene and announcer captions.** `Captions\en\` ships **57 WebVTT cutscene files (1,132 cues)** with `<v Name>`
  speaker tags synced to movie clocks (`CutsceneCaptions=yes`) and **`speech.csv` (912 rows**: 348 EVA, 347 CABAL,
  217 scripted mission voices) feeding the bottom-centre announcer caption strip and chat log (`AnnouncerCaptions=no`).
  Size (`Small`–`Extra large`), background opacity (`0%`–`100%`, default `50%`) and coloured speaker names apply across
  all caption sources; custom language folders load via `CaptionLanguage`. Separate `[Options] SubtitleMode=` (`None`
  default, `All`, `Scenario`, `System`) filters text captions posted by custom `EVA.INI` entries, and `UI.INI [Ingame]`
  adds `TextLabelOutline=` and `TextLabelBackgroundTransparency=` for native message labels. [Always] `accessibility.md`, `added-subtitlemode`, `text-label-style-ui-ini`

### Chat read aloud (TTS)

- **Piper x64 neural speech and Windows SAPI fallback.** Speaks incoming in-game chat (`ChatSpeech=no`, scope
  `Everyone`/`Allies`/`Private`, optional own messages and sender/scope prefix, URL shortening, 200-char limit, 4-line
  queue, pauses during EVA/movies/unfocused window) via unmodified 64-bit **Piper** (`en_US-ljspeech-medium`,
  `en_US-norman-medium`; fixed x64 `System32` VC++ runtime detection in `0.2.38`, closes idle helper after 2 minutes)
  with automatic Windows SAPI fallback after 3 failures, voice/language pickers, rate/pitch/volume sliders and `TEST`.
  [Always] `chat-speech.md`, `piper-tts-x64`, `chatspeech.cpp`

## Multiplayer and saves

### 64-bit architecture, versioning and match-identity contract

- **Date-based releases and 64-bit `Network_Build_Id`.** Releases switched from `0.2.x` to date-based `YY.MM.patch`
  after `0.2.41` (starting at `26.11.0`; currently **`26.12.18`**), decoupled from save stamps (`savestamps.h`).
  `Network_Build_Id()` packs the 24-bit release (`0x1A0C12`), low 7 bits of `SaveStamps::Newest` (`0x65`), and the
  64-bit flag in bit 31 = **`0xE51A0C12`**. 32-bit and 64-bit builds refuse to connect to each other. [Always]
  `buildid.h`, `version.h`, `x64-build.md`
- **Strict startup `Match_Hash` handshake.** First `FRAMESYNC` mixes `Network_Build_Id`, `SyncParts::CHECK_REVISION`
  (`2`), `DropCut::PROTOCOL_REVISION` (`0x0D200001`), and `Rulesets::Match_Hash` — an FNV-1a digest over active
  ruleset, `RuleINI`, `ArtINI`, `AI.INI`, Firestorm rules & AI, `MODES.INI`, active mode ID, mode `Rules=` overlays,
  `TSPIKE.INI`, `LATGEN.INI`, `HTOL.INI` (when Dev-active), `ZoneMode`, `FriendlyFire`, `SharedCredits`, map content
  (including loose `.MPR`/`SS_*.MAP` files without `[Digest]`), exact `SHROUD.SHP`/`FOG.SHP` bytes, theatre control
  INIs and half-cliff tile files, `OPENTS_VERSION_DISPLAY`, and `OPENTS_TREE_DIGEST` (uncommitted tree digest), plus
  `GameCRC` on resumed saves. Any mismatch aborts cleanly before gameplay begins. [Always] `match-rules-check`, `match-check-mode-rules`, `rulesmatch.h`, `queue.cpp`
- **4-part `SyncParts` live checksum and diagnostics.** `Compute_Game_CRC` splits each frame's checksum into **4 parts**:
  `units` (positions, facings, RNG, mode/delivery/AI/kamikaze/build-plan/stats/cheat CRCs), `credits` (cash + all
  Tiberium storage slots including extended `>= 4`), `power` (output & drain), and `ore` (64-slice rolling map Tiberium
  digest). Each `FRAMEINFO` carries 1 extra byte (`Parts`, envelope 18 bytes while `sizeof(EventClass)` stays 46 bytes);
  on desync, differing parts are named in the v2 out-of-sync screen, log and `Debug\` sync report (256-frame history +
  32-frame fingerprints). Wind heading and drifting Veinhole gas derive deterministically from the weather seed and
  simulation frame across all peers. [Always] `syncparts.h`, `queue.cpp`, `PATCH-NOTES-26.12.18.md`

### Netcode reliability and host-arbitrated drop consensus

- **Host-arbitrated drop agreement (`DropCut`).** Replaces independent per-peer drop timers: the match master polls
  peers (`DROP_QUERY`/`DROP_REPORT`), picks a victim, broadcasts the agreed `CutFrame` and command count (`DROP_CUTOFF`),
  and survivors relay missing victim orders (`DROP_NEED`/`DROP_RELAY`) so every surviving peer executes identical orders
  and drops the victim on the exact same frame (`cut_frame + 1`). [Always] `dropcut.h`, `event.h`
- **Transport hardening, unfocused rendering and local Options.** Unacked reliable packets piggyback in `PACKET_BUNDLE`;
  adaptive input delay raises promptly on ≥250 ms stalls; master `TIMING` updates apply on the same frame on all peers;
  `CommandCount` widens to 32 bits past 65,535; stall loops pace CPU/GPU usage; network matches continue rendering while
  visible and unfocused (stopping only when minimized, blocking input until refocused); Options opens locally without
  waiting for lockstep (`#461`); remote map and preview transfers enforce dimension checks and a 32 MiB size cap;
  invalid `SPAWN.INI` seat handicaps are rejected. [Always] `netpacket.h`, `localoptions.h`, `lobby-preview-bounds`, `spawn-handicap-refused`

### CnCNet, LAN and Discord Social SDK

- **In-game CnCNet and LAN lobbies.** Built-in CnCNet IRC lobby (`irc.gamesurge.net`, 12 debounced chat channels,
  friends, `/msg`/`/invite`, game sorting/filtering, 7 other games' room listing, Version 3/2 relay support, automatic
  3-retry reconnect, keepalive pacing) and broadcast LAN lobby (`TSDEFLAN1`, configurable UDP `LanLobbyPort=31790` /
  `LanGamePort=1234`, Winsock 2 `ws2_32`). Rooms advertise `"TSDEF " + version`, offer **14 checkboxes** (adding
  `Multiple build queues`, `Friendly fire` and `Shared credits` plus `Time limit`, `Horde Setup` and click-to-claim map
  starts), verify maps by SHA-1 without transferring them, and keep the original LAN dialog as fallback (counting
  observers against the 17-seat ceiling). **Westwood Online and XWIS are retired.** [Always] `shellcncnet.cpp`, `online-options-and-lan.md`, `retire-xwis-lobby`
- **Discord Rich Presence and out-of-process Discord Social SDK bridge.** Local Rich Presence (`[Discord] Status=yes`,
  built-in AppId `1571700625933213778`) shows live menus, lobbies, tour or match activity. For full social features
  without linking proprietary code into `Game.exe`, `Discord\discord-bridge.exe` + `discord_partner_sdk.dll` (v1.10.19337)
  run out-of-process over UTF-8 JSON-lines stdio pipes, adding Discord account sign-in (`Discord\Profiles\discord_auth.ini`),
  friends, room invites (`JOIN A FRIEND`), Discord room chat sync, and deterministic matchmaking buckets (`TSMM1-*`),
  falling back cleanly to local RPC when unsigned or absent. Injected and v3 Discord overlays work across menus,
  cutscenes and dialogs; obsolete Windows compatibility shims (`16BITCOLOR`, `8And16BitTimedPriSync`) are cleared at
  startup. [Always; Social SDK bridge in full package] `discordrpc.h`, `discordsocial.h`, `overlayhost.cpp`

### Delivered starts, shared credits and team victory

- **Shared credits, Give Credits (`Ctrl+G`) and defeated-ally shared win (`26.12.17`).** Enabling `SharedCredits` pools
  mutual non-passive allies' `Available_Money` (spending the buyer's own cash first). When off, **Give credits**
  (`Ctrl+G`, `EventClass::DONATE`) transfers `500`–`10,000`, `Half` or `All` credits to any living mutual human or AI
  ally. In network matches, a defeated non-observer human player shares victory (`Flag_To_Win`) if a surviving mutual
  human ally wins (`house.cpp`). [Always] `team-credits`, `teamfunds.h`, `house.cpp`

### Match start and launch file

- **Fresh-process hand-off and extended `SPAWN.INI`.** Lobby launches write `SPAWN.INI`/`spawnmap.ini` and spawn a
  fresh `Game.exe -SPAWN` (waiting up to 15 s for the single-instance lock). Extends `SPAWN.INI` with `AIPersonality`,
  `UIGameMode`, `Shroud`, `Weather`, `IonStorms`, `SupportPowers`, `MultipleQueues`, `FriendlyFire`, `SharedCredits`,
  `BuildOffAlly`, `TimeLimit`, `HordeSetup`, `GlobalFlag0..499`, `[HousePersonalities]`, `[Tunnel] Version=3`/`TunnelId`,
  and `[Benchmark] AIMode*`, all folded into the session identity digest. Loading screens show the map preview,
  `COMMANDERS` roster and per-peer progress bars. [Always] `spawnerconfig.cpp`, `spawncontract.cpp`, `shellload.cpp`

### Events and synchronisation contract

- **25 new network events (`36`–`60`, 61 total).** Extends the 36 inherited events (`0`–`35`) with: `36`–`38`
  `BEACON_PLACE`/`REMOVE`/`TEXT`, `39` `TAUNT`, `40` `DROP_SET_LZ`, `41` `CHEATS`, `42` `DROP_MANIFEST`, `43`
  `REVERSE_MOVE`, `44` `PRONE_HOLD`, `45`–`46` `HORDE_SEND_NOW`/`VOTE_HARDER`, `47` `BUILD_QUEUE`, `48` `WALL_PLAN`,
  `49` `PAVE_PLAN`, `50`/`52`–`55` `DROP_CUTOFF`/`REPORT`/`QUERY`/`NEED`/`RELAY` (private unqueued drop packets), `51`
  `STANCE_SET`, `56` `LIGHT_MODE`, `57` `UPGRADE_SELL`, `58` `CLIFF_JUMP`, `59` `DONATE`, and `60` `EJECT_PASSENGER`.
  Observer gameplay orders are dropped on all peers; Siege truce rejections run in lockstep; renderer shroud proxies are
  strictly separated from simulation `Is_Shrouded`/`Is_Fogged`; moving-object discovery and off-map destination refusal
  are synchronized across machines. [Always] `event.h`, `event.cpp`, `shroudproxy.h`

### Observers and end-of-match results

- **Observer seating and winner verdict.** Observers can be seated in skirmish setup, original LAN lobby, or `SPAWN.INI`
  (`IsSpectator`; in-game CnCNet/LAN rooms have no observer seat yet). End-of-match banners and score screens name the
  winning player(s) or draw rather than Victory/Defeat, win/loss flags evaluate cleanly per local house, and observers
  write no stats, stills, tour results or `RECORD.INI` entries. [Skirmish & network] `matchresult.h`, `house.cpp`

### Saves, quick saves and autosaves

- **103 recognized save stamps (`0x000100`, `0x000200`, `0x000201`–`0x000265`).** OpenTS `0.1.0` (`0x000100`, shown as
  `(old)`), OpenTS `0.2.0` (`0x000200`, Battle/Definitive), and every consecutive fork stamp `0x000201` through
  **`0x000265` (`Audit_State_And_CRC`)** list and load cleanly, with 64-bit builds zero-extending 4-byte 32-bit object
  IDs from stamps `< 0x000234` (32-bit builds refuse `>= 0x000234`, and vanilla Tiberian Sun saves remain refused). Six
  extra OLE streams store `CONTENTS`, `WEATHERSEED`, `BEACONS`, `AIMEMORY` (`0x000248`), `CHEATS` and `WDT`. Unmatched
  swizzle pointers fail cleanly without exiting; off-map aircraft orders (`&BlubCell`) serialize safely via
  `UINTPTR_MAX`; loading a Definitive save re-reads `YRPARITY.INI` into `ArtINI`; infantry without `Sequence=` save
  cleanly; saving is refused outside an active scenario. [Always] `savestamps.h`, `saveload.cpp`
- **Quick Save (`F2`) / Quick Load (`F4`), rotating real-time autosaves and `RunIdentity`.** Single-player Quick Save /
  Quick Load (`QUICKSAVE.SAV` / `QUICKSAVE_SKIRMISH.SAV`) bind to the active match so stale quick saves cannot
  accidentally overwrite a different game. Single-player autosaves count **real minutes** (`AutoSaveMinutes` 1..60,
  default 5), keep `[Options] AutoSaveCount` (`0..9`, default 5) rotating slots, and toggle skirmish autosaves via
  `AutoSaveInSkirmish=yes` (multiplayer autosaves remain frame-based). Save lists split into `CAMPAIGN` and `SKIRMISH`
  tabs and filter playthroughs by `RunIdentity` (`#493`), while `OPENTS.INI` can override the save directory (`#491`).
  [Always] `quick-save-keys-and-match`, `save-lists-by-kind`, `savedirconfig.h`

### Profiles and skirmish replays

- **Per-player profiles and `REC2` skirmish replays.** Profiles isolate `SUN.INI` overlays (`[Options]`, `[MultiPlayer]`,
  `[CnCNet]`, `[HostGame]`), `KEYBOARD.INI`, saves, `CAMPAIGN.INI`, `WDT.INI`, `STATS.INI`, `ACHIEVEMENTS.INI`,
  `LASTGAME.INI`, and **`COMMANDERS.INI`** (atomic cross-match skirmish AI memory). Skirmish `RECORD.BIN` recordings
  append a versioned **`REC2`** metadata footer recording `Network_Build_Id`, session/mode options, seats and pre-match
  commander expectations, restoring setup cleanly without altering `COMMANDERS.INI` and rejecting mismatched builds
  (legacy untagged recordings still attempt playback). [Always] `profile.cpp`, `replaymeta.h`

## Engine, modding and tools

### 64-bit Windows build, performance and crash handling

- **64-bit Windows (`x64`) engine and performance architecture.** Built with Visual Studio 2022 (MSVC 19.30+, CMake
  3.23+, C++20, SSE2) with pointer-truncation warnings as errors and `libm` FMA3 disabled for bit-identical math across
  CPUs. Adds a dedicated D3D11/12 render thread, multi-threaded picture preparation, specialized 4K GPU world shaders,
  auto-pruned 64 MiB PSO cache (`%LOCALAPPDATA%\OpenTS\Cache\pso`), incremental shroud walks, 24 MiB voxel cache, SIMD
  SSE2/AVX2 RGB565 blitters, loose-file theater directory index (`#530`), vendored bounds-checked **LZO 2.10**
  (`thirdparty/lzo`), bounded 2,000-cell route searches, single-player decoupled tick pacing when zoom is enabled
  (Fastest = 140 ticks/s), and an x64 crash handler writing minidumps, stack traces and debug logs to `Exceptions\`.
  [Always] `docs/BUILDING.md`, `x64-build.md`, `except.cpp`

### Automated tests, `simlint` and diagnostics

- **489 CTest checks, 4-rule `simlint` and in-process `DevBench` / `NetBench`.** Automated tests grew 10× from 47 to
  **489 CTest checks** across 486 test suites (`OPENTS_TEST_ON_BUILD=ON`). `simlint` enforces per-file determinism
  ratchets across **4 rules** (`wallclock`, `clibrandom`, `pointerkey`, `threads`). Developer options and CLI
  `-DEVBENCH` / `-DEVBENCHCTEST` run **32 in-process contract checks** and **6 closed-loop deterministic `NetBench`
  lockstep profiles** (`CLEAN_LAN`, `METRO_JITTER`, `LOSSY_WAN`, `PING_SPIKE`, `BLACKOUT_AND_CUT`, `CMD_WRAP_BURST`).
  External tooling adds `tools/netsoak/run_soak.ps1` (2–16 isolated loopback instances), `relay.py`, `compare_fcrc.py`,
  `syncdiff.py`, `OPENTS_HEAP_FILL`, `Debug\FRAMEPROF.TXT`, `crashcatch.py`, `hangwatch.py` and `pdbmatch.py`.
  `26.12.18` audit remediation closed state-serialization and CRC gaps across active RA2/YR type fields, wheeled turn
  state, match-decided frames and wind/gas simulation. [Development & always] `tests/`, `simlint.cpp`, `devsuite.h`, `netbench.h`, `docs/NETWORK_SOAK.md`

### OpenTS and Vinifera parity (`docs/OPENTS-ISSUES.md`)

- **262 of 281 open OpenTS issues implemented (plus Stages 2, 3 and 5 upstream ports).** `upstream-port-log.md` tracks
  ported OpenTS crash/bounds/gameplay fixes (Stage 2, ~45 tracker fixes, Stage 3 Groups A & B, Stage 5 through Dec 16,
  2026), and `docs/OPENTS-ISSUES.md` maps all **281 open upstream OpenTS issues** (2026-12-16 snapshot) directly to
  public source: **262 Implemented**, **4 Already Handled / N/A** (`#411` multi-format speech, `#450` `PipWrap`, `#485`
  launch global flag timing, `#542` Wine/Proton RmlUi briefing boxes), and **15 Out of Scope / Upstream-Only** (macOS
  Apple Silicon, upstream `tracker.cpp` refactor, RmlUi sidebar/cameo/Scene Tools requests, upstream research/observing
  tasks). [Always / Opt-in mod keys] `docs/OPENTS-ISSUES.md`, `upstream-port-log.md`

### Modding extensions and data-driven registries

- **INI composition, registries and expanded limits (`26.12.18`).** Supports nested `$Include` / `$Inherit` / `$Inherits`
  with cycle detection (`#292`, `#482`), replaceable **`EVA.INI`** announcements (`#401`), named **`[ArmorTypes]`** with
  per-armor `PassiveAcquire`/`Retaliate`/`ForceFire` and `Organic=` (`#291`, `#305`, `#440`), data-driven **`MOUSE.INI`**
  and **`ACTION.INI`** cursor registries (`#414`, `#415`), **`UI.INI`** (`[LoadingScreens]`, `[Pips]`, `[Ingame]`,
  per-side UI/tooltip/hover/bandbox/label styles), **`OPENTS.INI`** (`[Deployment]` window title, version, save folder
  and archive search paths), editable **`LANGRULE.INI`**, `ELOCAL`/`GENERIC`/`ISOGEN`/`SPEECH.MIX` archive hooks, PNG
  replacements for PCX, **32,766 waypoints** (`#295`), **two-byte `OverlayPack`** (`#294`), **>4 Tiberium storage
  types** (`#293`), and semantic locomotor INI aliases (`#160`). [Always] `inicompose.h`, `armorreg.h`, `evaregistry.h`, `actioncursorreg.h`, `multitibstorage.h`
- **Scripting, combat, spawner, transport and economy extensions (`26.12.18`).** Adds **500 signed 32-bit trigger
  variables** carried across missions (`#389`, `#405`), integer comparison events `56`–`79`, math actions `119`–`132`,
  house modifier action `135`, variable-substituted text, `HOUSE_ANY_HUMAN` (`-4`), string tutorial keys (`#271`),
  `QUARRY_HARVESTERS_ONLY`, `PersistTagsOnAIDeploy`, and attached trigger ambient sounds; rechargeable **Iron Curtain**
  system (`#302`, `#303`); reusable **aircraft spawner** (`Spawns*`, `RevealOnFire`, `NoSpawnAlt`, `#181`, `#298`) and
  **rocket / kamikaze spawner** (`RocketLocomotionClass`, `[RocketTypes]`, `KamikazeTracker`, `#297`); naval **`Ship`**
  locomotor (`Water` zone); **`IsVehicleTransport`**, `Size`, `SizeLimit` (`0x000254`); vehicle `Engineer=yes`;
  `TransformsInto`; `BurrowSpeed`/`BurrowSpeedModifier`; `VeteranSight`/`EliteSight`; per-type `Jumpjet*`, `CurleyShuffle`,
  `ReloadRate`, `CrewCount`, `OpportunityFire`, `EscortRange`, `AbandonTargetEscortRange`, `OmniFire`, `Suicide`,
  `CanPassiveAcquire`, `CanRetaliate`, `DecloakToFire`, `AILegalTarget`, `DontScore`; `BuiltAt`, `ExclusiveFactory`,
  `BuildTimeMultiplier`, `RequiredHouses`, `ForbiddenHouses`, custom prerequisite groups, installed upgrade
  prerequisites, `EligibleForAllyBuilding`, `HasPlayerNormal`, `TiberiumStorage`, `TiberiumModernQueues`,
  `HarvesterPreferLastRefinery`, `HarvestersPerRefinery`; Warhead `CellSpread`, `PercentAtMax`, `SnapToCellCenter`,
  `Volumetric`, `WallAbsoluteDestroyer`, `ScorchChance*`, `CraterChance*`, `CellAnim*`, `Torpedo`, `IceStrength`,
  `UseBridgeHealth`/`BridgeArmor`, `IsElectricBolt`; and full per-Tiberium, terrain-spreader, terrain-light, animation,
  cameo-sort and pip customization keys. All opt-in keys preserve original defaults when unset. [Opt-in / Modding]
  `docs/OPENTS-ISSUES.md`, `manual/data/ini-keys.yaml`

### Configuration files and `SUN.INI` reference

- **Project configuration files.** Alongside `rules.ini`, `firestrm.ini`, `AI.INI`, `AIFS.INI`, `SPATIAL.INI`,
  `TEMPERAT.INI` and `SNOW.INI` (loose), `EXPAND99.MIX` packs `YRPARITY.INI`, `MODES.INI`, `HORDE.INI`, `HORDECONT.INI`,
  `DISCARENA.INI`, `DROPSHIP.INI`, `MEGAWLTH.INI`, `MEATGRND.INI`, `SOLESURV.INI`, `TSPIKE.INI`, `HTOL.INI`,
  `WDTRULES.INI`, `ACHIEVEMENTS.INI`, `BUILDSEL.INI`, `BUILDTIP.INI`, `CHATTER.INI`, `IDLEANIM.INI`, `LATGEN.INI` and
  `Taunts\TAUNTS.INI`; `SUNFIRST.MIX` holds `art.ini`, `THEME01.INI`, `CNCNET.INI`, `WDTChoice.ini`, `MAPSEL01.INI` and
  `TACITUS.INI`. Optional deployment/modding files: `OPENTS.INI`, `UI.INI`, `EVA.INI`, `MOUSE.INI`, `ACTION.INI`,
  `LANGRULE.INI`. [Always] `game/README.md`
- **`SUN.INI` `[Options]` (Profile).** `GameSpeed`, `Difficulty`, `ScrollMethod`, `ScrollRate`, `AutoScroll`,
  `DisableEdgeScrolling` (no), `CameraZoom` (yes), `CameraZoomStart` (0), `ClickScheme` (0), `DamagedHealthBars` (yes),
  `HdUnitIndicators` (yes), `CampaignBuildQueues` (yes), `FirestormMissionMap` (yes), `ShowKeyHints` (no),
  `AutoAssignUpgrades` (yes), `RememberHabits` (yes), `AIChatter` (yes), `DetailLevel` (2), `SidebarCameoText` (yes),
  `UnitActionLines` (yes), `TargetLasers` (no), `BoxSelectSkipsHarvesters` (yes), `FilterBandBoxSelection` (yes),
  `ShowSuperTimers` (yes), `MovePreview` (yes), `HoldKeyboard` (yes), `ToolTips` (yes), `SubtitleMode` (`None`),
  `TextBackgroundColor` (0), `Taunts` (yes), `AutoSave` (yes), `AutoSaveMinutes` (5), `AutoSaveCount` (5),
  `AutoSaveInSkirmish` (yes), `MenuScanlines` (yes), `MenuNoise` (yes), `HoloShell` (yes), `ShellTheme` (0). [Profile] `options.h`, `options.cpp`
- **`SUN.INI` `[Video]` (Shared).** `ScreenWidth`, `ScreenHeight`, `Fullscreen` (yes), `WindowWidth`, `WindowHeight`,
  `StretchMovies` (no), `ScaleMode` (`PixelArt`), `IntegerScaling` (no), `VSync` (no), `Renderer` (0), `RenderFPS` (0),
  `HdrOutput` (0), `HdrPaperWhite` (0), `HdrPeakBrightness` (0), `CursorScale` (0), `VectorCursor` (yes), `IsoSort`
  (yes), `ShowHiddenObjects` (yes), `BuildingNightLights` (yes), `HeadlightBeams` (yes), `SmoothStructureAnims` (yes),
  `BlendGround` (yes), `GroundVariation` (yes), `GrassBlades` (yes), `Reflections` (yes), `WaterDepth` (no),
  `WaterDepthStrength` (0.8), `DamageDetail` (yes), `BuildingCollapse` (yes), `CollapseStyle` (`Crush`),
  `VehicleDestruction` (yes), `ImpactSparks` (`Normal`), `VoxelSupersample` (yes), `SmoothTurning` (yes),
  `VehicleIdleAnimations` (`All`), `LowPowerInterference` (yes), `ShroudFeatherWidth` (0.5), `ShroudBorderWidth` (0.25),
  `ShroudHaze` (1.0), `ShroudDebugOverlay` (no). (`GpuWorld`, `GpuPost`, `GodRays` and `SunShading` are removed/ignored.)
  [Shared] `options.h`, `options.cpp`
- **`SUN.INI` `[Audio]`, `[MusicPlaylist]`, `[Cheats]` and `[Accessibility]` (Shared).** `[Audio]`: `SoundVolume` (0.6),
  `VoiceVolume` (0.6), `ScoreVolume` (0.5), `IsScoreRepeat` (no), `ScoreRepeatMode` (1), `IsScoreShuffle` (yes),
  `IsScoreFade` (yes), `IsAmbient` (yes), `ExtendedAnnouncer` (yes), `AnnouncerDuck` (no), `AnnouncerDuckAmount` (1.0),
  `ExtendedUnitVoices` (yes), `IdleChatter` (yes), `ChatterVolume` (1.0), `BuildingSelectSounds` (yes),
  `IonStormInterference` (yes), `AmbientVolume` (0.7), `AmbientVehicles` (0.65), `AmbientInfantry`/`Aircraft`/`Weather`/
  `Base` (0.7), `AmbientEnvironment` (0.75), `EffectsWeapons` (0.65), `EffectsExplosions`/`Other` (0.6), `EffectsIncome`
  (0.4), `AudioMixPreset` (0), `DynamicMusic` (no), `AcousticReverb` (yes), `SuperweaponConcussion` (yes),
  `HeadphoneCrossfeed` (no), `FoleyDestruction` (yes), `RadioVoiceFilter` (yes), `SpatialCommandVoices` (yes),
  `DiegeticUiAudio` (yes), `SoundLatency` (9). `[MusicPlaylist]` toggles tracks; `[Cheats]` holds the 5 cheat switches;
  `[Accessibility]` holds all 25 accessibility keys (`HudColours`, `ScreenShake`, `ReduceFlashes`, `HudPopupBackground`,
  `HouseLogos`, captions, chat speech/voice). [Shared] `options.cpp`, `accessoptions.cpp`
- **`SUN.INI` `[CnCNet]`, `[Discord]`, `[HostGame]`, `[QuickReplies]`, `[Modifiers]`, `[Developer]` and `[Debug]`.**
  `[CnCNet]` (profile) stores relay, lobby, filter, LAN port and Discord mirrors; `[Discord]` stores `Status`, `Invites`,
  `AppId`; `[HostGame]` (profile) remembers lobby setup including `MultipleQueues`, `FriendlyFire` and `SharedCredits`;
  `[QuickReplies]` stores custom quick-chat strings; `[Modifiers]` mirrors modifier keys; `[Developer]` (when `[Debug]
  Developer=yes`) stores `FrameStats`, `InfantryAnimLog`, `HtolDemo`, `CliffJump`, `NetBenchProfile`, `WorldScaler`,
  `WorldSharpen` and 23 effect sliders; `[Intro] PlayIntro` defaults to `no`; `[WOnline]` and `[XWIS]` are retired and
  ignored. [Shared / Profile] `options.cpp`, `shellcncnet.cpp`, `session.cpp`, `devoptions.h`

### The manual

- **2,158 extracted INI keys and 1,249 change records.** The automated manual extractor and contract tests now cover
  **`2,158` extracted INI keys** in `manual/data/ini-keys.yaml` (`2,063` key pages, `63` system pages, `29` command
  pages) and **`1,249` change records** in `manual/changes/*.md` (`1,094` added by Definitive Edition, including `177`
  for `26.12.18`), resolving the earlier backlog. `releases.yaml` tracks every release from `0.1.0` through `26.12.18`.
  [Documentation] `manual/README.md`, `manual/data/ini-keys.yaml`, `manual/data/releases.yaml`

## Added content and credits

Assets outside upstream OpenTS and the original Westwood archives. "EA" denotes Electronic Arts / Westwood Studios
material (not GPL; never included in public source or public release packages).

### Packed project archives

- **Five project MIX archives (`pack_game_data.ps1`).** Most project assets moved from loose root files into 5 packed
  archives:
  - **`SUNFIRST.MIX`** (17 members, mounted ahead of `PATCH.MIX`): `art.ini`, `THEME01.INI`, `CNCNET.INI`, `WDTChoice.ini`,
    `MAPSEL01.INI`, `TACITUS.INI`, 8 SHPs (Mutant Hovel, Chameleon Spy, cameos, Armory anim), `HMEC.HVA` 16-frame stride
    fix, and patched `NOD1A.MAP` / `NOD5A.MAP`.
  - **`PCACHE.MIX`** (557 members): 71 SHP, 52 VXL, 22 HVA, 206 TEM, 206 SNO — 100 Tiberium-mutated trees, 84
    half-height cliff tiles + 16 ramps, narrow 2-lane/1-lane wood and concrete/steel bridges and wrecks, Montauk and Nod
    Tunnel Entrance, 30 turned-wheel variants, 8 Tiberian Dawn vehicles, Firehawk/Airstrip, Nod MCV/Sensor Array,
    Tiberium Spike, Chem Spray Infantry/FX, garrison overlays and cameos.
  - **`EXPAND99.MIX`** (135 members): 20 project INIs (`YRPARITY.INI`, `MODES.INI`, `HORDE.INI`, `HORDECONT.INI`,
    `WDTRULES.INI`, `ACHIEVEMENTS.INI`, `CHATTER.INI`, `SPATIAL.INI`, etc.), 107 PNG LAT/slope and snow-water masks, and
    8 WAVs (incl. UI SFX).
  - **`EXPAND98.MIX`** (1,098 WAVs; public variant ships Speech & Taunts only): 728 `Ambient` WAVs (EA), 41
    `BuildingSounds` WAVs (EA), 307 `Speech` WAVs (141 EVA, 136 CABAL, 30 Duel; synthetic OmniVoice), and 22 `Taunts`
    WAVs (EA).
  - **`EXPAND97.MIX`** (5,885 WAVs; full/private package only, EA): unit voice and idle chatter across 130 voice-set
    folders (41 Tiberium Wars, 23 Renegade, GDI, Nod, Forgotten, Civilian). [Packed game data] `modernization/package/manifest.json`

### Loose folders, HD cameos, fonts and material maps

- **229 HD cameos (`Cameos\`).** Expanded from 43 to **229 HD PNG cameos** (`manifest.json`), supporting 16×16 to
  2048×2048 PNG/PCX replacements in the v2 HUD with a 96 MB cache. Deleting any PNG restores the SHP original. [v2 HUD]
  `Cameos/manifest.json`
- **Eight fonts (`Fonts\`) and 9 material packs (`MatMaps\`).** `Fonts\` ships **8 TTF fonts** across 5 families
  (`Michroma-Regular`, `IBMPlexMono-Medium/SemiBold`, `Barlow-Medium`, `BarlowSemiCondensed-Medium/SemiBold/Bold`,
  `Oxanium`) with 5 SIL OFL 1.1 licence files. `MatMaps\` ships **9 `.MATP` GPU material packs** (`1,102` entries /
  `1,100` unique sprites) plus `bake_report.json`. [v2 shell & GPU world] `gpu_material_maps.md`, `manifest.json`
- **Captions, music, cutscenes, Piper TTS and Discord bridge.** `Captions\en\` ships **57 WebVTT files** (1,132 cues)
  and **`speech.csv`** (912 rows). Full packages additionally bundle `Music\` (134 added Renegade / Tiberian Dawn
  Remastered / Red Alert Remastered WAVs — the 21 unused MP3s were removed; stock music remains in `scores.mix`),
  `cutscenes\` (12 MP4s: 7 Starlight-upscaled menu loops in `_Upscale\` + 5 HD sidebar transmissions in `Rerender\`),
  `Piper\` (375 files: Piper 2023.11.14-2 MIT, ONNX Runtime MIT, eSpeak NG GPL-3.0-or-later, 2 public-domain-trained MIT
  voices), and `Discord\` (`discord-bridge.exe` MIT, proprietary `discord_partner_sdk.dll` v1.10.19337, notices).
  `Shell\` holds 45 art/data files (holotable Earth maps, refitted `CAMPAIGNMAP.TXT`, 360-territory `WDTMAP_V2.TXT`,
  HUD metallic panels/icons, spinning faction emblems, `GDSS_PHILADELPHIA.PNG`, `TUNNEL_ENTRANCE.PNG`, `TSDEFLINE.PNG`,
  12 zoom-filter demo previews). [Public / Full package] `definitive_credits.md`, `manifest.json`

### Third-party libraries and credits

- **Compiled dependencies and credits.** `Game.exe` links `bgfx`/`bx`/`bimg`/`tinystl` (BSD 2-Clause), DirectX/Vulkan/
  OpenGL/RenderDoc headers and `astc-encoder` (MIT / Apache-2.0), **LZO 2.10** (`thirdparty/lzo`, GPL-2.0-or-later),
  **miniaudio v0.11.26** + `dr_wav` (Unlicense/MIT-0), FidelityFX CAS (MIT), xBR (MIT), xBRZ (GPL-3.0 + MAME), and
  `hqx` (LGPL-2.1-or-later), with ported fixes/protocol references credited to OpenTS, `ts-patches`, `Vinifera` and
  `CnCNet` (`THIRD_PARTY_NOTICES.md`, `ACKNOWLEDGEMENTS.md`). [Always] `THIRD_PARTY_NOTICES.md`, `shellcredits.cpp`

### Prepared, not installed

These exist outside the shipped game or are inactive, and are not counted above.

- **True-colour sidecar sprites (`.TC32`).** Engine support is live in the GPU view, while experimental Light Infantry
  `.TC32` assets remain parked outside the install.
- **Unreferenced loose art.** `Shell\TSLOGO.PNG`, `EXPAND99\comloop6.wav`, 14 code-disabled `FSMAP_*` Firestorm map
  voice briefings, and 21 unreferenced `*ICON.SHP` cameos in `PCACHE.MIX`.
- **Disabled/Developer-only content.** `TACITUS.INI` (`TacitusFragments` mode code-disabled) and `HTOL.INI` (`GAAIRS` +
  `FIREHAWK`, active only in Definitive skirmish with `[Developer] HtolDemo=yes`).

## Compatibility

Summary only; not counted.

- **Saves.** Loads OpenTS `0.1.0` (`0x000100`, marked `(old)`), OpenTS `0.2.0` (`0x000200`, Battle/Definitive), and all
  consecutive Definitive stamps `0x000201` through **`0x000265`**. Vanilla Tiberian Sun saves are refused. 64-bit builds
  load 32-bit saves (`< 0x000234`) by zero-extending 4-byte identities; 32-bit builds refuse 64-bit saves
  (`>= 0x000234`). Saves made in `26.12.18` (`0x000265`) do not load in earlier builds. Legacy Classic and CnCNet saves
  resume on their original rulesets.
- **Multiplayer.** Requires identical `26.12.18` x64 build (`Network_Build_Id = 0xE51A0C12`), matching rules/art/AI/
  Firestorm/`MODES.INI`/mode-overlay/`LATGEN.INI`/`TSPIKE.INI`/map/shroud-art/theatre-data/tree digests, matching
  `SyncParts` revision (`2`), matching `DropCut` protocol (`0x0D200001`), and matching `Taunts\`. **Incompatible on the
  wire with stock OpenTS** (25 added events `36`–`60`, 18-byte `FrameInfo`, extended LAN packet, strict handshake) and
  with earlier Definitive releases (`<= 26.12.17`, since `26.12.18` wind, drifting gas and falling-bridge impacts affect
  simulation).
- **Replays.** `REC2` skirmish recordings verify exact `Network_Build_Id` (`0xE51A0C12`) and reject mismatched builds;
  older untagged `RECORD.BIN` files still attempt playback.
- **Original game data.** Public packages and this repository distribute zero original Westwood/EA archives, movies or
  music; an existing copy of *Tiberian Sun* and *Firestorm* is required to play.

## Retired and disabled features

Summary only; not counted.

- **Classic and CnCNet lobby selection (`0.2.34`).** Hidden for new matches (`Rulesets::Offered` returns true only for
  Definitive); reachable only by loading older saves made on them.
- **Retired/disabled modes.** `Musical Chairs` and `Sniper Arena` retired (`26.11.6`); `TimedBattle` removed (replaced
  by the universal Time Limit lobby option); `Tacitus Fragments` disabled (`TACITUS_FRAGMENTS_ENABLED = false`).
- **Retired lobbies and legacy transports.** Westwood Online (`[WOnline]`), **XWIS** (`26.12.0`, `[XWIS]` ignored),
  modem/null-modem and IPX (UDP only).
- **Retired engine/rendering/unit features.** Software world renderer (`GpuWorld`/`GpuPost` toggles removed); DirectSound
  audio backend (replaced by miniaudio); Excavators (`GEXC`/`NEXC`, replaced by `PaveLevels` pavement); volumetric god
  rays (`26.12.12`); Glow lights mode toggle (spotlight-only); veinhole radial glow and yellow vein-damage ring;
  settled Video toggles (`SunShading`, `Weather`, `SkyClouds`, `ContactShadows`, `SinkingLaserTurrets`, atmosphere
  presets); `-CD<path>` flag (use `-DATADIR=`/`-USERDIR=`).
- **Developer-gated demo.** GDI Airstrip (`GAAIRS`) and Firehawk (`FIREHAWK`) require `[Debug] Developer=yes` and
  `[Developer] HtolDemo=yes` in skirmish (`26.12.6`).

## Not yet built and next-generation branches

Summary only; not counted.

- **Unmerged next-generation branches (not in `26.12.18`).** Hybrid rollback netcode (`rollback-6301`, see
  `rollback_netcode_plan.md`) and the SDL3 / pure-C++ `OTSV` save-format recoupling branch (`recouple-6200`) are active
  separate branches and are **not** part of `26.12.18`.
- **Release replay browser / observer playback UI.** `REC2` skirmish metadata and the 16-house live Observer HUD are
  built, while a dedicated replay browser and playback transport UI remain unbuilt.
- **In-game "Changes from OpenTS" viewer.** No main-menu screen opens this document inside `Game.exe`; it is read on
  GitHub and in `modernization\docs\`.
- **Accessibility Milestone 2.** Colour-blind palettes, UI scale slider, sticky modifier keys, per-player chat mute,
  photosensitivity scan and non-speech sound captions remain unbuilt.
- **Remaining interface & AI wishlist items.** Per-card individual build hotkeys, tech-tree overlay, CnCNet clan tags,
  in-game CnCNet/LAN room observer seating, dedicated per-support-power EVA ready announcements, and a 4th skirmish AI
  difficulty tier (Brutal exists only in Horde Defence).

## Open points

Summary only; not counted.

- **Inert keys still in `YRPARITY.INI`.** `VeteranCombatFormula`, `LeaveRubble`, `ClickRepairable`,
  `BuildingAbandonedSound`, `TiberiumDamageEnabled`, `[ShieldTypes]`, `[RadiationTypes]`, `[Sidebar]` and
  `[SidebarTabbed]` have no engine consumers; `BalloonHoverPathingFix`, `FixPiggybackState` and `OpenToppedRangeBonus`
  are parsed (and `OpenToppedRangeBonus` serialized/CRC'd at `0x000265`) without runtime callers. (`[ArmorTypes]` is
  now active via `ArmorReg`.)
- **Non-functional `[APC] OpenTopped=yes`.** `Cargo.Fire_Open_Topped` triggers only inside `UnitClass::Fire_At` when
  the transport fires its own weapon; because the Amphibious APC carries no weapon, passengers do not fire from inside
  it.
- **Credits & README minor sync items.** `code/shellcredits.cpp` credits Michroma and IBM Plex Mono but has not yet
  added the 3 newer OFL font families in `Fonts\` (`Barlow`, `Barlow Semi Condensed`, `Oxanium`); `README.md` still
  refers to "three selectable rulesets" and "13 game modes" whereas `26.12.18` offers Definitive for new matches and 16
  active modes in `MODES.INI`.
- **Live multi-machine verification.** While all 489 CTest checks and closed-loop `NetBench` profiles pass, several
  `26.12.17`–`26.12.18` additions (Shared Credits / Give Credits, defeated-ally shared win, half-cliff theatre digests,
  vehicle transports and many opt-in modding keys) have primarily automated test coverage rather than live multi-PC
  sessions.
- **Stale fallback & provenance notes.** `modernization\ini\YRPARITY_COMPLETE.INI` remains a stale fallback if
  `YRPARITY.INI` is missing (always packed in `EXPAND99.MIX`). Provenance of the 134 added `Music\` WAV tracks and
  `CHAMSPY.SHP` remains unrecorded.

## Sources

Verified directly against the public `26.12.18` `TiberianSunDefinitive-Edition` repository (`main` commit `8380afb1`,
matching engine `OpenTS-src` commit `438a7761`), `git log e7f25965..438a7761`, `docs/OPENTS-ISSUES.md`,
`modernization/docs/upstream-port-log.md`, `manual/changes/*.md` (1,249 records), `manual/data/ini-keys.yaml` (2,158
keys), `manual/data/releases.yaml`, release patch notes `PATCH-NOTES-26.11.26.md` through `PATCH-NOTES-26.12.18.md`,
`dist/CHANGES-from-OpenTS.md`, `game/EXPAND99/*.INI`, `modernization/package/manifest.json`, and core engine headers
and sources (`gamemode.h`/`cpp`, `savestamps.h`, `event.h`, `options.h`/`cpp`, `accessoptions.h`/`cpp`, `hud.cpp`,
`shellmenu.cpp`, `shellsetup.cpp`, `audioengine.cpp`, `audiodsp.h`, `cheats.cpp`, `queue.cpp`, `unit.cpp`, `house.cpp`).
