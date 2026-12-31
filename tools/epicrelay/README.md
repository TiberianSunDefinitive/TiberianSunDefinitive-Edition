# Epic developer trials

OpenTS can use two optional Windows helpers. Each runs separately from the game,
uses Epic Online Services (EOS) and needs no OpenTS server.
The default engine build and its offline tests have no EOS SDK dependency.

| Trial | Install beside the game | Player action that starts the helper |
| --- | --- | --- |
| [Private Play](../../manual/content/systems/private-play.md) | `Epic\epicrelay.exe` | Host or request to join a private invitation under **Epic Private Game**. |
| [Online commander record](../../manual/content/systems/online-commander.md) | `Epic\epicprofile.exe` | Outside a match, select **Link Epic** on the active profile under **Player Profiles**. A linked profile also starts it for a backup, and **Restore Saves** in the saved games list does too. |

Install either helper, both or neither in an isolated game installation. Opening
the screens checks for the corresponding executable. The first sign-in may create
a persistent device identity for this Windows user. Both helpers use the same
identity for a given product. Private Play requires no Epic Games account. The profile
helper signs in with one, so that a backup can be restored on another PC. The relay helper
does so for the list of open games.

Private Play connects two players by invitation, opens a game room for them and carries
their match. The helper can also carry a room and match of up to sixteen players, and
list, open and join such games in an Epic lobby. The profile helper syncs selected progress
only after **Sync**, or in the menus when **Back up automatically** is on for a linked profile. Sending an invite never syncs progress.

### Invitations and optional social SDKs

[Private Play on Discord](../../manual/content/using/discord-invites.md) uses Discord for
delivery and Epic for the relay. Both players need the relay helper. The profile helper
and its storage permissions are optional. **Host via Discord** and **Share on Discord**
publish the waiting host's `TSJ1E-` ticket. Both Rich Presence transports mark the
party private and use an opaque `tse-` ID. Sharing ends at the first valid request,
expiry or screen exit. **Hide Join** removes the listing. Copies already sent remain valid.

