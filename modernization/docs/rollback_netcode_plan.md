# Hybrid rollback netcode plan (`rollback-6301`)

OpenTS uses deterministic lockstep multiplayer (`code/queue.cpp`). `rollback-6301` layers ShieldBattery-style rollback prediction on top of that lockstep core, with hybrid bounds for eight-player matches.

## Architecture

1. **No-new-commands prediction.** Unconfirmed remote peer frames default to empty command lists. Confirming an empty frame never triggers a rollback.
2. **Adaptive input buffer.** Each peer keeps an asymmetric local delay (`MinInputDelay = 2` to `MaxInputDelay = 6` frames, 67-200 ms at 30 Hz) scaled to its own latency, jitter, and recent mispredictions.
3. **Capped rollback window.** `MaxRollbackFrames` defaults to 10 frames. When `CurrentFrame - GlobalConfirmedFrame >= MaxRollbackFrames` or `DropCut` holds, the client falls back to lockstep wait until the lagging peer catches up or drops.
4. **Batched single-pass correction.** All arriving packets are drained before rewinding once to the earliest mispredicted frame.
5. **Fast in-memory snapshots.** Snapshots bypass disk I/O, OLE `IStorage`, `OleSaveToStream`, `CoCreateInstance`, and LZO compression. Static type heaps, `Rule`, `Environment`, MIX archives, theater tiles, and UI camera state stay untouched. `CellClass` uses a contiguous slab and dirty-cell delta ring; zone tables snapshot only when `ZoneMutationEpoch` changes.
6. **Redundant unreliable input transport.** `EventType::ROLLBACK_INPUT` (60) travels in `PACKET_DATA_NOACK` to bypass `PACKET_DATA_ACK` head-of-line blocking while `PACKET_BUNDLE` keeps piggybacking unacked reliable control/drop/timing packets.
7. **Side-effect isolation.**
   - Tier 1 (defer to `ConfirmedFrame`): EVA/CABAL speech, captions, system messages, taunts, ion storm music changes, achievements (`ACHIEVE.INI`), observer damage history, and match win/lose endings.
   - Tier 2 (frame-tagged SFX ledger): short world/combat SFX play speculatively; resim suppresses matched sounds, plays newly caused sounds, and stops unverified mispredicted handles at `Exit_Resim`.
   - Tier 3/4: guard `Frame < LastFrame` reset traps and prune speculative VFX ghosts; force one `GS_REDRAW_ALL` after rollback.
8. **Disk save compatibility.** `code/savestamps.h` stays at `0x000254`. All rollback state lives in memory only.
9. **Determinism rules.** Clock-drift adjustment modulates local QPC pacing (`0.96..1.06`) without modifying `Session.DesiredFrameRate`, which feeds `GameModes::Advance_Clock()`. `Compute_Game_CRC()` keeps its existing call position and RNG draw in both lockstep and rollback so `SIMCRC` remains directly comparable.

## Sub-lanes

All sub-lanes branch from `rollback-6301` under `F:/SUN-DEV/_worktrees/`:

| Branch | Scope |
| --- | --- |
| `rollback-6302-snapshot` | Fast `SaveStreamClass` buffer mode, direct locomotor save/load, `RollbackSwizzler`, contiguous `CellClass` slab + dirty-cell ring, `ZoneMutationEpoch`, full snapshot/restore, determinism fixes, `[Benchmark] RollbackBench` hook, `tests/rollback_snapshot` |
| `rollback-6303-protocol` | `ROLLBACK_INPUT` wire event & codec, `RollbackProto` scheduler (up to 16 seats / 15 remote peers), queue capacity 32 -> 128, RTT sampling from rollback acks, 8-player and 16-player Sole Survivor `NetBench` profiles, `tests/rollback_proto` |
| `rollback-6304-isolation` | Full `RollbackGuard` (Tier 1 deferral + Tier 2 audio ledger), `RollbackUI` capture/reconcile/cache sanitization, audio/VFX/`Frame < LastFrame` guards, `tests/rollback_guard` |
| `rollback-6305-harness` | `SPAWN.INI`/`SUN.INI`/`Session`/v2 Options netcode mode config, rich/per-frame soak injector, asymmetric `relay.py` + `selectors` fix for 9-16 peers, confirmed-frame `compare_fcrc.py` + `run_soak.ps1`, `docs/NETWORK_SOAK.md`, `manual/changes/hybrid-rollback-netcode.md` |

