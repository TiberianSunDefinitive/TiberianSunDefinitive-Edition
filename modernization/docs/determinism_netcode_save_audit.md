# Determinism, networking, and save/load audit

Source: `netcode-sync-determinism` subagent report (2026-11-06), read-only audit of
`OpenTS-src/code`. Spot-checked: `ScenarioCRC = 0` with its calculation under
`#ifdef TOFIX` (`scenario.cpp:1869`), event slots ending at `LATENCYFUDGE`
(`event.h:110`), and `Is_Known_Event` packet validation (`netpacket.cpp:81`).
Other line references are from the report and should be rechecked before editing.

Every gameplay subsystem in the roadmap must follow these rules before it is
merged into `OpenTS-src`.

## 1. EventClass wire contract (`event.h`, `_event.cpp`, `netpacket.cpp`)

- `EventClass` is packed: 10-byte header (`Type`, `Frame`, `IsExecuted`, `ID`) plus a
  36-byte `Data` union (largest arm: `MegaMission_F`). Total 46 bytes. Keep it there;
  add `static_assert(sizeof(EventClass) == 46 && offsetof(EventClass, Data) == 10)`.
  Growing it changes `MAX_IPX_PACKET_SIZE`, the uncompressed protocol, and replays.
- A peer that receives any event type `>= LAST_EVENT` rejects the whole meta-packet
  (`DecodeError::INVALID_EVENT_TYPE`), including its `FRAMEINFO`, which stalls the game.
- Rules:
  - Leave event values 0 to 35 unchanged (including retired `PAGEUSER`).
  - Append new events from 36 upward; update `EventLength[]` and `EventNames[]` together.
  - Producer guard: never enqueue a YR-parity event in a Purist session.
  - Consumer guard: `EventClass::Execute` rejects YR-parity events in Purist sessions.

Proposed new events (each payload well under 36 bytes):

| Value | Event | Payload |
| --- | --- | --- |
| 36 | `QUEUE_CONTROL` | `Tab`, `Op`, `Count` (1 or 5), `Reserved`, `HeapID` (8 B) |
| 37 | `PLACE_TAB` | `Tab` (building vs defense factory), `xCell Where` (5 B) |
| 38 | `GARRISON_CMD` | `xTargetClass Building`, `int8 Slot` (-1 = evacuate all) (9 B) |
| 39 | `BEACON_CMD` | `xCell Where`, `Op`, `Number` (6 B) |
| 40 | `SPECIAL_WARP` | `SuperIndex`, `xCell Source`, `xCell Dest` (12 B) |

Feature notes:
- Tabbed queues need new events because `HouseClass` dispatches production by
  `RTTIType` only, and structures and defenses share `RTTI_BUILDINGTYPE`. Purist mode
  keeps emitting the legacy `PRODUCE`/`SUSPEND`/`ABANDON`/`PLACE` events.
- Garrison entry uses the existing `MEGAMISSION` with `MISSION_ENTER`. Evacuation uses
  `GARRISON_CMD` or an extended `DEPLOY`.
- IFV boarding and unloading use existing `MEGAMISSION` and `DEPLOY`. Weapon and turret
  changes must come from simulation state (cargo attach/detach), never from UI events.
- Beacons must not use the `ANIMATION` event: it creates a synchronized `AnimClass`
  and advances `Scen->UniqueID`. Keep beacons in a separate table drawn locally.
- Chronosphere: keep the first click (source) in local UI state and send one atomic
  `SPECIAL_WARP` event on the second click.

## 2. Save/load (`saveload.cpp`, `savestream.h`, `swizzle.cpp`)

- Saves are stamped with a packed version. Guard every new serialized field with
  `if (stream.Version() >= <new version>)` and give it a Purist default so older
  saves still load.
- Insert new registry saves in `Put_All` after `RadarEventClass::Save` and before
  `Session.Options.Save`; mirror the position in `Get_All`.
- The swizzler stores the address of each pointer variable and patches it in
  `Swizzler.Resolve()`. An unmatched ID exits the process. Therefore:
  - Legacy classes must not hold raw pointers to new component records; use integer
    handles or rebuild lookups in `Post_Load_Game()`.
  - Between `Get_All` and `Swizzler.Resolve()`, never resize, sort, or rehash a
    container that holds swizzled pointers. Rebuild indexes in `Post_Load_Game()`.
  - Each registry removes dead objects in `Detach_This_From_All`.
