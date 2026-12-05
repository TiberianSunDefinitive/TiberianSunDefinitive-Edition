# Network soak

A soak run plays two or three copies of the game against each other on one machine over loopback
and compares what the simulation computed on each. It needs the retail game files and a display, so
continuous integration cannot run it; run it on a development machine.

## Running it

    powershell -ExecutionPolicy Bypass -File <DEV>\modernization\bench\run_isolated.ps1 -Kind soak -SoakScript tools\netsoak\run_soak.ps1 -Exe <RunOut\Game.exe> -Instances 3 -Frames 6000 -Label base

`run_soak.ps1` builds a scratch directory per copy under `%TEMP%\opents-soak\<label>`. Each holds a
copy of the build under test, its own `SUN.INI` (windowed and small, derived from the install's),
its own `SPAWN.INI`, and its own debug logs and saved games. The copies read the install's data
through `-DATADIR` and write to their own `-USERDIR`, so nothing in the install is written. The
copies are started with `-SPAWN -MULTIINSTANCE`.

Safety rules the script enforces:

- It runs only through `<DEV>\modernization\bench\run_isolated.ps1 -Kind soak` and refuses
  anywhere else (`-DryRun` excepted). That script makes a private Windows desktop and starts this script,
  the copies and the relay on it, inside a job object, so none of them can take the owner's keyboard,
  mouse or foreground, cover the owner's screen, or outlive the run. It samples the owner's foreground
  window, cursor, clip rectangle and audio endpoint every 200 ms and reports any change in
  `<label>_isolation.txt`.
- Sound: each copy's `SPAWN.INI` has `[Benchmark] Background=yes` when the exe carries that key (see
  `GPU_BENCH.md`): the copy opens no audio device and ignores real input and focus. For an older exe
  without the key `run_isolated.ps1` mutes only the audio sessions of its own processes. Nothing here ever
  sets the mute or volume of the system audio endpoint.
- It never waits on, closes or moves anything it did not start. The copies run from scratch folders, so a
  `Game.exe` the owner is playing from the install does not matter.
- Loopback only: no outside server, and CnCNet is never contacted.

Options that shape a run:

| Option | Effect |
|---|---|
| `-Instances N` | Human seats, 2 to 16; `-AIPlayers` computer seats are added, up to sixteen seats in all. |
| `-WindowWidth`, `-WindowHeight`, `-SettingsExtra` | Each copy's window size (default 960 by 540; smaller lets more copies run), and extra `SPAWN.INI` `[Settings]` lines, comma separated. |
| `-Frames N` | Each copy exits by itself after N frames. |
| `-InjectEvery N` | Each copy gives one order (move, scatter or stop of one of its own units) about every N frames, through the ordinary event queue, so real command traffic is carried. Written as `[Soak] InjectEvery=` in `SPAWN.INI`; the generator is private to the injector and never draws from the scenario generator. |
| `-UnitCount N`, `-FriendlyFire no`, `-Allies 'A-B;C-D'`, `-InjectFriendlyFire` | Friendly fire runs. `-UnitCount` gives every house starting units (default 0). `-FriendlyFire no` writes `FriendlyFire=no` into every `SPAWN.INI`. `-Allies` allies the seat pairs (seat numbers from 0: the humans, then the computers) through `[MultiN_Alliances]`. `-InjectFriendlyFire` makes about half the injected orders an attack on a unit of the player's own house or an ally, so with the option off the copies meet damage from allies. Every copy logs `FriendlyFire: hit N turned away` lines; the lines must be the same on every copy and the copies must stay in step. |
| `-HeapFill CD,00,AB` | Sets `OPENTS_HEAP_FILL` per copy. `heapfill.cpp` then fills every block the game allocates with that byte, so a field a constructor forgot to set holds different garbage on each copy. Unset, allocation is the plain runtime's. |
| `-Loss`, `-Delay`, `-Jitter`, `-Reorder`, `-Blackout start,length` | Put `tools\netsoak\relay.py` between the copies. Loss and reorder are percentages, times are milliseconds and seconds. |
| `-Cut 'I-J,START[,LENGTH]'` | Kills the route between copies I and J (both directions) from START seconds for LENGTH seconds, or for good; the other routes stay up. Separate several with `;`. |
| `-DropInstance K -DropAfterSec S` | Stops copy K, one the script started, S seconds in: the drop of a player in a game of three. |
| `-Renderer N`, `-RenderWidth`, `-RenderHeight` | Scratch `SUN.INI` only: 0 auto, 1 Direct3D 11, 2 Direct3D 12, and the render size. |
| `-DryRun` | Builds the scratch directories and prints the commands; launches nothing (it may run outside the private desktop). |

## The relay