## Stage 2 benchmark gate

Run BOTH benchmarks on `sup_bh_r.map` (150x150) via `modernization/bench/run_isolated.ps1` before merging protocol/isolation/integration:

1. **8-player late-game Battle**: 7 AI + 1 seat, `Seed=12345`, `DrawEvery=32`, `RollbackBench=18000:15:8:120` to frame `20000`.
2. **16-player Sole Survivor**: `UIGameMode=SoleSurvivorDeathmatch`, 15 AI + 1 seat (~18-20 `HouseClass` entries, `ZoneMode`, `SurvivorCarriers`, `RespawnAt`), `Seed=12345`, `DrawEvery=32`, `RollbackBench=4000:15:8:120` to frame `6000`.

Pass criteria for both (verified on `c149c41d`, `EXIT 0`, `violations : 0` on both):

| Benchmark | Pass | `cap` p50 / p95 / max | `res` p50 / p95 / max | `resim/tick` p50 / p95 / max | Base / Delta p50 | Dirty p50 | `cap+res+4*resim` p95 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 8P Battle (`rb_bench_8p_battle_v4`, f18000-19680) | **15/15** | 4.01 / 5.28 / 6.96 ms | 7.35 / 9.81 / 10.35 ms | 1.10 / 1.29 / 1.49 ms | 13.1 MB / 4.8 KB | 63 | **20.23 ms** (<= 25 ms) |
| 16P Sole Survivor (`rb_bench_16p_survivor_v3`, f4000-5680) | **15/15** | 3.26 / 4.99 / 5.03 ms | 5.92 / 8.47 / 8.79 ms | 0.34 / 0.68 / 0.86 ms | 13.1 MB / 2.2 KB | 45 | **16.18 ms** (<= 25 ms) |

- Determinism: 15/15 rollbacks bit-identical (`GameCRC`, `SyncParts`, `Scen->RandomNumber`).
- Individual sub-targets: `capture_ms` p95 <= 2.0 ms (measured 4.99-5.28 ms), `restore_ms` p95 <= 4.0 ms (measured 8.47-9.81 ms), `resim_ms_per_tick` p95 <= 2.5 ms (measured 0.68-1.29 ms).
- Combined `capture_ms + restore_ms + 4 * resim_ms_per_tick` <= 25 ms p95 (**PASSED**: 20.23 ms on 8P Battle, 16.18 ms on 16P Sole Survivor; both well inside 33.3 ms at 30 Hz).

## Stage 4 soak matrix

All runs use `modernization/bench/run_isolated.ps1 -Kind soak` and verify zero `VIOLATION` lines in `<Label>_isolation.txt` (at least `640x480` so classic Win32 dialogs fit inside the surface without hitting `ODDrawEdgeGlow`):

1. 2-player 3,000-frame rollback vs. lockstep equivalence (`-Delay 100 -Jitter 30 -Loss 5 -InjectEvery 30 -InjectRich -RequireRollbacks`). **PASSED** (`exit=0`, `violations : 0`, `IN STEP`: lockstep 3000/3000 frames, rollback 2997/2997 confirmed frames with 77/70 rollbacks).
2. 3-player 6,000-frame cut and drop consensus under rollback (`-Cut '0-1,100'` and `-DropInstance 2 -DropAfterSec 110`). **PASSED** (`soak_3p_cut_v2` and `soak_3p_drop_v2`, `exit=0`, `violations : 0`, `IN STEP`, survivors agreed on 5999/5999 frames with single rollback `Drop agreement` removal).
3. 8-player (4v4) 3,000-frame asymmetric latency soak (`-PeerDelay '0:25;1:25;2:30;3:30;4:35;5:35;6:40;7:220' -Jitter 25 -Loss 5 -InjectEvery 45 -HeapFill ...`). **PASSED** with all 8 live instances (28/28 pairs `IN STEP`, 2990-2998 shared confirmed frames, 173,018 datagrams / 8,638 dropped, `exit=0`, `violations : 0`).
4. 16-player Sole Survivor 2,500-frame asymmetric latency soak (`UIGameMode=SoleSurvivorDeathmatch`, `sup_bh_r.map`, `-Instances 16 -AIPlayers 0`, `640x480` windows, `-PeerDelay '0:25;...;14:180;15:220' -Jitter 20 -Loss 5 -InjectEvery 25 -InjectEveryFrame`). **PASSED** with all 16 live instances over `relay.py`'s chunked 240-socket select loop (`IN STEP`, 2491-2498 shared confirmed frames, 644,301 datagrams / 31,819 dropped, `exit=0`, `violations : 0`).