- Reset every registry in both `Clear_Scenario()` and `Delete_All_Objects()`.
- Fold registry state (garrison occupants, shield HP and timers, mind-control links,
  radiation sites, gunner modes; not beacons) into `Compute_Game_CRC()` and the
  heap CRC reports so desync logs isolate divergence.

## 3. CnCNet5 spawner and ruleset handshake

- `ScenarioCRC` is hard-coded to 0, yet every `FRAMESYNC` already carries it and a
  mismatch returns `RC_SCENARIO_MISMATCH`. `SpawnerConfigClass::Session_Identity_CRC()`
  is computed but only logged.
- Plan:
  - Bump `SpawnerConfigClass::SCHEMA_VERSION`; parse `RulesetMode=Purist|YRParity`
    under `[Settings]` (default Purist) and fold it into the session identity CRC.
  - In YR-parity mode, require `YRPARITY.INI` (refuse to start if missing) and apply
    it before map overrides. Purist never reads it.
  - Purist: keep `ScenarioCRC = 0` so modernized clients still connect to stock OpenTS.
  - YR-parity: set `ScenarioCRC` from the session identity plus the bytes of
    `RULES.INI`, `FIRESTRM.INI`, `YRPARITY.INI`, and the map; force nonzero. Mismatched
    rulesets are then rejected at frame 0.

## 4. Desync traps

1. Simulation randomness uses `Random_Pick`/`Percent_Chance` (`Scen->RandomNumber`).
   Visual, audio, and UI randomness uses `Sim_Random_Pick`/`Sim_Percent_Chance`.
   `Random_Double(int, int)` and `Random_Double(double, double)` use different formulas.
2. Bind each random draw to its own local before use; argument evaluation order is
   unspecified.
3. Simulation reads only integer `Position`, `Cell`, and facings. Interpolated render
   transforms, `frame_alpha`, visual mode, and camera smoothing stay render-only.
   The terrain sync queue is one-way (simulation to renderer).
4. Never construct `AnimClass` from local UI code; it changes `UniqueID`, heaps, layers,
   and possibly the RNG.
5. Never iterate pointer-keyed hash containers or sort by pointer. Order by creation,
   `Fetch_ID()`, `HeapID`, or cell; break ties with `Fetch_ID()`.
6. `DynamicVectorClass::Delete_Index` shifts elements; do not delete during forward
   iteration. Use `Delete_Me()` and deferred deletion.
7. Keep `/fp:precise`; use integer lepton math and lookup tables in simulation.
8. Simulation must not branch on `PlayerPtr`, selection, `CurrentObject`,
   `TacticalRect`, or `Options`, except to guard local sound, speech, or redraw.
9. Gameplay timers use `CDTimerClass<FrameTimerClass>`, never wall-clock timers.
   No side effects inside `assert`.
10. Objects set up during scenario load (pre-placed garrisons, IFV passengers,
    shields) run identically on every peer under the same `ScenarioInit` state.

## 5. Definitive only (2026-11-21, ll22-deprecate-classic; built, not run)

Section 3's plan is superseded: new matches are played on the Definitive rules only, and nothing chooses another
ruleset. `Rulesets::Offered` (`gamemode.cpp`) is true only for Definitive; every input that set the ruleset of a new
match now gives Definitive.

- `SPAWN.INI` `[Settings] Ruleset=`: read as Definitive whatever it names (`spawner.cpp` `Spawner_Bind_Options`),
  with a debug log line when it named Classic or CnCNet. Every machine reads the same file the same way, so the match
  stays in step. Refusing instead would strand the other machines, which the client has already launched; the
  official client does not write the key, and only this project's own lobby in earlier versions did.
- LAN option packet: the ruleset field is still sent and read past; a guest plays Definitive (`netshare.cpp`).
- In-engine CnCNet room: a room tagged `[Classic]` or `[CnCNet]` by an older host refuses a guest's ready, since the
  host would launch on other rules.
- Saves: a save made on Classic or CnCNet still loads and plays on its own rules. `Session.Options` comes back from
  the save and `Rulesets::Active` still honours it, so the archived rules and `CNCNET.INI` are used as before. The
  save does not record its ruleset in the header, only in the stream after every object, so the load cannot refuse it before
  the world is replaced; loading is the safe choice. The next match set up is Definitive. Save format unchanged.
- Recordings (`-XX`/`-XY`, debug builds only) never stored the ruleset and play back on Definitive, as before.