`tools\netsoak\relay.py` gives each copy a relay port for every other copy and forwards each
datagram to the right game port from the relay port the receiver knows the sender by, so the game's
peer-address check passes. It drops, delays, jitters and reorders datagrams and writes per-pair counts
to `relay_stats.json` about once a second, because the harness ends it with a forced stop that gives it
no chance to write at the end. `py -I tools\netsoak\relay.py --selftest` checks the impairment and the
addressing over real loopback sockets.

## Reading the result

The script ends by running

    py -I tools\netsoak\compare_fcrc.py <log of copy 0> <log of copy 1> ...

on the copies' debug logs, and, when out-of-sync reports exist, `tools\syncdiff\syncdiff.py` on
them. With `[Benchmark] FrameChecksum=yes` each copy logs two kinds of line:

- `SIMCRC frame= game= sim= objs= rng=` once per simulated frame, from the lockstep queue right after the
  frame's checksum is stored. `game` is the value the engine's own sync check exchanges and compares, so
  it is taken at the same point of the frame on every copy, and it is written whether or not the copy's
  window is drawn. It holds the simulation only.
- `FCRC frame= crc= sim= objs= game= movers= layers= lc=` when the window draws a frame. This one is not
  a reliable comparison: a copy without the focus draws nothing and writes no line, and the draw happens
  at a different point of the frame depending on whether the main loop or a wait inside the queue made
  it. `crc` hashes the CPU-composited interface layer; the world is drawn by the GPU and is not in it (see GPU_BENCH.md). `movers`, `layers` and `lc` split `game` into its parts so that a
  render-time difference can be traced.

`compare_fcrc.py` compares the SIMCRC lines of every pair of copies when a log has them (the FCRC lines
of an older build otherwise), prints how many frames each pair shares and the first frame where the values
differ, or any `has gone out of sync` line, and exits 1. Exit 0 means every shared frame matched. Both
tools take `--selftest`.

The copies also log a `NETBUNDLE` line every 100 frames and at the end: datagrams sent as a bundle and
the packets they carried, reliable datagrams sent plain, bundles received and split, and malformed
bundles. The script prints each copy's last line and the relay's totals.

The engine's sync check compares one 32-bit checksum per human player each time a frame-sync event
arrives (every `FrameSendRate` frames), against the player's own value for the frame the event names: the
positions and facings of infantry, units and buildings, the contents of the map layers and the logic
layer, the next draw of the scenario generator, and the state of the game modes, and (checksum revision 2,
`code/syncparts.h`) every house's credits, stored Tiberium per type, power output and drain, and the type and
growth stage of the Tiberium in every map cell. The comparison is skipped for the first 256 frames after the
start.

The checksum is folded from four part digests: `units` (the objects and the rest of the list above),
`credits`, `power` and `ore`. The ore digest is kept in 64 slices of the map; each frame recomputes the one
slice the frame number picks (4096 cells of the 512 by 512 array, most of them absent or bare) and the
checksum folds all 64, so a change in the ore shows within 64 frames and the per-frame cost is one slice,
not the map. The overlay's variety (a choice of picture) is left out; the Tiberium type and the stage are in.
Nothing drawn, no `VisibleCredits`, and nothing read through the local player is in any part, so an
observer computes the same value as a player.

A change to what the check contains is a new `SyncParts::CHECK_REVISION`. It is folded into the scenario
value of the first frame-sync packet, like the build identity and the rules hash, so machines on different
revisions are refused at the start of a match ("scenarios do not match") instead of reporting a false
out-of-sync. A frame-sync event also carries two bits of each part digest in one added byte of the event's
data (`FrameInfo.Parts`), which makes the event one byte longer on the wire. When a checksum differs, the parts whose two bits differ
are named: the out-of-sync window and the report say "It first differed in: credits", and the log gets a
`Checksum parts that differ` line. A part that is equal is never named; a part that differs is named three
times in four, so an empty answer means "not told", not "none". The report lists each part's digest for
the last 256 frames (`SYNCPARTS` lines) and `syncdiff.py` names the first frame and parts that differ
between two reports exactly.

`SIMCRC` lines carry the four part digests (`units= credits= power= ore=`), and `compare_fcrc.py` names the
parts that differ on the first differing frame. Logs from builds before revision 2 have no parts and still
compare on `game`.

A copy stopped by `-DropInstance` stops logging early; the others are compared on the frames they share
and must show no out-of-sync line.

## Scenarios for the drop agreement

The host-arbitrated drop agreement (`code/dropcut.h`, `Drop_*` in `code/queue.cpp`; its change record is
`manual/changes/drop-agreement-by-master.md`) is proved by these runs. Each uses `-InjectEvery 90
-ReconnectTicks 900 -Frames 8000`; `-Cut` times count from the relay's first datagram, and the game's
frame 0 comes 55 to 80 seconds later, so start a cut at 100 seconds or later. In every run, `compare_fcrc.py`
must show every shared SIMCRC frame equal between the surviving copies, and no copy that stays may log
`has gone out of sync`. The agreement logs `Drop agreement:` lines: the request, the decision, the removal
frame and, for the removed copy, that it leaves the match. A removed copy stops by itself and is not compared
past the frame it stopped at.

