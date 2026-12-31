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
| `-WindowWidth`, `-WindowHeight`, `-SettingsExtra` | Each copy's window size (default 960 by 540; smaller lets more copies run), and extra `SPAWN.INI` `[Settings]` lines, comma separated, each in the place of the script's own line for that key. |
| `-Frames N` | Each copy exits by itself after N frames. |
| `-Seal` | Hands each copy keys for the others in its environment, as a room of the local network lobby does, so the match's datagrams carry a seal. Works with the relay. |
| `-LanRoom` | The copies meet in the local network lobby first: copy 0 hosts a room, the others join it and say ready, and the room starts the match. Everything goes over 127.0.0.1. The room chooses the match's rules, ports and keys, so the switches for these and the relay do not apply. The standard game seats eight, and `-Map` has to be a map of its list. `-LanRoomPassword X` gives the room a password. |
| `-LanRoomMode ID` | The mode that room is set to, by its section in `MODES.INI` (default the standard game). `SoleSurvivor` and `SoleSurvivorDeathmatch` seat sixteen. |
| `-EpicRoom -EpicDir X` | The copies meet and play through the Epic relay helper, over a simulated Epic network ([below](#a-match-over-the-epic-relay)). `X` is the build folder of `tools\epicrelay`. `-EpicSignInSec N` lets each simulated sign-in expire after N seconds. |
| `-EpicLobby` | With `-EpicRoom`: the copies meet through the lobby at the simulated Epic instead of by a friend code or a group folder. |
| `-InjectEvery N` | Each copy gives one order (move, scatter or stop of one of its own units) about every N frames, through the ordinary event queue, so real command traffic is carried. Written as `[Soak] InjectEvery=` in `SPAWN.INI`; the generator is private to the injector and never draws from the scenario generator. |
| `-SoakExtra 'K:Key=Value;...'` | Extra `[Soak]` lines for copy K, so that it does what a player would press a button for. `LeaveFrame=N` leaves the match at frame N as the options menu does. `LoadFrame=N` on the host asks everybody at frame N to load the first save of the match (the match needs `-SettingsExtra AutoSaveGame=F`). `DesyncFrame=N` spoils the copy's own checksum once, at frame N; with `DesyncStays=yes` it spoils every one from there on, as a real difference would. `DesyncAnswer=continue`, `load` or `quit` is what the copy chooses on the out-of-sync screen after five seconds; the first two count on the machine that decides. `VoteAgainst=H` votes to remove house H when the reconnect screen opens. |
| `-UnitCount N`, `-FriendlyFire no`, `-Allies 'A-B;C-D'`, `-InjectFriendlyFire` | Friendly fire runs. `-UnitCount` gives every house starting units (default 0). `-FriendlyFire no` writes `FriendlyFire=no` into every `SPAWN.INI`. `-Allies` allies the seat pairs (seat numbers from 0: the humans, then the computers) through `[MultiN_Alliances]`. `-InjectFriendlyFire` makes about half the injected orders an attack on a unit of the player's own house or an ally, so with the option off the copies meet damage from allies. Every copy logs `FriendlyFire: hit N turned away` lines; the lines must be the same on every copy and the copies must stay in step. |
| `-HeapFill CD,00,AB` | Sets `OPENTS_HEAP_FILL` per copy. `heapfill.cpp` then fills every block the game allocates with that byte, so a field a constructor forgot to set holds different garbage on each copy. Unset, allocation is the plain runtime's. |
| `-Loss`, `-Delay`, `-Jitter`, `-Reorder`, `-Blackout start,length` | Put `tools\netsoak\relay.py` between the copies. Loss and reorder are percentages, times are milliseconds and seconds. |
| `-Cut 'I-J,START[,LENGTH]'` | Kills the route between copies I and J (both directions) from START seconds for LENGTH seconds, or for good; the other routes stay up. `ItoJ,START[,LENGTH]` kills only what I sends to J. Separate several with `;`. |
| `-DropInstance K -DropAfterSec S` | Stops copy K, one the script started, S seconds in: the drop of a player in a game of three. |
| `-ReconnectTicks N` | `ReconnectTimeout` of every copy, in sixtieths of a second (default 900). |
| `-HostCopy N` | The copy whose launch file says `Host=yes` (default 0). No effect with `-LanRoom`. |
| `-BenchExtra 'Key=Value,...'` | Extra `SPAWN.INI` `[Benchmark]` lines, comma separated. |
| `-Renderer N`, `-RenderWidth`, `-RenderHeight` | Scratch `SUN.INI` only: 0 auto, 1 Direct3D 11, 2 Direct3D 12, and the render size. |
| `-DryRun` | Builds the scratch directories and prints the commands; launches nothing (it may run outside the private desktop). |

## The relay

`tools\netsoak\relay.py` gives each copy a relay port for every other copy and forwards each
datagram to the right game port from the relay port the receiver knows the sender by, so the game's
peer-address check passes. It drops, delays, jitters and reorders datagrams and writes per-pair counts
to `relay_stats.json` about once a second, because the harness ends it with a forced stop that gives it
no chance to write at the end. `py -I tools\netsoak\relay.py --selftest` checks the impairment and the
addressing over real loopback sockets.

### A match over the Epic relay

With `-EpicRoom` each copy starts the real `epicrelay.exe`, which loads the library of
`tools\epicrelay\simulator` in place of Epic's. `tools\netsoak\epichub.py` stands in for Epic's network and
for the public servers that carry the invitation. Of two copies, copy 0 makes a friend code and copy 1 answers it.
Three to sixteen meet in a room for a group, and a folder of the run says who belongs to it. All go
through the room into the match, sealed as in a real one. `-Loss`, `-Delay`, `-Jitter`, `-Reorder`, `-Blackout` and
`-Cut` act on the hub. Their times count from the first connection of two copies. A pair cut from 0 on never connects,
and its datagrams go by way of copy 0, the room's host, or of another copy once that has left. No Epic account or
credentials are needed and Epic is never contacted. `py -I tools\netsoak\epichub.py --selftest` checks the hub.

With `-EpicLobby` too, from two copies on, they meet in the lobby instead: each copy's `SPAWN.INI` has `[Benchmark]
LanRoomLobby=1`, and each player has a display name (`Tester 1` and so on) and the copy before it as a friend, copy 0
the last one. The hub keeps the lobbies, whose traffic the impairment leaves alone, and closes one whose owner has been
silent for ten seconds. `relay_stats.json` counts the lobby requests of each kind under `lobby`.

`OPENTS_SIM_EPIC`, which sets up a simulated player, is
`<hub port>;<32 hex digits, its ID>[;<seconds until the sign-in expires>[;<display name>[;<friends' IDs, comma
separated>[;ask]]]]`. Its Epic account ID is its ID with the first digit replaced by `e`; `ask` leaves no remembered
sign-in, so the account portal has to be used once.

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
`manual/changes/drop-agreement-by-master.md`) is checked by these runs. Each uses `-InjectEvery 90
-ReconnectTicks 900 -Frames 8000`; `-Cut` times count from the relay's first datagram, and the game's
frame 0 comes 55 to 80 seconds later, so start a cut at 100 seconds or later. In every run, `compare_fcrc.py`
must show every shared SIMCRC frame equal between the surviving copies, and no copy that stays may log
`has gone out of sync`. The agreement logs `Drop agreement:` lines: the request, the decision, the removal
frame and, for the removed copy, that it leaves the match. A removed copy stops by itself and is not compared
past the frame it stopped at.

Only the master's own knowledge removes a player: the player left, or the master hears nothing from it either. Two
copies that cannot hear each other play on as long as the master hears both. After three seconds each asks the
master for the other's packets (`Passing the packets of house N on to house M`, `The packets of house N come
through house 0`), and once their own route has carried everything for half a minute they use it again (`House N is
back on its own line`).

| Scenario | Run | Expected |
|---|---|---|
| Cut pair, 3 copies | `-Instances 3 -Cut '0-1,100'` | One victim: copy 1 (copy 0 is the master and stays). Copies 0 and 2 log the same cut-off frame, count and removal frame, finish 8000 frames and agree on every frame. Copy 1 logs that it is removed and stops. |
| Cut pair between two seats other than the master | `-Instances 3 -Cut '1-2,100'` | Nobody is removed. Copies 1 and 2 stand still for three to five seconds once, copy 0 logs that it passes both on, and all three finish 8000 frames and agree on every frame. |
| The same pair, healed after half a minute | `-Instances 3 -Cut '1-2,100,30' -Frames 12000` | As above, and copies 1 and 2 both log that the other is back on its own line, about half a minute after the route is up again. |
| The same pair, one direction only | `-Instances 3 -Cut '1to2,100'` | Copy 2 asks first; copy 0 logs that it passes house 1 on to house 2. The acknowledgements of copy 1 are lost too: once 32 packets with orders of copy 2 wait for them, copy 1 stands still for a few seconds and asks as well, and copy 0 passes house 2 on to house 1. Nobody is removed, all three agree. |
| The same pair with many orders | `-Instances 3 -Cut '1-2,100' -InjectEvery 1` | As the first run of this pair; the pause is shorter than six seconds. |
| Cut pair healed before the timeout | `-Instances 3 -Cut '0-1,100,8'` | No `Drop agreement` line, no removal, all copies agree on all frames. |
| Cut pair that includes the master | `-Instances 3 -Cut '0-2,100'` | Copy 2 cannot reach the master, which copy 1 still hears: copy 2 leaves, copies 0 and 1 agree. |
| Cut pair with 20 percent loss | `-Instances 3 -Cut '0-1,100' -Loss 20 -Reorder 10` | As the first run; the reports and the decision are resent until they are heard. |
| Four copies, one cut pair | `-Instances 4 -Cut '0-1,100'` | Copy 1 is removed; copies 0, 2 and 3 agree. |
| Four copies, one cut pair, many orders | `-Instances 4 -Cut '0-1,100' -InjectEvery 1` | As the run before; copy 0 may first take the orders of copy 1 it lacks from the others, which adds a few seconds at most. |
| One player gone (regression) | `-Instances 3 -DropInstance 2 -DropAfterSec 150` | Copies 0 and 1 log one decision for house 2 and one removal frame, and agree on every frame to 8000. |
| Master gone | `-Instances 3 -DropInstance 0 -DropAfterSec 150` | About 27 seconds after the stop (the 15 of `-ReconnectTicks 900` and the twelve a copy waits for a decision) copy 1 logs that it takes over as master; copy 2 follows it; house 0 is removed and copies 1 and 2 agree. |
| The host is not the first seat | `-Instances 3 -HostCopy 1 -SettingsExtra HostName=Soak1` | Copies 0 and 2 log `Soak1 (house 1) hosts the match`, no copy logs that a house takes over, and all three agree on every frame. |
| The same without the name in the launch file | `-Instances 3 -HostCopy 1` | As above. |
| The same host gone | `-Instances 3 -HostCopy 1 -SettingsExtra HostName=Soak1 -DropInstance 1 -DropAfterSec 150` | As the master gone, with copy 0 taking over and house 1 removed; copies 0 and 2 agree. |
| Two copies, one stopped | `-Instances 2 -DropInstance 1 -DropAfterSec 150` | Copy 0 settles it alone: one decision at its own frame and count, and it plays on. |
| One player gone with 10 percent loss | `-Instances 3 -DropInstance 2 -DropAfterSec 150 -Loss 10` | As the plain drop. |
| One direction of a pair with the master | `-Instances 4 -Cut '0to1,100'` | Copy 1 no longer hears the master, which copies 2 and 3 still do: copy 1 leaves about thirty seconds after the cut, copies 0, 2 and 3 agree. (With three copies copy 1 plays on alone, and its frames differ from there on.) |
| Two cut pairs at once | `-Instances 4 -Cut '0-1,100;2-3,100'` | Copy 1 leaves. Copies 2 and 3 play on through copy 0; copies 0, 2 and 3 agree on every frame. |
| The master gone while it passes packets on | `-Instances 4 -Cut '2-3,100' -DropInstance 0 -DropAfterSec 200` | Copy 1 takes over, house 0 is removed at one frame, and copies 2 and 3 now come through copy 1. Copies 1, 2 and 3 agree on every frame. |
| A copy gone while the match loads | `-Instances 3 -DropInstance 2 -DropAfterSec 20 -BenchExtra 'BackgroundWaitSec=240'` | Copies 0 and 1 log that house 2 no longer answers, start without it, and remove it a few seconds after the start at one frame. They agree on every frame. |
| A second drop during the first | `-Instances 4 -Cut '0-1,100' -DropInstance 3 -DropAfterSec 100` (both stalls begin together, so the two agreements overlap) | Copies 1 and 3 are both removed, each at one frame that copies 0 and 2 log alike, and copies 0 and 2 agree. |
| A player leaves by the menu | `-Instances 3 -SoakExtra '2:LeaveFrame=2000'` | Copies 0 and 1 log one `Executing REMOVEPLAYER event` with the same frame and no `Drop agreement` line, finish 8000 frames and agree on every frame. |
| The master leaves by the menu | `-Instances 3 -SoakExtra '0:LeaveFrame=2000'` | The same for house 0; copy 1 is the master from there on, and no copy collects reports. |
| The same with 15 percent loss | `-Instances 3 -SoakExtra '0:LeaveFrame=2000' -Loss 15 -Reorder 10 -ReconnectTicks 2400` | As above. The longer wait is for the start: the first drawn frame takes long on a busy computer, and what is lost before it is not sent again meanwhile. |
| One of two leaves | `-Instances 2 -SoakExtra '1:LeaveFrame=2000'` | Copy 0 logs the removal of house 1 and plays on to 8000 frames. |
| One copy out of step, the master goes on | `-Instances 3 -SoakExtra '2:DesyncFrame=2000;2:DesyncStays=yes;0:DesyncAnswer=continue'` | The out-of-sync screen opens on every copy. After the answer of copy 0, house 2 is removed at one frame and copies 0 and 1 agree on every frame. |
| The master out of step | `-Instances 3 -SoakExtra '0:DesyncFrame=2000;0:DesyncStays=yes;0:DesyncAnswer=continue'` | House 0 is removed at one frame; copies 1 and 2 go on and agree on every frame. |
| A vote against a player nobody reaches | `-Instances 3 -Cut '0-2,100;1-2,100' -SoakExtra '0:VoteAgainst=2;1:VoteAgainst=2'` | Copy 0 logs `Kicking player Soak2 from the game due to 2 votes` before the wait is over; house 2 is removed at one frame, copies 0 and 1 agree. |
| Everybody loads the first save | `-Instances 3 -SettingsExtra AutoSaveGame=1000 -SoakExtra '0:LoadFrame=2500'` | Every copy logs `Loading ... in place of the running match`, and all three agree on every frame from the save on. |
| The same as the answer to the out-of-sync screen | `-Instances 3 -SettingsExtra AutoSaveGame=1000 -SoakExtra '1:DesyncFrame=2500;0:DesyncAnswer=load'` | As above, with nobody removed. |

In every run that removes a player, each copy that stays logs `Drop agreement: house N is removed at frame F`
with the same F, and F is a frame that runs the DoList (a multiple of the frame send rate). A log with
`came too late`, or with `is for frame` on the copy that leads, is a failure: an order reached that copy after
its frame and did not run there.

`-DropInstance` stops a process. A copy that leaves through the menu, loads a save or answers the out-of-sync
screen is run with `-SoakExtra`. The logic also has unit tests that run in ctest: `tests/dropcut` (the decision, the
election, the gathering, the detour, what other machines have told), `tests/desync` (when the out-of-sync screen
opens), `tests/netbench` (cut routes through the real packet code) and `tests/netpacket` (the packet contract,
including relay packets).

## Status

The relay, the injector's schedule, the packet bundling and the drop agreement have unit tests. The
launcher has been run end to end on 2026-11-27 (two copies clean, three with a drop, two and three with 20
percent loss and 10 percent reordering, 3000 frames each): every copy's SIMCRC line matched on every shared
frame in every run. The injector gives move, scatter and stop orders, attacks with `-InjectFriendlyFire`, and what
`-SoakExtra` names; replaying a recorded command file is not implemented. A run on a copy that loses the keyboard focus
writes gaps in its FCRC lines; read the SIMCRC lines.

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