Full per-instance metrics and adversarial review fixes are recorded in `F:/SUN-DEV/modernization/docs/_triage/progress-rollback-6301.md`.

## MassBattle unit stress rollback sweep (`a5f3f104`)

Running `RollbackBench=96:10:8:20` directly inside OpenTS's `MassBattle` combined-arms stress harness (`terrace.map`, `640x480`, 10 depth-8 samples strictly inside Phase 2 combat) confirmed **30/30 bit-identical rollbacks** up to ~2,881 live units (`exit=0`, `violations : 0` on all three):

| Stress run | Live units (firing) | Pass | `cap` p95 | `res` p95 | `resim/tick` p50 / p95 | `delta` p50 | `cap+res+4*resim_tick` p95 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `rb_stress_1000` (`MassBattle=240`) | 961-989 (593-745) | **10/10** | 7.86 ms | 17.84 ms | 10.19 / 14.49 ms | 100.2 KB | **83.67 ms** |
| `rb_stress_2000` (`MassBattle=480`) | 1,920-1,946 (978-1,282) | **10/10** | 14.58 ms | 35.94 ms | 53.40 / 66.46 ms | 182.5 KB | **316.36 ms** |
| `rb_stress_3000` (`MassBattle=720`, full `density`) | 2,869-2,881 (1,318-1,671) | **10/10** | 19.25 ms | 59.80 ms | 135.78 / 170.63 ms | 237.2 KB | **761.58 ms** |

Snapshots remain compact (`100-237 KB` deltas) and linear, while `Logic.AI()` simulation tick cost scales super-linearly and already exceeds `33.3 ms` @ 30 Hz at ~2,000 live units. For heavily modded mass-unit matches, rollback correctness holds, while frame-budget headroom is governed by simulation tick speed rather than snapshot serialization.

## Online MassBattle soak & DevSuite port (`14c279d1`)

`MassBattle` is now rollback-deterministic (`Viewdiag_Sim_Mass_Battle_Tick()` keyed strictly on `Frame`) and wired into both `tools/netsoak/run_soak.ps1` (`-MassBattle`, `-BenchExtra`) and `modernization/bench/run_stress_suite.ps1` (`rollback_density`). `[Developer] NetBenchProfile` now persists all `0..13` profiles (`6` lockstep + `7` rollback), and `-DEVBENCH` / `Options -> Developer` runs **35/35** contracts (adding `RollbackSnapshotStress`, `RollbackProtoScale`, and `RollbackGuardIsolation`) plus **13/13** `NetBench` profiles in `327 ms` (`32,694` sim-fps).

- `rb_online_suite_rollback_density` (2P+2AI, `MassBattle=240`, `live_total=991`, `firing=735`): `exit=0`, `violations : 0`, `291/291` confirmed frames `IN STEP`, `2/9` and `5/8` rollbacks, `resim_ms_p95` `149.4-151.5 ms`.
- `soak_2p_mass_2000` (2P+2AI, `MassBattle=480`, `live_total=1934`, `firing=1263`): `exit=0`, `violations : 0`, `299/299` confirmed frames `IN STEP`, `2/8` and `4/9` rollbacks, `resim_ms_p95` `523.2-552.8 ms`.