| Scenario | Run | Expected |
|---|---|---|
| Cut pair, 3 copies | `-Instances 3 -Cut '0-1,100'` | One victim: copy 1 (copy 0 is the master and stays). Copies 0 and 2 log the same cut-off frame, count and removal frame, finish 8000 frames and agree on every frame. Copy 1 logs that it is removed and stops. |
| Cut pair between two seats other than the master | `-Instances 3 -Cut '1-2,100'` | Copy 0 hears both and picks the higher seat, copy 2. Copies 0 and 1 agree on every frame. |
| Cut pair healed before the timeout | `-Instances 3 -Cut '0-1,100,8'` | No `Drop agreement` line, no removal, all copies agree on all frames. |
| Cut pair that includes the master | `-Instances 3 -Cut '0-2,100'` | Copy 2 cannot reach the master, which copy 1 still hears: copy 2 leaves, copies 0 and 1 agree. |
| Cut pair with 20 percent loss | `-Instances 3 -Cut '0-1,100' -Loss 20 -Reorder 10` | As the first run; the reports and the decision are resent until they are heard. |
| Four copies, one cut pair | `-Instances 4 -Cut '0-1,100'` | Copy 1 is removed; copies 0, 2 and 3 agree. |
| One player gone (regression) | `-Instances 3 -DropInstance 2 -DropAfterSec 150` | Copies 0 and 1 log one decision for house 2 and one removal frame, and agree on every frame to 8000. |
| Master gone | `-Instances 3 -DropInstance 0 -DropAfterSec 150` | After about twelve seconds copy 1 logs that it takes over as master; copy 2 follows it; house 0 is removed and copies 1 and 2 agree. |
| Two copies, one stopped | `-Instances 2 -DropInstance 1 -DropAfterSec 150` | Copy 0 settles it alone: one decision at its own frame and count, and it plays on. |
| One player gone with 10 percent loss | `-Instances 3 -DropInstance 2 -DropAfterSec 150 -Loss 10` | As the plain drop. |
| Two cut pairs at once | `-Instances 4 -Cut '0-1,100;2-3,100'` | One copy of each pair leaves (copy 1, and copy 3 by the higher seat); the two that stay agree on every frame. |
| A second drop during the first | `-Instances 4 -Cut '0-1,100' -DropInstance 3 -DropAfterSec 100` (both stalls begin together, so the two agreements overlap) | Copies 1 and 3 are both removed, each at one frame that copies 0 and 2 log alike, and copies 0 and 2 agree. |

In every run that removes a player, each copy that stays logs `Drop agreement: house N is removed at frame F`
with the same F, and F is a frame that runs the DoList (a multiple of the frame send rate). A run that ends
in `packet received too late` is a failure.

Not yet run with the launcher: a menu quit of one of three copies (the injector has no order that signs a copy
off, so `-DropInstance` stops the process instead of signing off), and a cut whose far side is a single
direction of one pair (the relay's `--cut` blocks both directions). Both are covered by the unit tests of
the decision logic only. Nothing in this section has been run by the author of the change: the runs need a
free machine and a display. `tests/dropcut` (the decision, the victim rule, the election, the relay checks)
and `tests/netpacket` (the packet contract, including relay packets) run in ctest.

## Status

The relay, the injector's schedule, the packet bundling and the drop agreement have unit tests. The
launcher has been run end to end on 2026-11-27 (two copies clean, three with a drop, two and three with 20
percent loss and 10 percent reordering, 3000 frames each): every copy's SIMCRC line matched on every shared
frame in every run. The injector gives move, scatter and stop orders only, and replaying a recorded
command file is not implemented. A run on a copy that loses the keyboard focus writes gaps in its FCRC
lines; read the SIMCRC lines.

## Promoting the fingerprint fields to the compared checksum

The 32-frame fingerprint (credits, power, drain, ore total and per-heap strength sums, see
`syncprint.h`) is written to the out-of-sync report only. Its house credits, power and drain, and the
map's Tiberium, now also feed the compared checksum (revision 2, above); the kills, losses, heap checksums and
strength sums do not, because a field that differs between healthy machines would raise false
out-of-sync dialogs.

Promote a field only after soak runs show it clean: at least three runs of three copies, 20 minutes
or more each, with `-InjectEvery`, `-HeapFill` and a 20 percent loss run, in which every `FP` line
of every copy agrees. `syncdiff.py` run on the logs of a healthy run (compare the `FP`, `FPH` and
`FPO` lines of each copy) should name no difference. No such run has been made, so every added field
stays log-only.
