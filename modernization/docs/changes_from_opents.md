# Changes from OpenTS

Tiberian Sun Definitive Edition is a 64-bit Windows fork of [OpenTS](https://github.com/OpenTS-Developers/OpenTS), the
open-source reconstruction of *Command & Conquer: Tiberian Sun* and *Firestorm*. Where OpenTS focuses on a faithful
cross-platform engine rebuild and incremental modding parity, Definitive Edition pairs that foundation with a mandatory
32-bit GPU battlefield, a 3D holographic menu shell and redesigned faction/observer HUDs, a unified 48 kHz DSP audio
engine, a third theatre (Pacific Northwest), an expanded Definitive gameplay ruleset with 16 game modes, a 9-stage
fair-vision skirmish AI, a 360-territory World Domination Tour, integrated multiplayer lobbies, and broad Vinifera and
OpenTS modding support.

- **Baseline compared:** Upstream OpenTS commit `e7f25965` (2026-09-05), the merge base of `modernization` and OpenTS
  `main`, plus later upstream fixes and parity items tracked in
  [`upstream-port-log.md`](upstream-port-log.md) and [`docs/OPENTS-ISSUES.md`](../../docs/OPENTS-ISSUES.md).
- **Edition state:** Release `26.12.19` (`TiberianSunDefinitive-Edition` `main` commit `60ef59c7`) and the `26.12.20`
  pre-release branch merged on `modernization` (`50035c0a2`, 2026-12-25) — **2,091** non-merge commits (**2,574**
  total) across **5,189** changed files (`+905,933` / `-48,947` lines).
- **Companion references:** This document highlights what the edition changes and organizes those additions by track.
  For per-change engineering history see [`manual/changes/`](../../manual/changes) (**1,389** records, **1,234** added
  by the edition); for every INI key, scripting action and command see [`manual/`](../../manual/README.md) (**2,214**
  extracted INI keys); for issue-by-issue upstream parity see [`docs/OPENTS-ISSUES.md`](../../docs/OPENTS-ISSUES.md)
  (**262 of 281** open upstream issues implemented).

---

## Major pillars

The nine largest departures from upstream OpenTS:

1. **Mandatory 32-bit GPU battlefield, HDR10 and dynamic water.** Replaces OpenTS's 16-bit software renderer with a
   true-colour Direct3D 11, Direct3D 12 and Vulkan world renderer (`F11` toggles Classic 1999 visuals on the GPU). Adds
   HDR10 swap-chain output, sun and cliff height shadows, per-pixel lighting and tapered vehicle headlights, a dual-layer
   GPU water wave simulation with wakes, coastal surf and breaking concrete dams, six weather environments with
   synchronized wind, surface-based building collapses, optional true-colour HD artwork, and real-time 3D GPU walkers.
2. **Pacific Northwest third theatre, Huge/Gigantic maps and live railways.** Introduces a full third theatre
   (`PACIFICNW`) beside Temperate and Snow — coastal rainforest, mountain massifs and glaciers, Lions Gate suspension
   and concrete arch bridges, curved ramps, collapsible slopes, creeks, small towns, civilian airports, and
   non-playable mountain/forest/sea scenery beyond the map border. Pairs with a symmetric random map generator
   supporting **Huge (230)** and **Gigantic (350)** maps, cohesive road networks, and live neutral monorail traffic.
3. **3D Holotable shell, hardware Field HUDs and 16-house Observer mode.** Runs menus, briefings, campaigns and the
   World Domination Tour on a native 32-bit 3D holographic Earth projection. Replaces the 1999 sidebar in play with
   faction-styled GDI and Nod hardware panels (20-segment silo and power LED meters, weather/moon/wind compass, notched
   command bar, passenger roster, four radial wheels) and a dedicated **16-house Observer HUD** with live comparison
   metrics, read-only house inspection and a clickable 100-event activity feed.
4. **Definitive ruleset, 16 game modes and a living battlefield.** Every new match runs the Definitive ruleset (keeping
   Classic and CnCNet internally so older saves load intact). Adds 16 active modes — led by **Reinforcements**, **Horde
   Defence**, **Horde Defence: Continuous**, **16-player Sole Survivor** with a Shrinking Zone, **Megawealth**,
   **Unholy Alliance**, **Siege**, **King of the Hill** and **Disc Arena** — alongside garrisonable civilian buildings,
   capturable tech structures, seven 3-level support powers, universal rank bonuses, seven habitat-bound Tiberium
   wildlife species, living xeno-flora, tactical flares, and restored or new faction units.
5. **Modern unit control, pathfinding and base construction.** Adds four persistent combat stances, attack-move,
   reverse move, scout, prone hold, 4-tier role formation previews, fire on the move, wheeled racing-line cornering,
   cliff leaping integrated directly into A*, smart multi-engineer dispatch, healer triage and escort, per-factory
   build queues across up to 24 Barracks and 24 War Factories, cell-priced wall planning, and ground-levelling
   pavement.
6. **Fair-vision Skirmish AI and named commanders.** Replaces omniscient skirmish scripts with a 9-stage computer
   player that acts strictly on scouted intelligence, dispatches dedicated recon, gathers staged multi-route armies,
   adapts unit counter-weights mid-match, runs 6 distinct playstyles, manages Tiberium silo storage, and seats 12 named
   GDI and Nod commanders who remember observed player habits across solo matches.
7. **Global 360-territory World Domination Tour and 3D globe campaigns.** Expands the World Domination Tour to 12
   theatres and 360 territories with named commanders and 10 optional battle challenges, brings the 3D holographic
   globe Operations Map to both Tiberian Sun and Firestorm campaigns (restoring Westwood's cut Firestorm text
   briefings), and adds HD MP4 cutscene playback and a Campaign Cutscene Archive.
8. **Unified 48 kHz DSP audio engine and single-page Accessibility.** Replaces DirectSound completely with a 10-bus
   miniaudio engine featuring biome-adaptive outdoor FDN reverb, superweapon concussion, destruction/train/ice foley,
   combat-reactive Dynamic Music, a 155-track jukebox, 129 new EVA/CABAL announcements and 5,885 unit voice lines —
   paired with WebVTT cutscene and announcer captions, 64-bit Piper neural chat read-aloud, off-by-default screen
   shake, and comprehensive flash reduction.
9. **Hardened 64-bit multiplayer, integrated lobbies and modding platform.** Moves the engine to 64-bit Windows with
   built-in CnCNet, broadcast LAN and out-of-process Discord Social SDK lobbies, strict pre-match rules/map/RMG-ground
   verification, 4-part live desync diagnosis, host-arbitrated drops and packet relay, sealed LAN datagrams, **262 of
   281** upstream OpenTS issues implemented, data-driven INI registries, 500 trigger variables, 32,766 waypoints, and
   2,214 documented INI keys.

---

## Contents

- [Major pillars](#major-pillars)
- **Track 1 — Gameplay, World & AI**
  - [Rulesets and game modes](#rulesets-and-game-modes)
  - [Structures and units](#structures-and-units)
  - [Orders, movement and production](#orders-movement-and-production)
  - [Skirmish AI and named commanders](#skirmish-ai-and-named-commanders)
  - [Campaigns, World Domination Tour and maps](#campaigns-world-domination-tour-and-maps)
- **Track 2 — Interface, Visuals, Audio & Accessibility**
  - [Menus, Field HUD and Observer mode](#menus-field-hud-and-observer-mode)
  - [GPU renderer, water, weather and HD artwork](#gpu-renderer-water-weather-and-hd-artwork)
  - [Audio engine and Accessibility](#audio-engine-and-accessibility)
- **Track 3 — Multiplayer, Engine, Modding & Content**
  - [Multiplayer, netcode and saves](#multiplayer-netcode-and-saves)
  - [Engine architecture and modding platform](#engine-architecture-and-modding-platform)
  - [Added content and credits](#added-content-and-credits)
- [Compatibility, retired features and unmerged work](#compatibility-retired-features-and-unmerged-work)

---

## Rulesets and game modes

Gameplay, unit, economy and AI changes in Track 1 belong to the **Definitive** ruleset unless noted as universal.

### Rulesets and match setup

- **Definitive ruleset for every new match.** OpenTS ran only the archived stock rules. Definitive Edition plays every
  new campaign, skirmish, World Domination Tour, LAN and CnCNet match on the **Definitive** ruleset (loose `rules.ini`,
  `firestrm.ini`, `AI.INI` and `AIFS.INI` layered with `YRPARITY.INI`, `TSPIKE.INI` and active mode overlays). Every
  Definitive key resets cleanly at match start so rules never leak between matches.
- **Classic and CnCNet retained for legacy saves.** The archived **Classic** ruleset and **CnCNet** (Classic plus the
  CnCNet Veteran Balance Patch v2.50 in `CNCNET.INI`) remain in the engine solely so older saves created on them load
  and play out under their original rules.
- **Tiberian Sun or Firestorm selection.** Skirmish setup and multiplayer rooms provide a Game toggle between Tiberian
  Sun and Firestorm that filters the map list accordingly and prevents guests without Firestorm installed from readying
  up in Firestorm rooms.
- **Expanded lobby rules.** Beyond the original switches, lobbies add **Shroud** (unexplored map starts black),
  **Active weather** (off forces clear skies), **Ion storms** (`Auto` / `On` / `Off`, where `Auto` triggers only on
  crystal, swamp or blue-mold maps), **Support powers**, **Multiple build queues**, **Friendly fire**, **Shared
  credits** (pooling allied funds, or manual **Give Credits** donations via `Ctrl+G` when off), **Ambient trains**
  (live neutral monorail traffic on railway maps), **Shrinking zone** (Sole Survivor), and **Time limit** (`Off` or
  `5`–`60` minutes, scored by enemy value destroyed with sudden death on ties). Modes can lock any of the 16 boolean
  rules on or off.
- **Synchronized delivered match starts.** Skirmish and multiplayer starting armies arrive by air or underground — GDI
  via **Dropship** and Nod via tunnelling **Montauk** — on a single lockstep timetable. Orders, damage, AI and mode
  clocks stay locked until every starting unit is on the ground ("Establishing battlefield control. Stand by.").
  Campaigns and modes with custom starts keep their own openings.

### Headline game modes

- **Reinforcements.** Base-building is disabled (`MODES.INI`). GDI fights from the restored **Dropship Bay** with
  **Dropship** waves while Nod fights from the **Tunnel Entrance** with tunnelling **Montauk** waves arriving every 60
  real seconds. Pressing `K` opens a faction loadout drawer (G.D.S.S. Philadelphia or Tunnel Entrance) to assemble two
  8-seat/8-ton transports from a tech-tiered unit catalog with presets and Repeat Last; pressing `L` sets a forward
  landing zone. Intact bays pay a regular stipend while their owner holds at least one indestructible **Tiberium
  Spike**, and three neutral drop zones pay bonus credits and accelerate the holder's wave clock. Capturing an enemy
  bay converts it to your faction's wave hub.
- **Horde Defence and Horde Defence: Continuous.** One to four players (Co-op or Versus) defend their Construction Yards
  against escalating waves of infantry, vehicles and Banshee air raids entering from marked edges (or arriving by
  dropship and jumpjet if water or broken bridges block foot access). Players build vehicles (except MCVs), aircraft,
  defences and support powers while superweapons stay off; tech level climbs every 5 waves, clearing a wave pays a
  yard bounty, and 30-second breaks allow `Send Now` (`Alt+N`) or voting difficulty up through `Easy`, `Normal`, `Hard`
  and `Brutal` across 30, 50, 100 or Endless levels on game-time clocks. **Horde Defence: Continuous** removes rest
  breaks after a 5-minute buildup, launching overlapping waves every 75 game seconds.
- **Sole Survivor and Sole Survivor: Deathmatch.** Supports up to **16 players** (with 8 extra house colours, spread
  open-ground spawns and dedicated `SS_*.MAP` arenas). Each player commands a single hero — **Ghost Stalker** for GDI or
  **Cyborg Commando** for Nod — delivered by invulnerable transport with crates forced on (featuring one-shot Ion
  Cannon, Multi-Missile and Chemical Missile crates plus 1–3 soldier squad crates). One-life Sole Survivor closes a
  7-phase **Shrinking Zone** inward across the playable map; **Deathmatch** respawns fallen heroes after 15 seconds to
  a 10-kill limit.
- **Megawealth.** Removes all Tiberium, blossom trees, refineries and harvesters. Every blossom tree and Tiberium field
  on the map converts at load into a capturable **Tiberium Spike** (up to 4 per player, keeping those nearest each
  start), paying 225 credits on capture and 270 credits per game minute while waiving refinery prerequisites on War
  Factories and Radars.
- **Unholy Alliance.** Every player starts with both a **GDI MCV** and a **Nod MCV**, unlocking both factions' full
  tech trees alongside starting Forgotten infantry and barracks access to Forgotten units without needing a Mutant
  Hovel.
- **Siege, King of the Hill and Disc Arena.** **Siege** enforces a 5-minute opening ceasefire (blocking attacks,
  damage, captures and infiltration between players while AI builds defences only). **King of the Hill** places a
  4-cell centre hill that wins the match once held uncontested for 5 cumulative minutes, with guarding units holding
  their hill post instead of chasing targets off it. **Disc Arena** is a 10-minute GDI-only arena with no bases and
  timed dropship waves of Disc Throwers scored by kills.
- **Standard and variant modes.** **Battle** (standard game), **Free For All** (no teams or alliances), **Team
  Alliance** (fixed teams, adjacent ally starts, allies resent attacks on teammates), **Duel** (1v1 on ≤4-player maps),
  **Meat Grinder** (fast production and veteran starting armies), and **Land Rush** (everyone starts clustered at map
  centre and races outward to claim base sites).

### Crates, civilians and single-player cheats

- **Crates, superweapon kill credit and neutral civilians.** Map-placed overlay crates remain active in skirmish and
  multiplayer, random crates last 1.25× longer without wasting spawns over water or impassable terrain, and kills from
  Ion Cannon, Multi-Missile, Chemical Missile (including gas), Hunter-Seeker and Firestorm walls credit the firing
  house. Passive civilian houses (`MultiplayPassive=yes`) are ignored by AI attacks and superweapons outside campaigns,
  preserving towns and parked cars.
- **Unrated single-player cheats.** Options > Game offers five pre-match switches for local skirmish and campaign play
  (**God mode**, **Moneybags**, **Social Engineering**, **Manifest Destiny**, **I can see everything**). Cheats are
  locked out of multiplayer and observers, and any cheated match is stamped `"CHEATS - UNRATED"` so it records no
  statistics, medals, achievements or World Domination Tour progress (a cheated campaign win still unlocks the next
  mission without overwriting rated records).

---

## Structures and units

In-game hover labels show only a short name (and at most a state tag like `(offline)`), while `BUILDTIP.INI` provides
sidebar descriptions. The functional differences from stock Tiberian Sun and OpenTS are below.

### Faction additions and restored units

- **Nod MCV and Mobile Sensor Array.** Nod builds its own grey MCV (`NMCV`, undeploying cleanly from Nod Construction
  Yards while preserving faction build lists) and grey Mobile Sensor Array (`NLPST`, deploying into `NADPSA`), making
  GDI's sensor array GDI-only.
- **Chem Spray Infantry (`WEEDGUY`).** Restored cut Nod trooper trained at the Hand of Nod (tech 4, Tiberium-immune).
  Its green chemical stream damages standard targets, **heals Tiberium-friendly lifeforms** automatically on guard
  (mutants, cyborgs, fiends, visceroids, floaters, chem troopers, Umagon, Ghost Stalkers), and has a 25% chance to
  spawn a neutral baby visceroid from infantry kills.
- **Trainable Chameleon Spy (`CHAMSPY`).** Trained by Nod (Hand of Nod + Tech Center, tech 6) with Red Alert 2-style
  infiltration: entering an enemy Radar blacks out radar for 45 s and shares vision; Power Plants cut enemy power for
  30 s; Refineries or Silos steal 50% of credits (up to 5,000, alerting both sides); a GDI Upgrade Center secretly
  hijacks its next Ion Cannon shot onto itself and disables any Threat Rating Node. Selecting an infiltrated building
  reveals enemy factory progress, cash and superweapon charge to you and your allies.
- **Trainable Umagon, Orca Transport and Montauk.** GDI can train **Umagon** (`UMAGON`, limit 1, tech 7) and build the
  **Orca Transport** (`OTRAN`, speed raised from 9 to 12, tech 6) at Helipads. Nod's subterranean **Montauk** (`MNTK`)
  and **Tunnel Entrance** (`NATUNL`) serve delivered match starts and Reinforcements waves.
- **Forgotten Mutant Soldier and Medic.** Forgotten Mutant, Mutant Soldier, Mutant Sergeant and the added **Mutant
  Grunt** (`MGRUNT`) are unified into one trainable **Mutant Soldier** entry that randomizes four ways across sprites
  and voices; the **Forgotten Medic** heals strictly Tiberium-healable infantry (`TiberiumHealOnly=yes`).

### Weapons, mines, tactical flares and unit upgrades

- **Mammoth Mk. II chin gun and Devil's Tongue crusher rollers.** The Mammoth Mk. II (`HMEC`) mounts an independent
  automated Vulcan chin gun that tracks and engages ground targets while the main railguns fire or move. The Devil's
  Tongue (`SUBTANK`) drives spinning nose crusher drums (`TertiaryWhileMoving`) that grind touched enemies in its
  forward arc while moving or firing flame streams and shred enemy sandbag walls (`GASAND`) in roughly a second.
- **Proximity EMP Limpet Drone, foot-laid land mines and Cyborg refits.** In skirmish, multiplayer and WDT, deployed
  Limpet Drones act as proximity EMP mines (detonating a 2-cell, 90-frame EMP burst when any non-allied ground unit
  comes within 1.5 cells; campaigns keep the original latch-on drone). **Disc Throwers** and **Rocket Infantry** carry
  5 visible anti-vehicle land mines (`LANDMINE`) laid via Deploy and refilled free at matching barracks. **Cyborgs**
  and **Cyborg Commandos** that lose their legs can enter an allied Hand of Nod to emerge walking at full strength.
- **Tactical illumination and emergency flares.** Deployed illumination, emergency and landing flares cast real
  battlefield light that counters night-time accuracy penalties, available on opted-in infantry (`FlareType=`,
  `Flares=`) and via the `SUPER_ILLUM_FLARE` support power.
- **Anti-air, weapon streams and utility roles.** Nod **Attack Cycles** (`BIKE`) and **Cyborg Commandos** (`CYC2`) can
  engage aircraft and airborne jumpjets alongside upgraded **Banshee** homing torpedoes; **Cyborg Reaper** webs fire
  only at unheld hostile infantry (using rockets against vehicles, structures or force-fire ground); **Attack Buggies**
  and **Component Tower Vulcans** fire continuous split-damage streams that preserve full DPS across armor rounding;
  `C4=yes` heroes can demolish bridges via **bridge repair huts** (`CABHUT`); **Light Infantry** and **Engineers** can
  commandeer neutral parked civilian vehicles; and nine hero/artillery units see over walls.

### Tiberium wildlife, living flora and hazards

- **Seven habitat-bound Tiberium wildlife species.** Non-snow skirmish and multiplayer maps (toggled by **Tiberium
  life** on random maps) host up to 24 neutral creatures tied to terrain habitats: **Young Floater** (water packs with
  chained water shock that mature into Tiberium Floaters during ion storms), **Cascade Siphon** (waterfall/dam pools,
  slowing passing units), **Dredge Amalgam** (submerged open-water acid ambusher), **Silt Visceroid** (shore/swamp
  ambusher), **Storm Cyst** (airborne ion-storm drifter bursting into gas and ore), **Ion Kite** (cliff-rim creature
  absorbing and discharging storm lightning), and **Mole Hound** (blind urban/tunnel pack hunter drawn to motion and
  weapons fire).
- **Organic Tiberium, Living Xeno-Flora, Blue Tiberium chain blasts and gas vents.** Skirmish/MP Tiberium grows and
  spreads cell-by-cell while mutating 25 tree types through blighted, crystallized and blossom stages; **Living
  Xeno-Flora** colonies spread around Tiberium and shorelines on non-snow random maps (with blue-heart plants seeding
  ore); **Blue Tiberium** chain-reacts rapidly with flying shards and larger blasts from ore-carrying `TiberiumExplosive`
  vehicles; veins climb slopes; and Pacific Northwest **ground vents** (`GasVent=yes`) vent toxic gas every ~45 s that
  injures unprotected infantry down to 30% health.

### Capturable tech structures and neutral objectives

All functional tech structures can be repaired but never sold (`TechBuilding=yes`), default to capturable under
Definitive, and fly a wind-animated **wrench flag** (yellow while neutral, house-coloured with a black or white wrench
emblem when captured, and tattered when badly damaged):

- **Tech Hospital (`CAHOSP`) and Tech Mech Bay (`CAMACH`).** Each captured Hospital passively regenerates all owned
  infantry map-wide (stacking up to 2, alongside enter-to-heal). Each captured Tech Mech Bay — using dedicated `CAMACH`
  art on random maps while keeping legacy `CITY19`/`ABAN16` gas stations working on existing maps — passively repairs
  all owned ground and naval vehicles map-wide (stacking up to 2).
- **Mutant Hovel (`CA0008`) and Civilian Armory (`CAARMR`).** Holding a Mutant Hovel unlocks the Mutant Soldier at your
  barracks. Holding Civilian Armories automatically promotes newly produced units and Reinforcements waves: 1–2
  Armories train **Veterans**, and **3 Armories train Elites** (capped at Veteran when rank bonuses are off).
- **Civilian Array threat sensor (`CASENSOR`) and Threat Rating Node.** In skirmish and multiplayer, holding `CASENSOR`
  (cloned from `CAARAY` so campaign arrays stay plain objectives) draws house-coloured dotted lines through shroud and
  fog from enemies attacking your base and dashed lines to target diamonds for enemies ordered within 8 cells of your
  structures. GDI can also build the restored **Threat Rating Node** Upgrade Center plug (limit 1, permanently lost if
  destroyed, sold or infiltrated) for the same map-wide warning display.
- **Abandoned War Factory (`CAOLDWF`) and OLL War Factory (`GAOLLW`).** Random maps place a ruined neutral `CAOLDWF`
  compound whose holder can build **8 First Tiberium War vehicles**: Light Tank (`TD1TNK`), Medium Tank (`TD2TNK`),
  Mammoth Tank (`TD4TNK`), Humvee (`TDJEEP`), APC (`TDM113`), MLRS (`TDMLRS`), fixed-barrel Field Artillery (`TDARTY`)
  and Flame Tank (`TDFTNK`). Maps and mods can also place the **OLL War Factory** (`GAOLLW`), featuring configurable
  build-speed multipliers and synchronized front-door unit exits.
- **Tiberium Spike (`TSPIKE`), Tech Silos and Offshore Processing Platform.** `TSPIKE` uses dedicated Tiberium Wars
  spike art (`CASPIK`) and pays 225 credits on capture plus 270 credits/game minute. Random maps and scenarios also gain
  pre-stocked **Civilian Tech Silos** (half-full Riparius), **OLL Blue Tiberium Silos** (Vinifera fill stages and blue
  glow), and coastal water-bound **Offshore Processing Platforms**.

### Civilian building garrisoning

- **43 garrisonable structures.** Eight infantry types (Light Infantry, Disc Thrower, Rocket Infantry, Cyborg, Forgotten
  mutants and Umagon) can garrison 43 civilian building types (5, 8 or 10 seats), firing from windows at 120% weapon
  range while earning veterancy and displaying wall-hugging sandbags (aligned cleanly to both square and rectangular
  `4×2`/`2×4` footprints), house-coloured window barricades and roofs, roof flags (`GARFLAG`) and occupant pips.
- **Clearing garrisons and campaign safety.** Disc Throwers and Ghost Stalkers clear enemy garrisons on entry, while
  flame and chemical warheads burn or gas occupants from outside (chemical spray heals Tiberium-friendly occupants).
  Occupants auto-eject at Condition Red (25%), mission-critical heroes survive collapses, and garrisoning never
  prematurely trips campaign `destroyed` or `entered` triggers.

### Base structures, walls and levelling pavement

- **Buildable Light Tower and Light Post (`GALITE`).** Both factions can build the **Light Tower** (tech 1, cycling
  through 6 searchlight modes: Circle enemy-tracking, Sweep North/East/South/West, and Hold) and **Light Post**
  (`GALITE`, tech 1, cycling 7 custom lamp colours plus Default without extending build area).
- **Wall planning, sandbags and rising walls on slopes.** Sandbags (`GASAND`) are buildable by both sides at tech 1.
  Walls and pavement are priced per cell; dragging plans straight runs, `Ctrl+drag` plans rectangular enclosures, and
  `Ctrl+click` rings a base leaving a 3-cell gate gap. Placed walls rise smoothly out of the ground without extending
  build area, and concrete walls, sandbags and fences can be built along straight slopes.
- **Ground-levelling Pavement (`GAPAVE`).** Replaces the retired Excavators: clicking paves a single cell, dragging up
  to 16×16 cells levels rough terrain into buildable flat ground and paves it (paving cleanly under own structures and
  walls), and holding **Alt** switches the brush to **Remove Pavement**.
- **Power toggles, single-upgrade selling and base conveniences.** Power Plants, Advanced Power Plants and captured
  dams can be toggled offline; Sell mode can sell a single Upgrade Center plug or Component Tower weapon for a 25%
  refund without losing the host structure; finished turbines and plugs auto-assign to the least-upgraded host by
  default; human repairs pause with a blinking wrench at 0 credits and resume automatically; Tiberium Silos hold 120
  bails (stock 60); and placing a building over friendly mobile units orders them clear and auto-places once open.

### Support powers, rank bonuses and weather combat

- **Seven 3-level support powers.** GDI fields **Dropship Reinforcement**, **Air Raid** and **Radar Scan**; Nod fields
  **Rapid Deployment** (Subterranean APC), **Air Raid**, **Radar Scan** and **Seed Tiberium**. Every power upgrades
  automatically at `10,000` and `30,000` match score, pre-checks targets with full refunds on failure, arrives from the
  owner's start edge, holds aircraft powers during ion storms, and stays out of rival superweapon alert lists.
- **Universal rank bonuses.** Units promote at 3× cost (stock 10×) and earn true class abilities at Veteran (firepower,
  armor, speed) and Elite (rate of fire, self-heal) across trainable infantry, vehicles, aircraft and armed defences.
- **Weather and terrain combat mechanics.** With Active weather enabled, synchronized **wind** drifts toxic/veinhole gas
  clouds across cells, biases fire spread and deflects unguided shells; **rain** weakens and douses fires up to 7×
  faster, washes out gas and trims sight; **mud** and **blizzards** slow off-road vehicles while blizzards and dust
  storms cut sight; **moon phases** govern night-time sight and non-homing aim penalties (countered by lamps,
  headlights and tactical flares); **ion storms** boost Tiberium growth to 140% and ground aircraft; and **falling
  elevated bridge spans** crush infantry and deal 75% max-health damage to vehicles underneath.
- **Upstream ballistic and combat fixes.** Railgun beams and homing missiles no longer detonate prematurely on cliffs
  or slopes between shooter and target; air explosions >1 level up no longer scar ground, ore or bridges below while
  still hitting airborne hover/jumpjet targets; low loaded Carryalls count as ground targets; overlapping EMP hits keep
  the longest stun; and double-precision `Verses=` math eliminates armor-rounding loss.

---

## Orders, movement and production

### Stances, tactical orders and formations

- **Four persistent unit stances.** Armed ground units maintain **Guard** (default; engages enemies in range and keeps
  leash), **Aggressive** (`Alt+G`; hunts enemies in sight, prioritizing vehicles/aircraft/defences before infantry and
  structures while ignoring campaign objectives), **Hold Ground** (`Alt+H`; never moves or scatters, yellow `H` badge),
  or **Hold Fire** (`Alt+F`; holds automatic fire and retaliation). Stances persist across move and attack orders;
  **Stop** resets to Guard and holds position.
- **Attack-move, Reverse move, Scout and Prone hold.** **Attack-move** (`Alt+A`) patrols to a destination engaging
  threats en route (including zero-listed-damage flame, web and railgun units) and settles into Guard; **Reverse move**
  (`Alt+D`) backs armed vehicles rear-first at 75% speed; **Scout** (`Alt+S`) dispatches combat units to uncover
  shroud and stale fog; and **Prone hold** (`Alt+P`) pins or releases prone infantry.
- **4-tier group move preview and Tiberium avoidance.** Holding the move button for 0.3 s previews formation footprints
  on the ground (`MovePreview`), arranging mixed groups into four deterministic tiers (heavy assault front,
  skirmishers, infantry, artillery/support rear). Tiberium-vulnerable infantry route around small patches and step off
  Tiberium when idle.

### Locomotion, fire on the move and unit coordination

- **Fire on the move, wheeled cornering and A* cliff leaping.** Turreted player vehicles fire at full speed while
  moving (fixed-gun vehicles within 22.5° ahead, Tick Tanks within 45°), and infantry briefly pause to snap shots along
  move orders. Recon cars and civilian vehicles use a **Wheeled** racing-line locomotor (cutting wide 90° arcs without
  braking and pivoting on front wheels), while Attack Cycles use a leaning **Motorcycle** locomotor that never
  reverses. Attack Cycles and Hover MLRS leap down cliffs up to 4 levels (splashing onto water), and Cyborg Reapers
  spring both up and down cliffs — planned directly inside A* whenever a leap saves ≥10 cells of driving.
- **Smart multi-engineer dispatch and healer triage.** Ordering multiple Engineers onto a target sends only the exact
  quota needed to damage/capture or repair it, fanning surplus Engineers onto nearby same-category targets within 8
  cells and turning extras away once complete. **Medics** and **Mobile Repair Vehicles** triage multi-occupant cells
  with `ConditionRed` preemption, trail 3 cells behind advancing attack/patrol groups, and support `Ctrl+Alt`
  persistent leader escort.
- **Selective Passenger Roster, aircraft orders and Service Depot lines.** Selecting an owned transport, commandeered
  car or occupied garrison opens a 12-slot **Passenger Roster** above the command bar to disembark individual soldiers
  or `Shift+click` a whole unit type. Aircraft support queued movement waypoints, wait or reroute when ordered to a
  busy pad, hover over water instead of landing, and let Carryalls drop toted vehicles in place when clicked. Busy
  **Service Depots** accept queued vehicles into an orderly waiting line clear of the bay.
- **Harvester routing, silo waiting and selection rules.** Harvesters evaluate nearby ore by real driving distance and
  choose new fields by round-trip drive divided by bail credit value, balance across multiple refineries, hold loads 3+
  cells clear of bays when silos are full, and scatter carried green/blue ore proportionally if destroyed. Drag-box
  selection skips harvesters by default (overridden with `Alt`), preserves selection on empty drags, and respects
  sight-blocking walls (`WallsBlockSight`).
- **Upstream pathing and tunnel recovery fixes.** Driven units maintain chase momentum, retry blocked same-zone paths
  up to 10 times, anticipate friendly gates 12 steps ahead, yield and reroute cleanly at tunnel mouths (including >128
  map tunnels and coupled train cars), and resume active move/patrol/burrow orders after EMP stun expires.

### Per-factory build queues

- **Independent factory queues and mirrored production.** With **Multiple build queues** enabled (default on in
  Definitive, optional in campaigns), up to **24 Barracks** and **24 War Factories** each maintain their own numbered
  30-slot queue tab; selecting 2–8 factories of the same kind mirrors build, hold and cancel commands across all of
  them. Construction Yards share one parallel Structure queue and one Defence queue (accelerated by additional yards),
  and Helipads share one Aircraft queue capped to one pad-docking aircraft per owned helipad.
- **Batch controls, prerequisite revocation and held-unit timeout.** `Shift+left-click` queues 5 copies,
  `Ctrl+right-click` cancels up to 5 queued/held copies, and `Shift+right-click` clears the queue. Losing the last
  required prerequisite structure revokes dependent build cards and refunds queued orders, while exit-blocked finished
  units wait inside the factory for 60 game seconds before auto-refunding.

---

## Skirmish AI and named commanders

Skirmish and multiplayer computer players run a **9-stage AI overhaul** under Definitive, leaving campaign mission
scripts untouched.

- **Seen-only intelligence and persistent AI memory.** Skirmish computers no longer read unseen player bases or units.
  Every attack target, superweapon aim point, EMP/Hunter-Seeker shot, power estimate and threat map uses strictly what
  the AI and its allies have observed. Dedicated early ground scouts search starts by ground distance, escalate to
  hover or air recon after losses, bring mobile sensors against stealth, and persist all 9 AI memory blocks (`AIMEMORY`)
  across saved games.
- **Six playstyles and 12 named commanders with habit memory.** Each computer seat runs one of six styles (`Balanced`,
  `Rusher`, `Turtle`, `Guerrilla`, `Steamroller`, `Urbanist`) and seats one of **12 named commanders** (6 GDI, 6 Nod —
  announced by EVA/CABAL on defeat, with optional faction/style text chatter). In solo skirmishes (≥10 minutes) and WDT
  battles, commanders record only the tactics they actually witnessed you use (`COMMANDERS.INI`) and apply a gentle
  early-match preparation nudge in rematches, viewable and resettable in the **Commander Dossier**.
- **Staged multi-route armies, armor-aware defence and counter learning.** Computer armies rally at home, stage ~25
  cells outside the target (splitting large forces across routes), wait for ~70% arrival, escort waves with mobile
  sensors against cloak, and prioritize defences -> factories -> economy -> Construction Yard. Base defence responds
  proportionally with units capable of hurting the attacker's armor while raided harvesters flee home with guards.
  Across a match, `AILearn` shifts production weights toward counters for whatever is destroying the AI's forces and
  fortifies repeatedly hit approaches.
- **Tactical powers, retreat, base resilience and silo storage.** Computers fire EMP at high-value enemy clusters,
  toggle Firestorm Defense only while threats approach, Radar Scan walled or stale bases, synchronize Hard attack waves
  with superweapons, retreat wounded aircraft and outnumbered armor, recall aircraft on ion storm warnings, interrupt
  builds to restore lost power, pave against subterranean raids, clear dangerous veinholes, and build up to **10
  Tiberium Silos** now that skirmish AI is bound by silo storage capacity.

---

## Campaigns, World Domination Tour and maps

### Pacific Northwest theatre, random maps and live railways

- **Pacific Northwest third theatre (`Theater=PACIFICNW`).** Joins Temperate and Snow as a complete third theatre where
  coastal rainforest, fjord creeks and mountain glaciers meet creeping Tiberium contamination. Ships dedicated terrain
  sets, high Cascades/Olympics/Garibaldi mountain massifs and lone giant edge peaks, **curved ramps** (Sweep, Wide
  Sweep, S-Bend, Hillside Climb), **collapsible rock/gravel/forest slopes**, **stepped escarpments**, domain-warped
  organic cliffs, creeks, winding walk paths, coast ways, logged forests, small towns with `2×4` motels, BC traffic
  signals and crosswalks, and **small civilian airports** (municipal, bush strip and evacuated strip). Lobbies hide
  PNW maps automatically when the theatre archives are not installed.
- **Overhauled symmetric Random Map Generator (`Rev 33`).** Adds **Huge (230 cells)** and **Gigantic (350 cells)** map
  sizes, configurable layout symmetry (`Off`, `180°`, `4-Way`, defaulting to `180°` for 2/4 players), guaranteed fair
  starting Tiberium, automatic ramps/bridges linking isolated land, hole-free cliff mending, up to 16 half-height or
  multi-lobe plateaus, neutral Abandoned War Factory and coastal Offshore Processing Platform sites, 16-player Sole
  Survivor layouts, and a **cohesive MST + chordal road planner** connecting towns, bridges, coast ways and symmetric
  border highways across road-enabled theatres. Peers verify identical generated RMG ground before frame 0.
- **Live RMG railways and Ambient monorail trains.** Medium and larger random maps in Pacific Northwest and Winter
  (~70%) lay continuous border-to-border mainlines or symmetric closed railway loops across slopes, steel truss bridges
  and stone/concrete rail tunnels. With **Ambient trains** enabled, Neutral freight, passenger and mixed-supply
  monorails run the line: grade crossings sound bells and drop gates ahead of approaching trains, trains crush blockers
  (or brake for heavy armor when opted in), blown rail bridges suspend traffic until repaired, destroyed locomotives
  leave cars raidable for 60 s, and destroyed `CARGOCAR` wagons drop bonus crates (4–6 per match cap).
- **Six added bridge families, road/rail tunnels and 999-cell map limits.** Expands bridges with 2-lane narrow wood low
  bridges (`NLOBRDG`), 1-lane timber low bridges (`OLOBRDG`), 2-lane elevated concrete bridges (`NHBRDG`), 1-lane steel
  truss elevated bridges (`THBRDG`), **Lions Gate 2-lane suspension bridges** (12–30 cell hung spans with solid towers,
  depth-layered cables and warm sodium night lighting), and weathered **open concrete arch bridges**, all with physical
  falling-span rubble, water splashes and ice breaking — plus four 1- and 2-lane road/rail tunnel sets with alternating
  single-lane traffic. Map loading scales up to **`width + height <= 999` cells** and **`32,767` waypoints** with
  strict bounds validation on malformed map packs and `.PKT` listings.
- **Playable-area map previews and Land beyond the playable edge.** Map thumbnails render true in-game terrain, water,
  Tiberium and structures cropped cleanly to the playable bounds. On maps flagged `EdgeScenery=yes` (toggled by **Land
  beyond the edge** in Video options), the black void outside the playable border is replaced by continuous non-playable
  mountain ranges, forests and open sea fading into mist.

### Global World Domination Tour and 3D Globe Campaigns

- **360-territory Global World Domination Tour.** Expands WDT to **12 theatres × 30 territories = 360 territories** on
  the 3D holographic Earth globe (`F1`–`F12` theatre framing, green/violet contested-front hatching, restored `WDTVOX`
  voiceovers) across 6 battle profiles (*Border Skirmish*, *Low-Tech Recon*, *Ion Blackout*, *Strike Force*, *Mutated
  Hazard*, *Capital Siege*), seating fixed named commanders per territory and offering **10 optional territory
  challenges** (*Blitz*, *FewLosses*, *Elite*, *IronWall*, *Tycoon*, *NoDefences*, *KillCount*, *Exchange*, *Frugal*,
  *GroundWar*).
- **3D Globe Operations Map for Tiberian Sun and Firestorm.** Both Tiberian Sun and Firestorm campaigns run mission
  selection on the 3D holographic Earth globe with high-resolution Earth imagery, smooth single-move camera turns, and
  looping video feeds — restoring Westwood's unused Firestorm text briefings (`[GDIBRIEF02..09]`, `[NODBRIEF02..09]`)
  between Firestorm missions.
- **Mission record continuations, Cutscene Archive and HD MP4 playback.** Replaying any mission from the chronological
  mission record continues the campaign forward on victory; failed missions offer direct **LOAD GAME** and **RETRY
  MISSION** buttons; Save/Load screens separate `CAMPAIGN` and `SKIRMISH` tabs; and the **Campaign Cutscene Archive**
  unlocks briefings, transmissions and endings per completed mission. Media Foundation plays rerendered HD MP4
  cutscenes and transmissions (`cutscenes\Rerender\`, falling back cleanly to hardened VQA playback) and restores
  missing `NOD1A`/`NOD5A` transmission triggers.
- **Campaign-safe Definitive rules and Firestorm script fixes.** Campaigns preserve mission triggers by isolating
  edition AI teams in `[TeamTypesAfterMap]` (fixing Firestorm index-based team scripts), keeping CABAL hostile in
  *Core of the Problem*, preserving running timers on `Enable Trigger`, counting only placed structures in
  `TEVENT_BUILDING_EXISTS`, blocking hotkeys during scripted input locks, restoring mid-mission save loading, and
  allowing Engineers to capture allied passive mission objectives (such as GDI 3B's Train Station).

---

## Menus, Field HUD and Observer mode

### 3D Holotable shell

- **Native 32-bit HoloShell across every screen.** All menus, Campaign/WDT globes, Skirmish setup, CnCNet/LAN lobbies,
  Options, Statistics, Commander Dossier, Achievements, Briefing, Debrief, Score, Out-of-Sync, Reconnect and Credits
  screens run on a borderless 32-bit 3D holographic projection without 16-bit dithering or video-seek stalls.
- **Earth main menu and separated Skirmish tabs.** The main menu frames a tilted `57.9°` 3D Earth behind a 30°
  graticule with three occluded orbital tracks (`GDSS PHILADELPHIA`, `ION CANNON`, `COMSAT`, plus live CnCNet relay
  arcs on Multiplayer hover), four contextual quick-action cards, a single-line **W3N** news ticker, profile selector,
  `GDI`/`NOD` theme switches, and an animated studio EVA/CABAL emblem (housing a 10-click hidden paddle minigame).
  Skirmish setup separates **MAPS** and **RANDOM MAP** tabs with one-click `NEW MAP` rerolls, 17 rule checkboxes, solo
  0-AI practice launches, and a 2-column 16-seat table for Sole Survivor.

### GDI & Nod Field HUD and 16-House Observer HUD

- **Hardware-styled GDI and Nod Field HUDs.** Displays ≥700 lines tall render a Cycles-baked metallic sidebar
  (`HudColours=Side` by default) featuring a top `#funds` monitor (credits, net cashflow, clickable Local/Elapsed
  clock, **20-segment Green/Blue Silo Storage LED bar**, and **20-segment Power LED gauge**), a **Weather + 8-phase
  Moon Clock + downwind Wind compass** strip, a captionless standby radar with spinning 3D faction emblems (adding
  static only under Low Power or Ion Storm jamming), permanent numbered factory queue tabs, 3-column build cards with
  15-segment LED progress bars, and a collapsible left-edge superweapon/support-power block.
- **Notched command bar, Passenger Roster and four radial wheels.** Hardware keycaps group into notched bottom-bar
  wells covering Options, Comms/Donations/Beacons (+ network ping bars), live Selection readout, Stop/Scatter/Deploy,
  Attack-move/Reverse, the 4-cell Stance bar, Scout/Prone, and full-bleed Control Groups `1..9`. **Taunts** (`Ctrl+T`),
  **Quick Replies** (11 customizable lines), **Give Credits** (`Ctrl+G`) and **Beacons** (`B`) use hold-drag-release
  radial wheels.
- **16-house Observer HUD.** Neutral grey observer sidebar (`OBS`) compares up to **16 houses** simultaneously across
  four metrics (`ARMY`, `CR`, `+/MIN`, `HARV`), lets observers watch any house's live economy, build tabs and queues
  read-only without giving up omniscient map vision, inspects clicked units' health `%` and rank, and logs up to **100
  timestamped match events** with `ALL`/`WATCHED` filtering and click-to-jump camera navigation (`BACK` returns).

### Overlays, integer zoom, progression and controls

- **Battlefield overlays, reworked beacons and breakable-ice cues.** Native-resolution **HD unit indicators** align
  sharp health bars, slanted isometric building bars, Veteran chevrons and gold Elite stars to selection brackets,
  splitting harvester/refinery/silo pips between Green and Blue Tiberium. Map overlays add terrain-hugging placement
  grids, artillery/sensor/EMP range rings, MCV build-zone previews, travelling house-coloured Radar Scan waves,
  **tripod field-transponder team beacons** (with urgent crimson double-strobes for *Need help* / *Danger* and 4× HD
  drop-zone bollards), and **breakable-ice hover tooltips and risky-ice `MovePreview` outlines**.
- **Crisp integer camera zoom (`1×`–`4×`).** Mouse wheel and keypad zoom glide smoothly between exact integer stops
  (`1×`, `2×`, `3×`, `4×`) while keeping the HUD, dialogs, cursors and transmission windows at native display
  resolution, opening delivered match starts at 2× before gliding back to gameplay zoom.
- **Statistics, Commander Dossier and 110 achievements.** Tracks lifetime records, per-match APM graphs, per-commander
  observed player habits (`Statistics -> COMMANDERS`), and **110 achievements** across 10 categories (awarded on the
  post-match score screen rather than interrupting the next match).
- **7-page Options, full hotkey rebinding and vector cursors.** Options provides hover help on every row across
  **Video** (accessible live in-game), **Audio**, **Game**, **Interface**, **Controls**, **Accessibility** and
  **Online** (plus a hidden 2-page **Developer** screen with 23 shader sliders, 12 experimental world scalers and an
  in-process `DevBench`/`NetBench` runner when `[Debug] Developer=yes`). Nearly every HUD, stance, order, zoom, tab and
  modifier key (`ForceMove`, `ForceAttack`, `Select`, `QueueMove`) is rebindable in `KEYBOARD.INI`, paired with shaded
  native-resolution **HD vector cursors**.

---

## GPU renderer, water, weather and HD artwork

All rendering upgrades in Track 2 are purely presentational and never alter simulation determinism, saves or lockstep
networking. Pressing **`F11`** switches live between **Modern HD** (default) and **Classic 1999** visuals on the GPU.

### 32-bit GPU battlefield, HDR10 and lighting

- **Mandatory 32-bit GPU renderer.** The bgfx Direct3D 11, Direct3D 12 and Vulkan pipeline (95 shaders) is the sole
  world renderer, eliminating 16-bit colour banding and 32-step voxel hue shifts while expanding dynamic palette LUTs
  from 252 to 4,032 tables. World shader effects follow the simulation game-speed clock and freeze cleanly on pause;
  vehicles, aircraft and projectiles interpolate smoothly between ticks; and Low Power adds optional CRT interference
  while freezing powered ambient building animations.
- **HDR10 output and fractional desktop scaling.** Supports full 10-bit ST 2084 / BT.2020 **HDR10** output on HDR
  displays (`Auto` / `On` / `Off`, paper-white and peak-nit controls, live Windows HDR hot-switch watchdog) expanding
  weapon, flame and lightning highlights past paper-white UI, alongside exact `1/2` (`2×`), `1/3` (`3×`) and `1/4`
  (`4×`) desktop resolution fractions with sharp `PixelArt` texel scaling.
- **Sun and cliff height shadows, 9 `.MATP` material packs and per-pixel lighting.** Sun and moon shading is always on,
  casting true height-geometry soft shadows from cliffs, ridges, elevated bridges (including shaded ground beneath
  elevated decks) and buildings, plus live silhouette-projected infantry shadows and soft contact shadows. Nine baked
  `.MATP` material packs (**1,100 sprites**) supply normal, relief, roughness and emissive data for per-pixel lights,
  an **8-phase lunar cycle**, lit building windows, own-body structure illumination, flickering street lamps with
  drifting night **lamp dust**, and tapered **vehicle/infantry headlights** across 8 beam archetypes (with dusk
  stagger, filament warm-up, slope pitch, damage flicker and EMP sputter).

### Dynamic water, six weather environments and living terrain

- **GPU water displacement, coastal surf, reflections and breaking dams.** **Moving water** (`WaterDisplacement=yes`)
  runs a live GPU wave-field and foam simulation: amphibious hulls and hovercraft push bow wakes, blasts, shell
  splashes, falling bridge spans and low aircraft propagate bank-reflecting wave rings, and **coastal sea surf and
  swash** roll up beaches and wet sand and cobbles. Water, wet pavement, puddles and ice mirror cliffs, structures,
  bridges and units; high mountain falls churn mist and liquid-Tiberium steam; destroyed **concrete dams (`CTDAM`)**
  fracture outward into tumbling blocks as white water pours into the waterfall behind; and **breakable ice** renders
  procedural `IceFX` fracture webs, flying shards, drifting floes and displacement ripples.
- **Six weather environments (adding Pacific Northwest) and synchronized wind.** Runs continuous atmospheric events,
  parallax sky clouds, rain pooling, `.MATP` rain sheen / snow dusting, and soft green-amber aurora ion storms across
  `Tundra`, `Taiga`, `Temperate`, `Desert`, `Mutated` (rust-amber Red Zone grade) and the **Pacific Northwest coastal
  suite** — layering river/fjord fog, Pacific rain, surf-raising coastal squalls, canopy spores, hollow mire gas haze,
  ochre/slate rogue ion storms, mountain-ridge sunbreak rays, copper-coral dusk, and sky-mirroring bogs and puddles.
  Simulation-synced wind steers rain, snow, smoke, exhaust, clouds and drifting veinhole gas alike.
- **Organic terrain, 3D swaying grass and braided vein tendrils.** Feathered ground blending and macro variation erase
  diamond tile seams across flats, slopes and shores; **3D grass blades** sway in the wind and flatten for 30 s along
  unit and burrow tracks; veins pulse outward along branch trees and lash targets with **3–6 braided lunging tendrils**
  instead of a flat ring; and trees ignite progressively pixel-by-pixel with downwind embers.
- **Surface-based collapses, vehicle deaths, combat FX and emergency strobes.** Destroyed structures split into roof,
  wall and spire planes under `Crush` (floor-by-floor pancake) or `Fall` (outward topple) physics; vehicles die by
  archetype (turret pop-offs, walker waist-shears, spiralling aircraft, sinking smouldering wrecks); bridges and cliffs
  accumulate stage damage and collapse physically. Procedural shaders draw shells, twin-nozzle blackbody flames,
  slope-conforming shockwaves, hit sparks, aircraft contrails, wind-sheared volumetric emerald **`SMOKLAND`** landing
  smoke with thruster downwash and landing flares, crash-site road flares and critical-building **emergency strobes**,
  and monorail crossing beacons, curve arc sparks and night cabin light spill.

### Optional HD true-colour artwork and real-time 3D walkers

Enabling **HD artwork** (`[Video] HdArtwork=yes`, live-toggleable in-game; asset packs distributed separately) unlocks
the true-colour pipeline across terrain, structures, infantry and walkers:

- **Continuous 4× HD ground sheets, motion maps and night glow.** Streams seamless 4× `ground.hdg` terrain sheets
  across tile borders and grass-free beaches, paired with `motion.hdp` animated waterfalls, creeks, surf, hanging moss
  and vents, `glow.hdp` bioluminescent surf, procedural low ground plants, and breathing **glowing ground under
  Tiberium** (emerald under Riparius, bright blue under Vinifera) with lit HD crystal facets.
- **Fortified garrisons, zoomed full-detail structures and animated laser turret lift.** Draws occupied civilian
  buildings from bespoke **Fortified buildings** artwork (house-coloured shutters, trim and faction banners), renders
  2×/4× structures, build-ups, overlays, 36-frame visored Obelisks and Nod SAMs at **Full detail when zoomed** with
  lit `.TC32` night window panes and hour-accurate shadow lengths, and replaces the Nod Laser Turret's idle sink with a
  mechanical rising turret and closing pit door.
- **Real-time 3D GPU walkers and gliding/named-character infantry.** Renders the **Wolverine** and **Juggernaut** as
  real-time animated **3D GPU meshes** (`.TSM`) with 3D muzzle flames while walking and fighting (`Vehicle3D=yes`;
  deployed Juggernaut keeps its sprite). **Living Xeno-Flora** and HD plants gain up to 8 variants (`~B`..`~H`),
  undergrowth ground glow, and per-plant `sway` / `breathe` / `writhe` motion. Infantry support faction-specific GDI/
  Nod sheets (Light Infantry, Engineers, Technicians, casualties), dedicated named-character HD sheets (Slavik,
  Hassan, Commanders, Rioters, Priests, Toxin, Elite Cadre, Jake, Mortimer), and `INFFRAMES.INI` in-between frames so
  soldiers glide smoothly between simulation ticks.

---

## Audio engine and Accessibility

### Unified 48 kHz miniaudio DSP engine

- **Complete DirectSound replacement.** Every sound in the game — world SFX, spatial loops, music, EVA/CABAL, unit
  chatter, UI cues, VQA and MP4 video audio — runs through a single **48 kHz stereo miniaudio** engine (10 ms WASAPI
  callback with automatic device hot-swap recovery) across **10 mixing buses** and **13 live DSP nodes** with master
  soft-knee compression and `-0.5 dBFS` true-peak limiting.
- **Acoustic reverb, concussion and 384-emitter spatial audio.** Audio Page 2 provides four mix presets (`Standard`,
  `Cinematic`, `Competitive`, `Headphones`) plus **biome-adaptive outdoor FDN reverb** crossfading across 5 spaces
  (`Temperate`, `Snow`, `Desert`, `Urban`, `Cave`), **superweapon sub-bass concussion**, **binaural headphone
  crossfeed**, low-power brownout hum, and EVA/CABAL presence mid-scoop. Spatial audio supports **384 emitters**, **64
  simultaneous mixed voices**, listener-relative Doppler (`±8%`) and off-screen speed-of-sound propagation delay (`0`–
  `380 ms`).
- **Destruction, monorail and ice foley plus default-on ambience.** Timed multi-cue foley covers building collapses,
  vehicle cook-offs, spiralling aircraft, 11 hit-material surfaces (with zoomed brass shell casings), transport doors,
  **spatial monorail horns, crossing bells, braking, steel-bridge resonance and tunnel muffling**, and deduplicated
  **breakable-ice cracking/splashes** paired with the restored Westwood ice warning line. The default-on **ambient
  soundscape** layers dawn/day/night ecological beds, 8-sector distant battle rumbles, zoomed Tiberium scintillation,
  and weather audio.
- **155-track jukebox, Dynamic Music, extended announcer and 5,885 unit voice lines.** Pairs the stock soundtrack with
  134 added WAV tracks (shuffle-by-default, crossfades, playlist editor) and opt-in combat-reactive **Dynamic Music**
  (`CALM` / `TENSE` / `COMBAT` mood director). Expands speech with **129 new EVA/CABAL lines** (named defeated AI
  commanders, neutral CABAL defeat overrides, 4 restored Westwood lines, spy thefts, ion storms, rally and mode cues)
  on a multi-slot FIFO queue with envelope ducking, **5,885 unit voice recordings** across 130 sets (with comms radio
  bandpass filtering, subtle screen-space panning and 291 idle conversations), **41 building select sounds**, and
  diegetic holotable UI cues.

### Single-page Accessibility

- **Captions and 64-bit Piper neural chat read-aloud.** Ships **57 WebVTT cutscene caption files** (1,132 speaker-tagged
  cues) and **912 announcer/mission speech caption rows** (`speech.csv`) with configurable text size and backing
  opacity. Incoming multiplayer/AI chat can be spoken aloud by an out-of-process 64-bit **Piper** neural TTS engine (2
  bundled offline voices, automatic Windows SAPI fallback, scope filters, and safe word/digit bounds).
- **Off-by-default Screen Shake, comprehensive Reduce Flashes and visual clarity.** **Screen shake** defaults to `Off`
  and suppresses every camera jolt in the engine. **Reduce flashes** (`Reduced`) halves lightning/blast peaks, removes
  storm restrikes and cloud flashes, calms sparks, damaged headlights, laser fences and wildlife pulses, stops flashing
  `LOW POWER`/`FULL` HUD inversions and standby radar spin, and snaps the superweapon tray without sliding. Paired with
  adjustable pop-up background opacity (default `75%`), side- or house-coloured HUDs and logos, house-coloured chat
  names, a 4-choice health-bar visibility row, and live `1×`–`8×` cursor scaling.

---

## Multiplayer, netcode and saves

### Integrated CnCNet, LAN and Discord Social SDK lobbies

- **In-game CnCNet and hardened broadcast LAN.** Built-in **CnCNet IRC lobby** (`irc.gamesurge.net`, 12 chat channels,
  channel-operator host binding, Version 3/2 relay support, friends, `/invite`, 7 sibling C&C game room lists,
  auto-reconnect) and **broadcast UDP LAN lobby** (`TSDEFLAN1`, configurable ports, unique player names, non-plaintext
  password checks, plus the classic LAN dialog as fallback) launch matches via a clean `Game.exe -SPAWN` hand-off with
  clamped `SPAWN.INI` contracts. **Westwood Online and XWIS are retired.**
- **Out-of-process Discord Rich Presence and Social SDK bridge.** Local Rich Presence reports live menu, tour, lobby
  and match state; when the full package's `Discord\discord-bridge.exe` helper is present, it runs the proprietary
  Discord Partner SDK out-of-process over JSON-lines pipes (keeping `Game.exe` pure GPL) for Windows-account-bound
  Discord sign-in, friends lists, `JOIN A FRIEND` invites, synced room chat, and matchmaking buckets.

### Lockstep verification, relay recovery and saves

- **64-bit build identity, `Match_Hash` and 4-part `SyncParts` diagnosis.** `Network_Build_Id` binds the 64-bit flag,
  date-based `YY.MM.patch` release and newest save stamp (`0x00026B`). Frame 0 verifies an FNV-1a **`Match_Hash`**
  across ruleset, rules/art/AI/Firestorm INIs, `MODES.INI` and mode overlays, `TSPIKE.INI`, `LATGEN.INI`, map bytes,
  shroud art and theatre files — plus a full **RMG generated-ground digest** on random maps — aborting cleanly on any
  mismatch. Live `FRAMEINFO` packets carry a 4-part **`SyncParts`** digest (`units`, `credits`, `power`, `ore`) named
  on the out-of-sync screen, and 3+ machine games declare a desync only on **two-machine consensus**.
- **Host-arbitrated drop consensus, host packet relay and sealed LAN.** The host arbitrates drops (`DropCut`) from what
  reaches its machine — waiting on peers still actively reporting from the loading screen, logging/skipping late orders
  safely, relaying missing victim commands so all survivors cut on the exact same frame, and handing host over after
  12 s of host silence. If two non-host peers lose direct UDP contact while the host hears both, **the host relays
  their packets automatically** until direct traffic stabilizes for 30 s. LAN-room matches cryptographically seal every
  datagram to `GameID`, slow peers cannot drag match speed below a **10 FPS floor**, per-order execution validates
  ownership/bounds/alliances, defeated human players share victory when a mutual human ally wins, and **26 added
  network events (`36`–`61`)** synchronize stances, queues, wall/pave plans, radial donations, selective disembark,
  cliff jumps and tactical flares.
- **Backward-compatible save format (`0x000100`–`0x00026B`), profiles and `REC2` replays.** Loads OpenTS `0.1.0`
  (`0x000100`), OpenTS `0.2.0` (`0x000200`), and all **107 consecutive Definitive save stamps** (`0x000201`–`0x00026B`,
  109 recognized stamps total, zero-extending older 32-bit object IDs on x64) with 7 extra OLE streams (`CONTENTS`,
  `WEATHERSEED`, `BEACONS`, `AIMEMORY`, `CHEATS`, `WDT`, `FLARES`). Single-player **Quick Save (`F2`) / Quick Load
  (`F4`)** bind to the active match alongside real-time rotating autosaves. Per-player **profiles** isolate settings,
  hotkeys, saves, campaign/WDT progress, stats, achievements and commander memory; skirmish recordings append a
  versioned **`REC2`** footer verifying build identity and restoring session/commander state cleanly.

---

## Engine architecture and modding platform

### 64-bit engine, determinism and test harnesses

- **64-bit Windows (`x64`) architecture.** Built with Visual Studio 2022 (C++20, CMake 3.23+, SSE2, `libm` FMA3
  disabled for bit-identical cross-CPU float math, pointer-truncation warnings as errors). Adds a dedicated D3D11/12
  render thread, multi-threaded sprite preparation, 64 MiB auto-pruned PSO cache, 24 MiB voxel cache, AVX2/SSE2
  blitters, loose-file theatre indexing, bounds-checked vendored **LZO 2.10**, MIX archive index validation, decoupled
  single-player high-rate tick pacing with zoom enabled, and an x64 minidump crash handler writing to `Exceptions\`.
- **574 CTest checks, `simlint` and network soak suites.** Automated verification spans **574 CTest checks**, the
  4-rule **`simlint`** static determinism ratchet (`wallclock`, `clibrandom`, `pointerkey`, `threads`), 32 in-process
  `DevBench` contract checks, 6 deterministic `NetBench` lockstep profiles, and `tools/netsoak/run_soak.ps1` (2–16
  loopback instances testing normal play, leave/vote, save/load and desync recovery).

### OpenTS & Vinifera parity and modding extensions

- **262 of 281 upstream OpenTS issues implemented.** Tracked item-by-item against the 2026-12-16 upstream snapshot in
  [`docs/OPENTS-ISSUES.md`](../../docs/OPENTS-ISSUES.md) (**262 Implemented**, **4 Already Handled / N/A**, **15 Out of
  Scope / Upstream-Only** such as macOS/RmlUi tasks), alongside ported upstream bug fixes logged in
  [`upstream-port-log.md`](upstream-port-log.md).
- **INI composition and data-driven registries.** Supports nested `$Include`, `$Inherit` and `$Inherits` with cycle
  detection; replaceable **`EVA.INI`** announcer definitions, named **`[ArmorTypes]`** (with per-armor
  `PassiveAcquire`/`Retaliate`/`ForceFire` and `Organic=`), **`MOUSE.INI`** and **`ACTION.INI`** cursor registries,
  **`UI.INI`** (`[LoadingScreens]`, `[Pips]`, `[Ingame]` styles), **`OPENTS.INI`** (`[Deployment]` title, save folder
  and archive search paths), editable **`LANGRULE.INI`**, **`INFFRAMES.INI`** gliding infantry tables, PNG-for-PCX
  replacements, **`32,766` waypoints**, two-byte `OverlayPack`, and **`>4` Tiberium storage types**.
- **Scripting, combat, locomotor and world modding capabilities.** All opt-in keys preserve vanilla defaults when
  unset, adding:
  - *Scripting:* **500 persistent signed 32-bit trigger variables** with comparison events (`56`–`79`), math actions
    (`119`–`132`), house-modifier action `135`, variable-substituted text and `HOUSE_ANY_HUMAN`.
  - *Spawners, powers & locomotors:* Rechargeable **Iron Curtain**; reusable **aircraft spawners** and **rocket /
    kamikaze spawners** (`[RocketTypes]`); naval **`Ship`** locomotor, **`Wheeled`** racing-line locomotor,
    **`Motorcycle`** locomotor and `WaterTunnel=yes`; **`IsVehicleTransport`** (`Size` / `SizeLimit`), vehicle
    `Engineer=yes` and `TransformsInto`.
  - *Weapons, production & economy:* Independent and moving-contact **`Tertiary`** weapons (`TertiaryChewsWalls`),
    `IsElectricBolt`, warhead `CellSpread` / `PercentAtMax` / `GarrisonDamage` / `DamageSplit` / `TiberiumHealOnly` /
    `UseBridgeHealth`; `BuiltAt`, `ExclusiveFactory`, `UnitBuildSpeedMultiplier`, `RequiredHouses` / `ForbiddenHouses`,
    custom prerequisite groups, `GrantsVeterancy`, `InitialTiberium`, `WaterBound`, and per-refinery harvester rules.
  - *Living world & presentation:* Habitat-bound wildlife (`Habitat*`, `WildBehavior`, `WildGlow`), `[XenoFlora]`
    (`LivingRound`), plant `Motion` / `MotionAmount`, `GasVent`, `Flickers` street lamps, tactical flares
    (`FlareType` / `Flares`), ambient railway `BrakeForHeavy`, theatre/RMG control keys, and custom audio/wake/anim
    hooks.
- **Configuration layout and source-extracted manual.** Loose root INIs (`rules.ini`, `firestrm.ini`, `AI.INI`,
  `AIFS.INI`, `SPATIAL.INI`, `TEMPERAT.INI`, `SNOW.INI`) pair with project overlays in `EXPAND99.MIX` (`YRPARITY.INI`,
  `MODES.INI` and mode files, `TSPIKE.INI`, `WDTRULES.INI`, `ACHIEVEMENTS.INI`, `CHATTER.INI`, `BUILDTIP.INI`,
  `BUILDSEL.INI`, `LATGEN.INI`) and player/profile settings in `SUN.INI` (`[Options]`, `[Video]`, `[Audio]`,
  `[Accessibility]`, `[CnCNet]`, `[Discord]`, `[HostGame]`, `[Cheats]`, `[QuickReplies]`, `[Modifiers]`, `[Developer]`).
  Every INI key, type, default and reading file is documented in [`manual/`](../../manual/README.md) (**2,214**
  extracted keys in `manual/data/ini-keys.yaml`).

---

## Added content and credits

Project assets outside upstream OpenTS and the original Westwood archives ("EA" marks Electronic Arts / Westwood
derived material excluded from this repository and from public packages):

### Packed project archives

Five packed `.MIX` archives distribute the edition's rules, art and audio ([`manifest.json`](../package/manifest.json)):

- **`SUNFIRST.MIX`** (mounted ahead of `PATCH.MIX`): `art.ini`, `THEME01.INI`, `CNCNET.INI`, `WDTChoice.ini`,
  `MAPSEL01.INI`, `TACITUS.INI`, Mutant Hovel (`CA0008`), Chameleon Spy (`CHAMSPY`), Armory animation, `HMEC.HVA`
  stride fix, and patched `NOD1A.MAP` / `NOD5A.MAP`.
- **`PCACHE.MIX`**: 100 Tiberium-mutated trees, half-height cliff & ramp sets, narrow wood/concrete/steel bridge
  families (`NLOBRDG`, `OLOBRDG`, `NHBRDG`, `THBRDG`) and wrecks, Montauk (`MNTK`) and Nod Tunnel Entrance (`NATUNL`),
  turned-wheel variants, 8 First Tiberium War vehicles (`TD1TNK`–`TDFTNK`), Firehawk (`FIREHAWK`) & Airstrip
  (`GAAIRS`), Nod MCV (`NMCV`) & Mobile Sensor Array (`NLPST`), Dropship Bay (`GADROP`), Tiberium Spike (`CASPIK`),
  Tech Mech Bay (`CAMACH`), OLL War Factory (`GAOLLW`), Chem Spray Infantry (`WEEDGUY`), Mutant Grunt (`MGRUNT`),
  garrison overlays and cameos.
- **`EXPAND99.MIX`**: 20 project rules/mode/tour/audio INIs, 107 PNG LAT/slope and snow-water masks, and UI WAVs.
- **`EXPAND98.MIX`**: 307 synthetic OmniVoice `Speech` WAVs (EVA, CABAL, Duel) plus 22 `Taunts`, 728 `Ambient` WAVs
  (EA) and 41 `BuildingSounds` WAVs (EA); the public package ships Speech and Taunts only.
- **`EXPAND97.MIX`** (full/private package only, EA): 5,885 unit voice and idle-chatter WAVs across 130 voice sets.

### Loose folders, optional HD packs and third-party libraries

- **Shipped loose folders.** `Cameos\` (**229** HD PNG cameos), `Fonts\` (**8** SIL OFL TTF fonts across Michroma, IBM
  Plex Mono, Barlow, Barlow Semi Condensed and Oxanium), `MatMaps\` (**9** `.MATP` GPU material packs covering 1,100
  sprites), `Captions\en\` (**57** WebVTT files + `speech.csv`), and `Shell\` (holotable Earth textures, refitted
  `CAMPAIGNMAP.TXT`, 360-territory `WDTMAP_V2.TXT`, metallic HUD panels and 3D spinning faction emblems). Full packages
  add `Music\` (134 WAVs), `cutscenes\` (12 upscaled/rerendered MP4s), `Piper\` (x64 neural TTS + 2 MIT voices) and
  `Discord\` (`discord-bridge.exe` + Partner SDK v1.10.19337).
- **Separate optional archives.** Pacific Northwest theatre archives (`PACIFICNW`) and optional true-colour HD asset
  packs (`HD\Terrain\{TEM,SNO,PNW}\` `.hdg`/`.hdp` sheets, `HD\Vehicles\` 3D `.TSM` walkers, `HD\Sprites\` &
  `HD\Voxels\` `.TC32` sidecars and `*HD.SHP` infantry sheets) are supported directly by the engine when installed
  alongside the core package.
- **Third-party libraries and acknowledgements.** `Game.exe` links `bgfx`/`bx`/`bimg`/`tinystl` (BSD-2-Clause),
  DirectX/Vulkan headers & `astc-encoder` (MIT/Apache-2.0), **LZO 2.10** (GPL-2.0-or-later), **miniaudio v0.11.26** +
  `dr_wav` (MIT-0/Unlicense), FidelityFX CAS (MIT), xBR (MIT), xBRZ (GPL-3.0) and `hqx` (LGPL-2.1-or-later), with
  upstream engine, patch and parity work credited to OpenTS, `ts-patches`, `Vinifera` and `CnCNet`
  (`THIRD_PARTY_NOTICES.md`, `ACKNOWLEDGEMENTS.md`).

---

## Compatibility, retired features and unmerged work

- **Compatibility.**
  - *Original game data:* An installed copy of *Command & Conquer: Tiberian Sun* and *Firestorm* is required; public
    packages and this repository distribute zero original Westwood/EA archives, movies or music.
  - *Saves & replays:* Loads OpenTS `0.1.0` (`0x000100`), OpenTS `0.2.0` (`0x000200`) and all Definitive stamps
    `0x000201`–`0x00026B` (legacy Classic/CnCNet saves resume on their original rulesets; vanilla 1999 Tiberian Sun
    saves are refused; newer `0x000268`–`0x00026B` saves do not load in `<= 26.12.19`). `REC2` skirmish replays
    require a matching `Network_Build_Id`.
  - *Multiplayer:* Requires identical 64-bit `Network_Build_Id` and matching rules/mode/map/RMG-ground/theatre digests
    (including Pacific Northwest archives when playing a PNW map). **Incompatible on the wire with stock OpenTS.**
- **Retired and disabled features.**
  - Classic and CnCNet ruleset selection in lobbies (hidden for new matches; active only when loading legacy saves).
  - Retired modes (`Musical Chairs`, `Sniper Arena`, `TimedBattle` — superseded by universal Time Limit) and
    code-disabled `Tacitus Fragments` (`TACITUS.INI`); Developer-only HTOL demo (`GAAIRS` / `FIREHAWK`, requires
    `[Debug] Developer=yes` and `[Developer] HtolDemo=yes`).
  - Westwood Online (`[WOnline]`), XWIS (`[XWIS]`), IPX and modem/serial transports.
  - 16-bit software world renderer (`GpuWorld`/`GpuPost` removed), DirectSound backend, Excavators (`GEXC`/`NEXC`,
    replaced by levelling `GAPAVE`), volumetric god rays, and settled picture toggles (`SunShading`, `Weather`,
    `SkyClouds`, `ContactShadows`, `SinkingLaserTurrets`).
- **Unmerged branches and planned work (not in `modernization`).**
  - Next-generation branches still separate from `modernization`: hybrid rollback netcode (`rollback-6301`), the SDL3 /
    `OTSV` save-format recoupling branch (`recouple-6200`), the elevated monorail viaduct system
    (`elevated_rail_system.md`), and the hidden `Colossal` (480-cell) RMG size tier.
  - Unbuilt UI & accessibility items: a dedicated replay browser and playback transport UI, in-game CnCNet/LAN room
    observer seats, Accessibility Milestone 2 (colour-blind palettes, UI scale slider, per-player chat mute, non-speech
    sound captions), and cleanup of a handful of inert legacy keys still listed in `YRPARITY.INI` (including weaponless
    `[APC] OpenTopped=yes`).