**Invite a Friend** opens the [CnCNet friend picker](../../manual/content/systems/cncnet-lobby.md#invite-a-friend).
These `TSJ2C-` invitations use the CnCNet room and its usual game relay. The guest must
confirm the invitation. The game verifies the build, rules, host and channel and checks
the room list before joining. For a passworded room the host returns the key in an
authenticated encrypted message. CnCNet receives the ordinary JOIN with the room key.
A code grants access for up to five minutes and must stay out of logs and public chat.
Revoke before leaving a room unattended. Revocation cannot recall a delivered key.

For the in-game Discord picker, pair the game with the matching external Discord bridge.
The bridge uses the party ID on `send_invite`, the sender and invitation key on
`reply_join` and `accept_invite`, and returns the party ID on a resolved `activity_join`.
It waits for Discord to confirm the current activity before sending. CnCNet invitations
use the bridge. Desktop profile sharing is reserved for Private Play.

Epic friends need only the profile helper beside the game. Both friends sign in on the
Epic Games tab and allow the game to see their friends. The game starts the helper with
`--friends`, so it links no Epic code itself.

The optional Steam friend picker builds into the Windows x64 game. Set this CMake cache
path when configuring the game, separately from the helper build. Leave the path
empty to build without the SDK. Room codes work in either build.

- `OPENTS_STEAMWORKS_SDK` points to the Steamworks SDK root containing `public` and
  `redistributable_bin`. Use a registered Steam application, the matching `steam_api64.dll`
  beside the game, and the Steam overlay. Enable **Use launch command line** in Steamworks
  so the game can retrieve `-OPENTSINVITE=` tickets through `GetLaunchCommandLine` without
  putting the invitation on the operating system command line. Test both an already
  running guest and a launch from Steam.

Review SDK distribution and project license terms before packaging integrations.

## Build and test offline

Use CMake 3.23 or newer, Visual Studio 2022 x64 and an external EOS C SDK with
`Include`, `Lib` and `Bin`. Both helpers build with EOS 1.20.1.3 and 1.15.5. Set
`$env:EOS_SDK_ROOT` to the SDK folder. From the repository root in PowerShell, run

```powershell
$bridge = Join-Path $env:TEMP 'OpenTS-EpicHelpers'
cmake -S tools/epicrelay -B $bridge -G "Visual Studio 17 2022" -A x64 "-DEOS_SDK_ROOT=$env:EOS_SDK_ROOT"
foreach ($cfg in 'Debug','Release') {
    cmake --build $bridge --config $cfg
    ctest --test-dir $bridge -C $cfg --output-on-failure
}
```

The default build produces both helpers and their callback tests in
`$bridge/<configuration>`. To build one executable alone, append
`--target epicrelay` or `--target epicprofile` to the build command.
The full suite uses local EOS substitutes for callback tests. It also runs
each real helper with a missing product ID and checks the profile helper with
an invalid key. These checks stop before loading the SDK and need no credentials.

For the game side, set `$build` to a [configured engine build](../../docs/BUILDING.md).
These tests use local pipes, simulated services and in-memory transports. The last
two commands in the loop check the real helpers with the test process's product
ID cleared. Keep the dummy executables in the test fixture.

```powershell
foreach ($cfg in 'Debug','Release') {
    cmake --build $build --config $cfg --target EpicPipeTest PrivatePlayTest CommanderTest DiscordJoinTest DiscordSocialTest DiscordPolicyTest
    ctest --test-dir $build -C $cfg -R '^(epicpipe|epicprofilepipe|privateplay|commander|discordjoin|discordsocial|discordpolicy)$' --output-on-failure
    $smoke = Join-Path $bridge "smoke/$cfg"
    New-Item -ItemType Directory -Force -Path "$smoke/Epic" | Out-Null
    Copy-Item -LiteralPath "$bridge/$cfg/epicrelay.exe","$bridge/$cfg/epicprofile.exe" -Destination "$smoke/Epic"
    Copy-Item -LiteralPath "$build/tests/epicpipe/fixture/$cfg/EpicPipeTest.exe" -Destination $smoke
    & "$smoke/EpicPipeTest.exe" --unconfigured
    & "$smoke/EpicPipeTest.exe" --profile-unconfigured
}
```

## Configure a developer deployment

In the [Epic Developer Portal](https://dev.epicgames.com/portal), select the
product and open **Product Settings > Clients**. Assign a
[custom game client policy](https://dev.epicgames.com/docs/epic-online-services/eos-fundamentals/client-and-client-policy/client-policy-guide)
with **User required** enabled. Give the client only the capabilities used by
the installed helpers. Both inherit the same client settings in one game launch.
Never use trusted server, publisher or other-user permissions.

| Used by | Service | Required operations |
| --- | --- | --- |
| Both | Connect | [Create or reuse a device ID](https://dev.epicgames.com/docs/api-ref/functions/eos-connect-create-device-id), log in with `EOS_ECT_DEVICEID_ACCESS_TOKEN` and create a product user on first login. |
| Private Play | P2P | Connect to the selected peer over EOS relays and exchange packets. |
| Online Record | Epic Account Services | In the portal, set up an Epic Account Services application with the **Basic Profile**, **Friends List**, **Presence** and **Country** permissions and link the game client to it. All helpers sign in with those four scopes via `EOS_LCT_AccountPortal` in the browser, then `EOS_LCT_PersistentAuth`. |
| Epic friends | Friends, Presence and Custom Invites | Reads the player's friends and their live online/in-game status, finds those who play this game and sends or receives room invitations. |
| Open games | Lobby and Presence | Find, create, join, change, leave and destroy lobbies, and remove members from one's own. Publishes own status (`In Epic Lobby` / `In Game Room` / `In Match`) and current lobby ID (`OPENTS_LOBBY`) in presence, maps the host's country to a broad region tag (`NA`, `EU`, `SA`, `APAC`, `ME`, `AF`), and uses friends' presence to recognize friends who are guests in a lobby. |
| Online Record | [Player Data Storage](https://dev.epicgames.com/docs/epic-online-services/player-and-game-data/player-data-storage-interface/player-data-storage-overview) | Query metadata, read and write the local user's file (`QueryFile`, `ReadFile`, `WriteFile`, `DeleteFile`). Without delete permission a full backup keeps its existing copies. |
| Online Record | [Achievements](https://dev.epicgames.com/community/learning/tutorials/Dl0R/unreal-engine-eos-stats-achievements-and-leaderboards) | Unlock for the local user (`unlockAchievementForLocalUser`). |
| Online Record | [Stats](https://dev.epicgames.com/docs/epic-online-services/player-and-game-data/stats-interface/stats-reference) | Ingest for the local user (`EOS_Stats_IngestStat` with the signed-in user as both local and target user). |

### Online Record definitions

Configure the following in the same deployment before enabling sync.

- Create one manually unlocked [EOS achievement](https://dev.epicgames.com/docs/epic-online-services/player-and-game-data/achievements-interface/achievements-reference)
  for each of the 110 exact IDs in [`MEDALS`](../../code/commanderrecord.cpp).
  The game filters out modded IDs. There are no stat thresholds or store unlocks.
- Create `OPENTS_PLAYED`, `OPENTS_WINS`, `OPENTS_KILLS`, `OPENTS_GDI_WINS` and
  `OPENTS_NOD_WINS` with [`MAX` aggregation](https://dev.epicgames.com/docs/epic-online-services/eos-fundamentals/tools/bulk-importer-exporter-tool).
  Every submission carries lifetime totals. `SUM` would count prior progress
  again on subsequent syncs and retries.
- Leave `OpenTSCommanderV1.dat` absent for a new player. The game creates that
  single private file on first sync. A zero-byte placeholder fails validation.

### Launch settings

Set the following variables in the process that launches the game. Keep values
out of source control, command lines, screenshots and logs. Use the product's
**SDK Download & Credentials** values unchanged, without surrounding whitespace.
The first five fields must each contain 1 to 511 bytes.

| Variable | Value |
| --- | --- |
| `OPENTS_EOS_PRODUCT_ID` | Product ID |
| `OPENTS_EOS_SANDBOX_ID` | Sandbox ID for the product |
| `OPENTS_EOS_DEPLOYMENT_ID` | Deployment ID in that sandbox. The profile helper accepts ASCII letters, digits, `_` and `-`. |
| `OPENTS_EOS_CLIENT_ID` | Game client ID |
| `OPENTS_EOS_CLIENT_SECRET` | Matching game client secret |
| `OPENTS_EOS_ENCRYPTION_KEY` | Profile helper only, optional. A stable, independently generated 32-byte random storage key as exactly 64 hexadecimal digits, with no `0x` prefix. |

When a player signs in, the helper checks that the storage key opens their record, then stores a copy of the storage key as
`OpenTSKeyV1.dat` in that account's private storage. On a PC without the variable
it reads the key from there. This file is encrypted with a key derived from the
product, sandbox and deployment IDs, which is not secret, so only the Epic sign-in
protects it. Without the variable or a stored copy, the derived key encrypts all files.
The helper stops with `ERROR KEY` if the variable differs from the stored copy.
The SDK
cache is under `%LOCALAPPDATA%\OpenTS\EpicProfile\<deployment>`. The relay helper
ignores the key. Both helpers search for `EOSSDK-Win64-Shipping.dll` beside the
helper and in the SDK `Bin` directory configured at build time.

## Inherited pipe protocol

Use inherited standard input and output pipes. Each message is printable ASCII
terminated by one LF, with single spaces between fields and no CR. After login
each helper emits `READY <puid>`. The profile helper adds ` EPIC` after a sign-in with
an Epic account. Started with `--sign-in`, it emits `SIGNIN` when it opens the browser
and waits up to ten minutes. `ERROR SIGNIN <result>` and `ERROR LINK <result>` give
the EOS result. Otherwise it uses the remembered account or the device ID. The product user ID is 32 lowercase hexadecimal
digits. Started with `--friends`, the profile helper serves the friends commands instead of the storage ones,
needs a remembered Epic account and emits a bare `READY`. `--friends-sign-in` opens the browser first.
`ERROR FRIENDS <result>` means Epic refused the friends list.
Started with `--lobby`, the relay helper also needs a remembered Epic account and emits a bare `READY`. It then
serves the lobby commands and `ROOM`, but not `PAIR`. `--lobby-sign-in` opens the browser first and waits up to
five minutes. A refused sign-in is `ERROR SIGNIN <result>`, and `ERROR LINK <result>` when this PC's player belongs
to another account. A helper waits up to 15 seconds for another one on the PC to finish signing in. `STOP` or closing input ends the session without a reply. Failures end
the session with `ERROR <code>` when output is still writable. Common codes are
`CONFIG`, `PROTOCOL`, `SDK`, `LOGIN` and `LOST`. Login times out after 60 seconds.
Keep pipe contents out of logs.

| Helper | Game sends | Helper replies |
| --- | --- | --- |
| Relay | `PAIR <peer-puid> <socket>` once after `READY` | `RELAY` after a matching relayed connection event. Each field is 32 hex digits and must contain at least one nonzero digit. |
| Relay | `SEND <hex>` after `RELAY` | No acknowledgement. Incoming packets arrive as `DATA <hex>`. Each packet holds 1 to 1,100 bytes. |
| Relay | `BRIDGE` once after `RELAY` | `BRIDGE <port>`, the port on 127.0.0.1 that carries the room and the match. |
| Relay | `ROOM <host-puid> <socket>` once after `READY`, in place of `PAIR` | `BRIDGE <port>` at once. The room's host names itself. |
| Relay | `PEER <puid> <lobby-id> <match-id>` in a room, for up to 15 others | `UP <puid>` for each relayed connection and `DOWN <puid>` when it is lost. The IDs are 8 hex digits each, all different, and neither 0 nor `ffffffff`. |
| Relay | `DROP <puid>` in a room | No reply. The helper closes that connection. |
| Relay | `MATCH <process-id>` once after `BRIDGE` | `MATCH`. From then on the helper reads no more commands and ends with that process. |
| Lobby | None | `ME <hex-name>`, the name of the player's Epic account, and `REGION <tag>` (`NA`, `EU`, `SA`, `APAC`, `ME`, `AF`) when the account's country maps to one. |
| Lobby | `SEARCH` in no game | `GAME <lobby> <owner-puid> <members> <friend> <text>` for each open game, with `1` for one that a friend is in (as host, listed member or via presence `OPENTS_LOBBY`) and `0` otherwise, optionally followed by `GAMEREGION <lobby> <tag>`, then `LISTED <count>`. `UNLISTED <result>` if Epic refuses. |
| Lobby | `HOST <seats> <key> <text>` or `JOIN <lobby> <key>` in no game | `LOBBY <lobby> <owner-puid>` or `REFUSED <result>`. A key is 128 hex digits. The text holds up to 1,000 characters and may contain spaces. Only a game from the last list can be joined. |
| Lobby | None | `MEMBER <puid> <key>` for each player in the game, this one included, `NAME <puid> <hex-name>` for the others and `GONE <puid>`. `CLOSED KICKED`, `CLOSED CLOSED` or `CLOSED LOST` once this player is out. |
| Lobby | `TELL <seats> <text>` from the game's owner | No reply. The helper stores the latest one at Epic. |
| Lobby | `KICK <puid>` from the game's owner | No reply. `GONE <puid>` follows. |
| Lobby | `LEAVE` at any time | `LEFT` once the room is closed. Another game and another `ROOM` may follow. |
| Profile | `FORGET` | `FORGOTTEN` after dropping the remembered Epic account. |
| Profile | `READ` | `PROFILE <hex>` or `EMPTY` only when `QueryFile` returns `EOS_NotFound`. |
| Profile | `WRITE <hex>` | `SAVED` after the complete transfer succeeds. |
| Profile | `UPLOAD <name> <hex-path>` | `UPLOADED <stored-bytes>` after uploading a local save file (`.SAV`/`.PRV`/`.SED` as `S_<name>`, or `OpenTSSavesV1.dat`, up to 32 MB). Save files are packed when that makes them smaller: the tag `OTSPACK1`, the original size as a little-endian 32-bit value, then an MSZIP buffer from the Windows Compression API. |
| Profile | `DOWNLOAD <name> <hex-path>` | `DOWNLOADED` after writing atomically to `<path>`, or `MISSING` on `EOS_NotFound`. Packed files are unpacked first. Files without the tag are written as they are. |
| Profile | `DELETE <name>` | `DELETED` once the `S_<name>` file is gone, or `KEPT` when the service refuses. |
| Profile | `UNLOCK <id> [<id> ...]` | `UNLOCKED` on success, including previously unlocked IDs or `EOS_NoChange`. |
| Profile | `STATS <played> <wins> <kills> <gdi-wins> <nod-wins>` | `STORED` after ingestion succeeds. |
| Friends | None | `FRIENDS [<account>:<hex-name>[:<1\|0>:<hex-status>] ...]` when the list of friends who play this game or their online status changes (online friends sorted first). The helper reads the roster again every two minutes. |
| Friends | `INVITE <account> <ticket>` | `SENT` or `UNSENT`. |
| Friends | None | `OFFER <number> <ticket>` for an invitation from a current friend, then `WITHDRAWN <number>` if it lapses after two minutes or the sender is no longer a friend. |
| Friends | `ACCEPT <number>` | `JOIN <number>`, or `LOST <number>` if the invitation is gone. |
| Friends | `DECLINE <number>` | No reply. |

The bridge speaks CnCNet's version 3 relay protocol: each datagram starts with the
32-bit IDs of its sender and its receiver. The room and the match register with it as with a
CnCNet relay. Datagrams travel on channel 2 with up to 1,100 bytes including the IDs, and are
dropped while the Epic connection is away.

In a room every helper connects to every other one. A datagram goes to the player whose
lobby or match ID it names, and one to `ffffffff` goes to everybody's lobby. The helper
takes from each connection only datagrams that name that player as the sender. While two
players have no connection, their datagrams travel on channel 3 to the room's host, or to
another player if the host is out of reach, and that helper passes them on once. A lost connection never ends a room or the match. The helper
calls the player again every second, and after a minute every ten seconds. Once a match
runs, a player who closes the connection is gone for good.

The helper starts a search at most every 2.5 seconds and changes a game at most every
1.5 seconds, or after ten seconds once Epic has counted too many requests. It leaves the Epic
lobby 30 seconds after `MATCH`, and at once when it ends without one.

Pairing times out after 60 seconds, and so does each attempt to restore the lost
connection of a pair once the bridge is open. Without a bridge a lost connection ends the helper. A relay policy violation returns
`ERROR POLICY`. The profile helper accepts one pending command at a time, with
60 seconds per operation and 210 seconds idle between replies and requests.
`STOP` also works during an operation. Profile service failures return
`ERROR STORAGE`, `ERROR UNLOCK` or `ERROR STATS`.

The profile payload uses lowercase hex for 1 to 16,384 bytes. Send 1 to 16
distinct achievement IDs per batch. Each starts with `ACH_` followed by 1 to
60 uppercase ASCII letters, digits or underscores. The five totals are unsigned
decimal text, each 1 to 10 digits and at most 2,147,483,647.

## Online Record behavior and limits

**Link Epic**, **Back Up Now** and the automatic backup sign in, fetch the
record and recheck the local and remote copies before writing. The game combines
unlocked achievements, keeps the best stock mission ranks and takes the higher
value of each lifetime total. The record also carries a random binding token.
Better ranks and unlocks return to the active profile, except in an automatic
backup, which only sends. Local statistics stay unchanged. Match history and
profile names stay on the PC. **Restore Saves** only downloads the saves the
player picks.

The first link reserves the device identity for one profile. Windows protects
the local binding in `OnlineCommander.dat` in the profiles directory. Signing
in joins an Epic account to the device's product user, which keeps earlier files.
On another PC the same account opens that user. The game takes the binding token
from the record and replaces a binding file only when no local profile can use it.

When a first upload includes medals or totals, the game writes a valid record
with an empty progress snapshot to reserve the slot. It then submits unlocks
and stats before writing the combined snapshot. Cancellation or failure can
leave a reservation, unlocks or stats in place. Select **Link Epic** or
**Back Up Now** again to retry. The game reads progress from the storage file
and never queries the native achievements or stats to reconstruct it. Players
can modify local progress, so these results are unsuitable for ranked play.

## Private Play privacy and failure behavior

- Direct invites keep their existing `TSJ1P-` format. Private invites use `TSJ1E-`,
  a separate flag in the server count and a distinct handshake context. They allow
  only built-in public note servers. Treat the entire invite as a secret.
- The game sends the guest's product user ID and random check code in the encrypted
  request. Approval releases the host's product user ID and a fresh socket name in
  the encrypted reply. The host accepts at most one request. A decline closes
  the invitation locally and the guest can stop or wait for a timeout.
- The game never starts direct route discovery or router port mapping for a private
  request. The note servers can observe client IP addresses, timing and room tags.
  Epic can observe client addresses and connection metadata. The other game can
  recognize the same product user ID across trials. This is not anonymity.
- The helper sets and checks [Force Relays](https://dev.epicgames.com/docs/api-ref/enums/eos-e-relay-control)
  before login. It checks the policy during operation and requires a relayed
  connection event for the selected peer and socket. Ordinary data waits for
  an encrypted round trip. Policy errors and helper failures end the connection
  without switching to direct play. The helper may restore an interrupted
  connection to the same peer, over a relay again.
- The helper uses inherited pipes for local control and sealed packets.
  Channel 0 opens the connection. Channel 1 carries unreliable encrypted packets
  of up to 1,100 bytes, including the game envelope. The game accepts up to
  1,075 payload bytes per datagram. After 12 seconds without an authenticated
  reply the game closes the link.
- The room accepts only lines signed with the friend's key from the encrypted setup,
  and tells the other game no address but 127.0.0.1. Match datagrams are sealed
  with keys the two rooms agreed on, so Epic cannot read or change them.

## Test matches without Epic

`simulator` builds a stand-in for `EOSSDK-Win64-Shipping.dll`. With it in the helper's own
folder, up to sixteen copies of the game on one PC play through the real helper and a simulated Epic
network. No Epic account, credentials or second PC is needed. The
[network soak](../../docs/NETWORK_SOAK.md#a-match-over-the-epic-relay) starts such a match with `-EpicRoom` and can add
loss, delay and interruptions. Never ship the simulator. It cannot show how Epic's
service, its relays or two real networks behave.

## Before shipping

Keep both helpers, SDK files and project settings out of release packages until
SDK use and distribution have been reviewed. Running separate processes alone
does not settle licensing compatibility.

- Test on two machines with distinct device identities and separate networks.
  Verify first and repeat logins, rejection, expiry, approval and both players'
  **Connected** states, then a whole match with both players' orders. Compare both
  machines' network captures during setup and play. Check IPv4 and IPv6 for traffic to the other machine's addresses,
  including when both machines could connect directly. Keep captures private.
- Interrupt the relay and terminate the helper in separate tests. Confirm that
  neither machine starts direct traversal, discloses address candidates or
  reconnects without a fresh invitation. Check logs and generated files for
  player IDs, invite contents and credentials.
- Try desktop Join and an in-game friend invite separately. Check that the ticket appears
  only after sharing, that guest sign-in waits for **Request to Join**, and that a missing
  helper, withdrawn offer or failed relay never opens a direct route. Repeat with the
  Discord switches off and with a cancelled or failed presence update.
- Test CnCNet independently with room codes, Discord and each enabled provider. Try
  protected and open rooms, full rooms, wrong builds, delayed delivery and revocation.
  Check that accepting joins the intended CnCNet room without starting the Epic helper.
- In a dedicated test deployment, verify first and repeat sync, duplicate unlocks,
  partial failures, storage key mismatch and profile conflicts. Confirm the five
  totals stay stable on repeat sync. Offline tests cannot verify portal policies,
  service behavior or IP visibility on real networks.
- Verify the current SDK and service policies for the intended distribution,
  review the [EOS agreements](https://onlineservices.epicgames.com/services/terms/agreements)
  alongside [the project license](../../LICENSE.md), and settle distribution
  permissions before packaging.
