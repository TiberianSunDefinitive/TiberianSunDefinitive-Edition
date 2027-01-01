# Upstream port log

Upstream is the remote `origin` (OpenTS). Each stage ports single commits onto `modernization`.
Plan: docs\_triage\plan-upstream-port.md.

## Stage 2: crash and bounds fixes (branch upstream-s2, from modernization db191380)

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| 9a147f53 Use bounds-checked LZO decompressor (#142) | 69d3a682 | adapted | no | no | Vendored LZO 2.10 in thirdparty/lzo replaces our code/lzo*.cpp; ScenarioState result for scenario reads, TXT_SCENARIO_DATA_DAMAGED is string id 1118 (ours had none past 1117); upstream-only hunks (miniaudio notices, contract tests, scenario file holder) left out. Release record set to 0.2.41. |
| 3f67994a Bound the route search's cell record and corridor list | 2a4a3c17 | adapted | yes (a search that hit the bound now gives up instead of corrupting memory) | no | Guards added to our pointer-based node code. Each cell also takes an entry from our 65536-entry open-node pool (upstream has none), so review commit 245f35cd bounds on that pool too; the effective limit is 65,536 cells, not upstream's 131,072. |
| 213cf971 Drop a tiberium cell that can no longer spread | - | skipped | no | no | Our Spread_AI already drops a cell that cannot spread (and one of another type). |
| 6c6b8621 Queue a tiberium cell to grow only once | - | skipped | no | no | Our Queue_Growth already tests GrowthState and Growth_AI clears it on every exit; only the classic-passes branch lacks the test, and that branch is meant to reproduce the original. |
| fce04341 Track radar blips per pixel | 1ea6c253 | adapted | no | no | Radar tracking moved to a per-pixel map. code/hashtable.h kept because our zone tables still use it. |
| 1a147670 Carry zone and subzone ids on large maps | 2a815b47 (partial), then ident-zones branch | re-implemented | yes (route length cap) | yes (stamp 0x000236) | Zone, subzone and parent ids, the Zones layers and the banned-edge set are 32-bit. The packed 16-bit hash tables are replaced by code/zonelinks.h, which keeps the old bucket order so route tie-breaks are unchanged on maps that fit 16 bits. CellZoneStruct is 8 bytes and saved raw with the layers under 0x000236; older saves are read as 16-bit and widened (code/zoneids.h). Both loops of Update_Cell_Subzones are clamped and have no (short) casts. |
| 4deded83 Fix docking bay distance overflow on large maps | d751055b | clean | yes (only past ~181 cells; picks the correct bay) | no | |
| eff36723 Fix veinholes counting mature vein cells twice | daf5947e | clean | yes (vein count, spread limit) | no | Vein state is saved but no layout change. |
| 5ca5e2ba Prevent repeated kills during vehicle death animations | 7af11348 | adapted | yes (hits on a wreck are ignored) | no | Guard placed ahead of our Tiberium-friendly heal block. |
| 021aca6a Bounds-check map cell validity against the cell grid | - | skipped | no | no | Our Is_Valid already rejects cells outside the array. |
| afdcc88f Delete an undeploy unit when its placement fails | e8120c8a | clean | yes (frees the object) | no | |
| 9cee376e Save infantry types that have no animation sequence | d300e892 | clean | no | no | Same bytes are saved, no layout change; the controls block is now always allocated, so a type without a sequence no longer saves a null block. |
| 77107b2c Stop the score screen overrunning its table with nine houses | fed20cf2 | adapted | no | no | |
| c0ec7918 Fix a crash when Tiberium debris lands on a slope (#508) | 9918aa41 | clean | no (same random draws) | no | |
| 27819b07 Fix out-of-bounds dash pattern reads for rally and waypoint lines | b5efce61 | clean | no | no | |
| 07b930b2 Stop deployed buildings promoting through the deleted unit | - | skipped | no | no | Our VeterancyClass has no promotion callback and a copy only carries the experience, so the bug is not present. |
| c9f09c19 Fail a load with an unmatched pointer instead of exiting | 4e40a759 | re-implemented | no | no | Our save docs and test harness differ (no docs/SAVE-FORMAT.md, no doctest), so done by hand with a plain-executable test in tests/swizzle. A scenario read with unresolved references now returns NotRead instead of exiting. |
| 6e721557 Refuse a save request while no scenario is active | f35ca8e3 | re-implemented | no | no | |
| 4e54f3dc Remove a burning victim with no shape when its run ends | b7befe4e | adapted | no | no | |
| a5ddcd96 Draw an aircraft's shadow without taking it off the map | c9715bec | clean | no | no | Presentation fix; no longer toggles the occupying-cell state during a draw. |

Release records for the picked commits were set to 0.2.41 in 689f1d6a.

## Known bugs from upstream's tracker (branch upstream-bugs, from modernization 985d02de)

Change records use `release: unreleased`. Rows marked "Definitive" are gated on Rulesets::Is_Definitive().

| Issue | Upstream | Ours | How | Sim change | Note |
| --- | --- | --- | --- | --- | --- |
| #204 Shift-click toggle also issues orders | 6a97ed66 | 7c93b747 | clean | no | |
| #266 Alliance message uses country scheme | 9eb90b9b | 31b2a032 | adapted | no | Our line uses wsprintf and IniName; only the scheme changed. |
| #275 Theme display-name match is case sensitive | 43b70c74 | 35347d75 | adapted | no | Manual pages resolved to our wording. |
| #237 Zero armour-modified damage forced to 1 | e0a8c998 | 555021bc | adapted | yes | Manual pages resolved to our wording. |
| #247 ScenarioInit not balanced on read failure | fcc42f2b | ce63869c | adapted | no | Six early returns in our Read_Scenario_INI, including the unresolved-pointer return. |
| #283 Keyboard bindings saved under a different class | 7908c2aa | a9ad973b | adapted | no | Both save sites now use CCFileClass KEYBOARD.INI. By reading, CDFileClass already resolved the same profile path, so no behaviour difference was found; this is consistency only. |
| #177 Missing Neutral/Special house type | - | 70c4e008 | written | no | Houses skipped when the type is absent; Special ally loop guarded. |
| #186 Random-map init assumes four house types | - | 83ed80f6 | written | no | |
| #200 AI raise-money treats -1 as found | - | 51420729 | written | yes | Also guards Delete_Index(-1) in building.cpp. |
| #244 Scripted camera speed unchecked | - | c6a964f2 | written | no | |
| #269 Random start-position search unbounded | - | 9531c0b6 | written | yes | Best of 8 random candidates, farthest from taken starts; 400 attempts; fallback to map centre. |
| #276 Queued theme not validated | - | 7b39a84a | written | no | |
| #284 Side archives released before new set mounted | - | 2227296a | written (reduced) | no | The required archives are checked first; the old set is released only if they exist. Not a full mount-then-swap. |
| #530 Theater load failed file opens | - | 15e62518 | written | no | Cache of loose-file probes per theater; mixfile lookups stay live. |
| #192 Property-based building pick | - | 411c2859 | written | yes (Definitive) | |
| #195 Finished vehicle that cannot exit refunded | - | 53d2bebf | written | yes (Definitive) | Vehicle stays held until a factory can release it. Follow-up 8bbd2388 (small-1127): a human house's held unit is cancelled and refunded after Rules [General] HeldUnitTimeout seconds (default 60, 0 = wait for ever); unsaved countdown restarts on load; AI unchanged. |
| #199 Verses percentages lose a point | - | dc0615da | written | yes (Definitive) | |
| #205 Campaign aircraft firing in shroud | - | f3e81d03 | written | yes | |
| #206 Transport accepts passengers while docked | - | 7d20c450 | written | yes | Docked = radio contact with a building or tethered. |
| #216 CloakStop no effect | - | 91abff83 | written | yes (Definitive) | |
| #217 Map override resets CollateralDamageCoefficient | - | 2c99497c | written | yes | New unsaved flag on the type; the rules file starts over. |
| #220 Recloaking beside enemy sensors | - | 6cb168c4, 7db4d8d7 | written | yes (Definitive) | `Is_Ready_To_Cloak` refuses to recloak while an enemy senses the object's cell; a cloaked unit that enters coverage is not forced to decloak. Ability cloakers and cloak-generator cells are excluded. Only sensor-array buildings set the cell's `SensedBy`, so a `Sensors=` unit next to the object does not block recloaking (upstream's spec tests adjacent sensor technos). |
| #221 Airborne jumpjet vehicles take no explosion damage | - | ad087646 | written | yes (Definitive) | |
| #223 Hijacked vehicle can deploy | - | cad64cd1, f2299d14 | written | yes | Refuses deploy only for a hijacked vehicle with `DeploysInto=` when the vehicle or the hijacker has a nonzero `BuildLimit=`. Other hijacked vehicles still unload, fire and deploy. |
| #232 Gas kills create visceroids from any object | - | f7d49454 | written | yes | |
| #236 Unusable primary beats a rearming secondary | - | d3bef525 | written | yes (Definitive) | |
| #239 Animation-planted Tiberium never grows | - | 16336be4 | written | yes | |
| #252 RandomRate collapses | - | 3066826b | written | yes | |
| #253 Animation damage ignores its Warhead | - | c85a4c9e | written | yes (Definitive) | |
| #261 NoAutoFire not applied to AI scans | - | b0247c77 | written | yes (Definitive) | |
| #267 Destroyed harvester scatters Riparius | - | 61dddf11 | written | yes | The Tiberium-heal spill keeps Riparius. |
| #268 SkipScore ignored in multiplayer | - | e9a63e21 | written | no | |
| #274 Harvester-under-attack EVA with no attacker | - | 74cadd5d | written | no | |
| #227 Incremental sight skips inner offsets | - | fcf49202 | written | no | Incremental sight now scans the full radius; more work per step. The owner accepted this CPU cost (2026-11-27): no change. |
| #230 Smudge bounds test uses origin cell | - | 55c0753b | written | no | |
| #225 Hotkeys during scripted input lock | - | c8a9dcdd | written | no | Beacon, Orbital Drop, order-mode and taunt keys, which are read earlier in Keyboard_Process, are not covered. |
| #210 Placement accepted when released outside view | - | a21f81ba | written | no | |
| #207 Allied spies shown disguised to allies | - | bd86682f | written | no | New InfantryClass::Is_Disguise_Shown. Radar blips not changed. |
| #214 Cloaked allied objects cannot be clicked | - | 04fc7962 | written (partial) | no | The steady cloaked state was already visible to allies; fixed the fade phase only. |
| #222 Harvest cursor over bridges | - | 1cb88371 | written | no | |
| #279 No no-deploy cursor for empty transport | - | 0eea867e | written | no | |
| #280 Sidebar wheel with no scenario | - | e13fbcd0 | written | no | |
| #259 Animation DetailLevel above 2 never draws | - | f9606b26 | written | no | |
| #273 Campaign casualties left only for GDI | - | b05665bf | written | no | Bar colours follow position now (yellow left, red right). Follow-up ab6fa488 (small-1127): colours follow the side (GDI yellow, Nod red), the player's bars always left. |
| #161 Multiple EMPs overwrite stun | - | 1be366f9 | written | yes (Definitive) | |

## Stage 3: pure gameplay bug fixes (branch upstream-s3, from modernization c0940c1b)

Group A of docs\_triage\upstream-stage3-list.md. None of these bugs was fixed on upstream-bugs, and none needs a save layout change. Change records use `release: 26.11.1` (401d197f). Ported in upstream's own order.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| c3f0e56f Move a vehicle off a structure's cell instead of destroying it | 070d81de | adapted | yes | no | Our Scatter already takes three arguments; manual page for C4Warhead kept ours plus one sentence. |
| 486f38e1 Fail an AI defense node when no defense is picked | 37df6c49 | clean | yes (AI) | no | |
| e91691b2 Guard a teamless aircraft when a team passenger unloads | a66a6845 | clean | no | no | |
| 634b5678 Skip destruction shake counts for a zero ShakeScreen divisor | 9d98b3ec | adapted | no | no | Manual page ShakeScreen reworded: the crash warning is replaced by the guard. |
| b6a86ccb Stop parsing Verses when the list runs out | cc3bc3f4 | adapted | no | no | Code applies on top of our double-precision parse. Manual page Verses reworded. |
| d32c74cc Skip sight reveal for objects in limbo | b53bad6b | clean | yes | no | |
| d8ae229b Reveal nothing for a negative sight range | 35cd3e0f | clean | yes | no | |
| 072787b9 Raise no AI-trigger teams for human houses | da39041b | adapted | yes (AI) | no | Check wraps our loop; opening-truce filter and horde guard kept. |
| 3144a745 Keep AI deployed structures that have no UndeploysInto | be7fde59 | clean | yes (AI) | no | Manual pages for Artillary, IsJuggernaut and TickTank keep our wording plus one sentence. |
| d6dd9803 Let computer healers keep allied targets | 06c99a85 | adapted | yes (AI) | no | Combined with our Tiberium-healer rule: the target is dropped only when Combat_Damage() >= 0 and it is not a Tiberium heal target. |
| 2762242b Store the fired superweapon's index on the launching silo | 89e03fc0 | adapted | yes | no | Manual: the reordering warning removed. |
| b58bede0 Suspend a superweapon granted only by switched-off structures | 2610c3f9 | adapted | yes | no | Our Enable_Available_Super_Weapons (plugs, match rules) rewritten as a forward scan that tracks whether any granting structure (or host of a granting plug) is on. |
| 283dabae Apply firepower biases to railgun ambient damage | b5083d7c | clean | yes | no | |
| 6a85006c Use the configured low-power build rate coefficients | 027b16f4 | adapted | yes (only for a changed rules value; shipped values give identical results) | no | Manual: power page, three key pages. |
| c8a5d447 Attach spawned particles to their particle system | 84771430 | clean | yes (presentation object ownership) | no | |
| 0a2f2af2 Clear a guard destination before approaching a new target | 4091e93c | clean | yes | no | |
| 9f49d034 Keep a carried vehicle's turn rate while on a carryall | c9818dff | clean | yes | no | |
| 7fb87b27 Copy Cloakable from the aircraft type | ac9feb09 | adapted | yes | no | Manual: cloakable page keeps our text, caution removed. |
| 9674e6ad Do not offer vehicle theft against allied vehicles | 9bb2e9c7 | adapted | no (cursor) | no | Condition now uses Is_Ally; our Harvester immune test kept. |
| 232eb98e Use damaged art for a damaged depot's second repair animation | 8cab6028 | adapted | no | no | |
| 532c8755 Include underground units in next and previous object | 9023705a | clean | no | no | |

Built and the full ctest suite passed (69 of 69). Not run in the game: no skirmish smoke or determinism baseline was done on this branch.

## Follow-ups (branch small-1127, from modernization 26.11.1)

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| 2e60cb07 Hold the harvester truce to one list | 8ed80e08 | adapted | no | no | Only the infantry.cpp cursor hunk: the thief test now passes the unit's Class. The house.cpp defeat hunk needs upstream's Count_Owned helper, which we lack, and was outside the brief; our defeat test still discounts HarvesterUnit[0] only. The manual caution about the thief cursor is removed. |

## Stage 3 group B (branch stage3-b, from modernization 26.11.2)

Owner-approved behaviour changes of docs\_triage\upstream-stage3-list.md. Each switchable item is active under the Definitive rules only (RuleGate or AIFix) and has its own `[General]` rules key that defaults to yes; with the key off, or on the original rules, behaviour is as before. Not ported by decision: B5 (cumulative factory discount), B7 (upstream harvester docking). Change records use `release: 26.11.3`. Built and ctest 69 of 69 after every commit; not run in the game.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| B1 2b8095f2 Leave running trigger timers alone when enabling again | af6f0b6c | adapted | yes (Definitive) | no | Key EnableTriggerKeepsTimer. |
| B2 7a47c01e Count an anti-aircraft secondary weapon in the AI air rating | 4ea91131 | adapted | yes (AI, Definitive) | no | Key AIAntiAirSecondWeapon; AIFix::Anti_Air_Secondary. |
| B3 e1ac64c8 Keep charging defenses working through low power | 8eaf6b27 | adapted | yes (Definitive) | no | Key ChargeThroughLowPower. A Powered=yes defender that draws power still cannot fire in a shortage (operational test). |
| B4 2f119203 Make Stop put units on guard where they stand | cbe688c7 | adapted | yes (Definitive) | no | Key StopGuardsInPlace. Vehicles and infantry only (structures and aircraft untouched); harvesters and vein harvesters are left out and keep the old rule (guard only while harvesting), so a harvester heading for or waiting at a refinery is never parked on guard in front of a bay. |
| B6 569fbd77 Keep map-placed crates in skirmish and network games | 8b46d94a | adapted | yes (Definitive) | no | Key MapCratesKept; crates part only. |
| B8 13d8c69a Add ImmuneToEMP to exempt types from EM pulses | 812fa88e | adapted | yes | yes: stamp 0x000237 | Not switchable. Key becomes unset/yes/no (std::optional<bool>); explicit no makes a core defender vulnerable. Older saves: yes loads as yes, no as unset. Our key already existed as a plain flag, so only the three-valued part was ported; the paralyzed event is still sprung for a core-defender vehicle only. |
| (ours) HeldUnitTimeout manual page | 10c25557 | new | no | no | Page for the 26.11.2 key. |

## Stage 5: fixes to 2026-12-16 (branch upstream-s5, from modernization d51cc2c2)

Upstream surveyed to 9a34f096 (2026-12-16). The owner's word: the "fix first" list and the smaller fixes of the review of that date. The never-ported determinism batch (plan stage 4) is not in this branch.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| 6a7140eb Delete an isometric tile that cannot be placed | 7e884469 | clean | yes (object lists) | no | |
| ba8233fd Bounce debris off cliffs to the north and west | 2a8c2efa, 742e26a9 | clean, then our fix | yes | no | Upstream's table fix leaves one case returning facing 8 (north-west approach, only the north flank raised), which reads past BounceMatrices[4]. Ours wraps it with Facing_Add. Not in upstream; worth offering. |
| 2fc9c688 Clear sub-cell bits to find the free-spot cell origin | 6641555d | clean | yes | no | |
| 0ad8f29a Snap to the cell center by truncating toward zero | dddd33a0 | clean | yes (negative coordinates only) | no | |
| 8c6c9200 Stop BufferIOFileClass freeing a cache buffer the caller supplied | a7d56ecd | adapted | no | no | Code only; upstream's test lives in tests/replay, which we do not have. |
| 11b3fd90 Advance the depth row past a left clip inside a transparent run | b4eaf72f | adapted | no (drawing) | no | Code and record; upstream's test addition needs its rlezshape harness (see next row). |
| 2964f86b Read zero depth outside the building depth shape | 96694ad0, 43e2ff5b, 3f84d25d | adapted | no (drawing) | no | Our lock scopes and NULL-lock fallback kept. The row reader is in code/depthrow.h so tests/depthrow can test it alone; upstream's rlezshape harness (opents_add_test, the whole blitter) was not brought over. The zero row is twice the width because two remapping blitters step it twice a pixel (unreachable today). simlint refuses thread_local, so the rows are plain statics as upstream's. |
| 28e22dc7 Clear the bridge flag when a passenger boards a transport | 09984ade, 72417a1d | adapted, then our fix | yes | no | Upstream clears IsOnBridge before Limbo(); Pick_Up then looks for the passenger in the ground chain and leaves it linked in BridgeOccupierPtr (dangling once the passenger is deleted, and written to saves). Ours clears it after Limbo(). Also cleared when an infantryman commandeers a vehicle (ours only). Upstream has the same ordering; worth offering. |
| b4820cc8 Explode a homing projectile where it loses its target | f3d1ec9b | adapted | yes | no | Added to our passes_ground condition. |
| 33ecf155 Start the unload exit search directly behind the transport | 8fa5ff04 | adapted | yes | no | |
| 1bd207f7 Launch straight shots level | b8f718c4 | adapted | yes | no | Manual page projectile-flight not edited. |
| 0f7d4ca6 Delete a reinforcement member left unplaced | ac4acb1c | adapted | yes | no | |
| edeee376 Delete an overlay that cannot be placed | db863391 | adapted | yes (object lists) | no | The Mark ramp hunk was already ours. |
| 0b77fd5e Spring each house trigger tag once per frame | 982d8884 | re-implemented | yes | no | Our per-frame loop was already safe; only the base-attacked loop changed, with the same index-tracking pattern. Own change record. |
| cfa7f5bb Restore saved pointers to the cell outside the map | e8599606 | re-implemented | no | no (new saves write identity UINTPTR_MAX for &BlubCell; no stamp) | Ours saves addresses, not numbers: SwizzleManagerClass::Assign_ID / ID_Of keep a fixed-identity table. An older save that holds the BlubCell address still fails to load. |
| f8d80edc Widen the tunnel fields so later tunnels keep their index | a853f5e0 | adapted | yes (maps with more than 128 tubes) | yes: stamp 0x000253 | Only FootClass::CurrentTube widened (char to int). CellClass::Tube is already a short in ours and CurrentTubeDir cannot pass 99. |
| 68dfab41 Keep the height bonus to sight range from wrapping on high ground | 40795d24 | adapted | yes | yes: stamp 0x000253 | TechnoClass::SightIncrease char to int. |
| PR #144 (open) Bound the multiplayer map preview against the block it arrives in | d4393fc9, f7bddedd | adapted, then our additions | no | no | Ours adds: Receive_Remote_File refuses a length of 0 or above 32 MiB and ignores blocks outside the file (upstream trusts FileLength, BlockNumber, BlockLength: heap write by a hostile host); Create_Paletted_Preview zeroes its palette. Neither is in upstream or the PR; worth offering. |
| Issue #549 (open) WallTower for a computer house | e634c19d | ours | yes (computer houses that wall) | no | Sell_Wall gets a `placing` argument used by the three BuildingClass::Unlimbo calls; Flush_For_Placement lets an upgrade through an overlay under its host. AI_Raise_Money and AI_Takeover still call Sell_Wall without effect (left alone: Sell_Wall refunds nothing). |
| (ours) AI_Raise_Money and walls | d240a334 | ours | yes (computer houses with walls, when selling for money) | no | The owner's reading (2026-12-16): the computer sells only what pays. A wall segment pays nothing (Sell_Wall discards the cost), so the dead Sell_Wall call and the node deletion are gone: the segment stays standing and in the plan. Laser fence posts are structures and are sold with a refund as before. AI_Takeover's wall loop is still without effect. |
| da8d0f94 Count passenger Size in the team load and fully-loaded scripts | - | not taken here | - | - | Needs b586f83a (vehicle transports, Size, SizeLimit), which we lack. The owner wants the mechanic (2026-12-16): ported on its own branch. |

Built (0 errors) and the full ctest suite passed (339 of 339) at 3f84d25d. Reviewed read-only by five reviewers with a refuting pass each (workflow wf_6d2b3c0c-119); the confirmed findings are the "our fix" entries above.

## Passenger Size and vehicle transports (branch passenger-size, from upstream-s5 3f84d25d)

The owner's word (2026-12-16): keep the size mechanic for parity. Plan: docs\_triage\plan-passenger-size.md (study wf_c999fdd6-7ae; implementation, review and fixes wf_4dbdf6eb-c75).

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| b586f83a Let transports carry vehicles | 4caa92f0, 03e7583e, 30dff5b6, fcd1392f, 5eb658c9, 8983e168, 2968b223, 144452ae | adapted | none at default keys; yes for a type with IsVehicleTransport, Size or SizeLimit | yes: stamp 0x000254 (three type fields) | Every vehicle-specific change is keyed on the transport's IsVehicleTransport, the unload position and the docking refusal included (upstream's are unkeyed and would change stock unloads and the random stream). The flag takes effect on vehicle transports only: a vehicle cannot reach a landed aircraft's cell. Rules in code/passengersize.h, tested by tests/passengersize. |
| c5d85098, 22757ec3, 29be64d9, efc36187 | 8983e168, 2968b223 | adapted | as above | no | Keyed. |
| da8d0f94 Count passenger Size in the team load and fully-loaded scripts | 51e92d6c | adapted | none at Size 1 | no | Mission pages 14 and 43 in our wording. |
| (ours) review fixes | 54c3dbfa, c89acc84 | ours | flagged transports only | no | No boarding across bridge levels; no hello to a busy vehicle transport (it cut the waiting vehicle's own radio contact every frame). |
| 53c1f063 Send unloaded passengers one cell clear | - | left out | - | - | Changes stock unload destinations; the owner's to decide. |
| 3bcc2d06 Bring ship reinforcements in at a water edge | - | left out | - | - | Naval; will conflict at the _Create_Group attach in reinf.cpp. |

Built (0 errors), ctest 340 of 340 at c89acc84. One isolated 3000-frame skirmish (terrace, 3 computers, seed 12345) gives the same frame checksums as upstream-s5 at 3f84d25d on all 3000 frames. Nothing with IsVehicleTransport=yes has been run in the game. manual/data/ini-keys.yaml entries were generated with the manage.py fix of modernization 1f15d255 applied uncommitted; run manage.py update after the merge.

## Stage 6: fixes and parity to 2026-12-22 (branch upstream-sync-1224, from modernization e4a8135f4)

Upstream surveyed to 66984722c (2026-12-22). Local `upstream/*` patches and upstream reference snapshots were left untouched (conflict check deferred). Physics files (`code/fly.cpp`, `code/htol.h`, `code/jumpjet.cpp`, `code/drive.cpp`, `code/hover.cpp`, `code/mech.cpp`, `code/ship.cpp`, `code/walk.cpp`) were not edited.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| 66984722c Use default mission settings for an object with no mission | worktree `upstream-sync-1224` (`code/mission.cpp`) | adapted | yes (only when `CurrentMission` is `MISSION_NONE` or out of range) | no | Returns default-constructed static `MissionControlClass` before indexing global `MissionControl[CurrentMission]`. |
| e3406584a Keep orders given to an aircraft during a strafing pass | worktree `upstream-sync-1224` (`code/aircraft.cpp`) | clean | yes (preserves `MissionQueue` at end of strafing pass) | no | Placed after `IsLockedStraight = false;` and before `HTOLWantsDock` / `Assign_Destination(NULL)` / `Enter_Idle_Mode()`. |
| 8ec0d79fe Read INI decimals in double precision | worktree `upstream-sync-1224` (`code/ini.cpp`, `code/suprtype.cpp`) | clean | yes (double-precision `Get_Float` and `RechargeTime`) | no | Switches `INIClass::Get_Float()` from `strtof` + `/ 100.0` to `strtod` + `* 0.01`, and `SuperWeaponTypeClass::Read_INI()` `recharge` from `float` to `double`. |
| 17207c107 Keep earlier Verses values when a file omits the key | - | skipped | no | no | Already handled in `code/warhead.cpp` (`ini.Is_Present(Name(), "Verses")`). |
| 7538eb4dc Add AttackController to choose how an aircraft attacks | worktree `upstream-sync-1224` (`code/attackctrl.hh`, `code/ccini.h/.cpp`, `code/airctype.h/.cpp`, `code/aircraft.cpp`) | adapted | none at `Auto`; yes when set | yes: stamp `0x00026A` | Explicit `AttackController=` (`Auto`/`Hover`/`Shuffle`/`Strafe`) overrides per-type `CurleyShuffle=` and `[General] CurleyShuffle=`. Fixed-wing `HTOL=yes` aircraft ignore `Hover`/`Shuffle` and keep `projectile_strafes`. `Compute_CRC` hashes only when non-`Auto`. |
| eb2a2fdc8 Add support for AIRepairBaseNodes (#564) | worktree `upstream-sync-1224` (`code/airepairrules.h`, `code/rules.h/.cpp`, `code/building.h/.cpp`) | adapted | none at default `no`; yes when `yes` in campaign | yes: stamp `0x00026A` | `[AI] AIRepairBaseNodes=` enables `IsToRepair` for non-`ScenarioInit` campaign AI placements outside base plans. |
| Issue #575 (open) Airborne jumpjet Fog of War sight | worktree `upstream-sync-1224` (`code/airlook.h`, `code/display.cpp`) | ours | yes (fog/sight refresh for non-aircraft airborne objects) | no | `All_To_Look` and `Constrained_Look` always scan `LAYER_AIR`/`LAYER_TOP` for non-aircraft objects even with default `AircraftLookPerCell=no`; aircraft keep their `AircraftLookPerCell=` contract. |

Built Release x64 (exit 0) and CTest passed 560 of 560 (including `ini`, `upstreamsync1224`, `saveident`, `damagekeys`, `htol`, `simlint`, `missionfixes`, `wheelloco`, `turnsmooth`, `shiploco`, `rocketlogic`). Committed on `upstream-sync-1224` as `84f1beeb4`. Merge into `modernization` was initially deferred while breakable-ice edits to `code/display.cpp` and `tests/CMakeLists.txt` were in progress. Not playtested in game.

## Stage 7: rebased Dec 16-26 upstream sync and audit fixes (branch upstream-sync-1226, from modernization 8da8c4ade)

Upstream surveyed to `b016fcf9e` (2026-12-26). Rebased all Stage 6 items from `upstream-sync-1224` onto current `modernization` (`8da8c4ade`) under save stamp `0x00026D` (`SaveStamps::Upstream_Sync_1226`) alongside the remaining audited Dec 17-23 gameplay/parity fixes. Physics files (`code/fly.cpp`, `code/htol.h`, `code/jumpjet.cpp`, `code/drive.cpp`, `code/hover.cpp`, `code/mech.cpp`, `code/ship.cpp`, `code/walk.cpp`) remain untouched.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| 66984722c Use default mission settings for an object with no mission | worktree `upstream-sync-1226` (`code/mission.cpp`) | adapted | yes (only when `CurrentMission` is `MISSION_NONE` or out of range) | no | Rebased from `upstream-sync-1224`. |
| e3406584a Keep orders given to an aircraft during a strafing pass | worktree `upstream-sync-1226` (`code/aircraft.cpp`) | clean | yes (preserves `MissionQueue` at end of strafing pass) | no | Rebased from `upstream-sync-1224`. |
| 8ec0d79fe Read INI decimals in double precision | worktree `upstream-sync-1226` (`code/ini.cpp`, `code/suprtype.cpp`) | clean | yes (double-precision `Get_Float` and `RechargeTime`) | no | Rebased from `upstream-sync-1224`. |
| 7538eb4dc Add AttackController to choose how an aircraft attacks | worktree `upstream-sync-1226` (`code/attackctrl.hh`, `code/ccini.h/.cpp`, `code/airctype.h/.cpp`, `code/aircraft.cpp`) | adapted | none at `Auto`; yes when set | yes: stamp `0x00026D` | Rebased from `0x00026A` to `0x00026D`. |
| eb2a2fdc8 Add support for AIRepairBaseNodes (#564) | worktree `upstream-sync-1226` (`code/airepairrules.h`, `code/rules.h/.cpp`, `code/building.h/.cpp`) | adapted | none at default `no`; yes when `yes` in campaign | yes: stamp `0x00026D` | Rebased from `0x00026A` to `0x00026D`. |
| Issue #575 (open) Airborne jumpjet Fog of War sight | worktree `upstream-sync-1226` (`code/airlook.h`, `code/display.cpp`) | ours | yes (fog/sight refresh for non-aircraft airborne objects) | no | Rebased from `upstream-sync-1224`. |
| 825ff1197 Refactor aircraft attack logic / `Salvo=` (#571) | worktree `upstream-sync-1226` (`code/airsalvo.h`, `code/airctype.h/.cpp`, `code/aircraft.h/.cpp`) | adapted | none under `CurleyShuffle=yes` / strafe with unset `Salvo`; fixes `CurleyShuffle=no` / `AttackController=Hover` infinite-ammo loop | yes: stamp `0x00026D` | Keeps deferred `IsToSpendAmmo` model so `code/fly.cpp` and `HTOL` need no changes; deducts one round per completed salvo (and on target change when hovering without shuffle) while preserving negative unlimited `Ammo`. |
| 18bdb37b9 Allow players to use the deploy command to deploy aircraft (#566) | worktree `upstream-sync-1226` (`code/airdeploy.h`, `code/aircraft.h/.cpp`, `code/techno.cpp`, `code/infantry.cpp`, `code/event.cpp`) | adapted | yes (deploy command/click validation) | no | Loaded aircraft transports and carryalls can deploy in flight over structures and elevated ground, while landed-on-structure aircraft, empty vehicle/air transports, and non-garrisoned structures are refused. Preserves `CommandeeredFrom`, `UnitTransform` charge checks, hijacked `BuildLimit` protection, `#279` empty-transport `ACTION_NO_DEPLOY` cursor, mine/flare infantry deploy, and garrison evacuation. |
| 0c8070f8f Hospital and Armory queue logic & busy structures (#559) | worktree `upstream-sync-1226` (`code/building.cpp`, `code/infantry.cpp`, `code/event.cpp`) | adapted | yes (infantry service queuing and negative armory `Ammo`) | no | Scoped `RADIO_CAN_LOAD` busy-queue bypass to `IsHospital`/`IsArmory` infantry so multi-dock helipad/airstrip `Find_Docking_Bay` semantics stay intact; clears queued `ArchiveTarget`/`NearbyObject` on Stop (`IDLE`) or exhausted/unpowered structure; preserves negative `Ammo` on armories. |
| 14248845b Support per-aircraft reload rate (#563) | - | skipped (already covered) | no | no | Upstream's manual confirms `ReloadRate=` only takes effect on aircraft (`UnitReload=yes` pads do not service ground vehicles); our `AircraftTypeClass::ReloadRateOverride` (`0x000235`) already implements the exact behavior. |
| 6204db8d0, 160772a2e, 17207c107, a1116baa1, 042e5eea3, f5810de6a | - | skipped (already covered) | no | no | TEvent 80, double-precision/omitted `Verses`, named armors + per-armor permissions (`Modifier.<armor>`, `ForceFire`, `PassiveAcquire`, `Retaliate`, `Organic`), and warhead object-kind modifiers already match on `modernization`. |
| 2f5e4cf67..b016fcf9e (2026-12-26 manual commits, 6 total) | - | skipped | no | no | `manual/tools/` and `manual/site/` diverged (114 files); `9f3ae2784` (`KEYBOARD.INI` duplicate-key caution removal) is intentionally not taken because our `Init_Hotkeys` still calls `HotkeyCommands.Add_Index` without deduplicating key IDs. |

Built Release x64 (exit 0) and CTest passed 578 of 578 (including `upstreamsync1226`, `airdeploy`, `salesurvivors`, `ini`, `saveident`, `simlint`, `htol`, `multidock`). Committed on `upstream-sync-1226` as `c7ca959cf`. Merge into `modernization` was initially deferred while parallel edits to `code/suprtype.cpp` and `tests/CMakeLists.txt` were in progress; not playtested in game.

## Stage 8: 26.12.21b upstream sync (`b016fcf9e..9c2d5e9dd`) and Step 3 ports

Upstream surveyed across the 123 commits in `b016fcf9e..9c2d5e9dd`: 11 ported (plus partial `d91dc772f`), 47 already covered, 53 skipped and 12 deferred. Also ported 10 Step 3 fixes and multiplayer host/client save version filtering. No save stamp, serialized layout or version changes.

| Upstream | Ours | How | Sim change | Save layout | Note |
| --- | --- | --- | --- | --- | --- |
| `d91dc772f` Fix a bunch of desyncs, including saveload in multiplayer (#584) | 26.12.21b (`code/combat.cpp`) | partial | yes (UB/desync fix) | no | Ported the 1-line `Calculate_Projectile_Pitch` fix; EMP load registration was already present. Subzone, ion blast and Tiberium queue serialization remain deferred. |
| `48fe067b7` Fix crashes when an animation is missing | 26.12.21b (`code/droppod.cpp`, `code/ionblast.cpp`) | adapted | no | no | Guarded missing pod entry and ion beam, blast and splash types while keeping existing `AnimCreate` protections. |
| `5df662ca4` Fix the mouse wheel scrolling the sidebar outside the game | 26.12.21b (`code/wheelgate.h`, `tests/wheelgate/`) | adapted | no | no | Added movie and input-lock checks to `WheelGate` while retaining list scrolling, zoom and existing game-state guards. |
| `9bd04e674` Fix a crash with map names that are very short or very long | 26.12.21b (`code/scenario.cpp`, `code/init.cpp`) | adapted | no | no | Bounded scenario filenames before start, read and INI copies. |
| `6a36ac4ed` Block hotkeys, the sidebar and the radar after Lock input | 26.12.21b (`code/gadget.h`, `tests/inputlock/`) | adapted | no | no | Gated legacy gadget input while locked, preserving drawing, held releases and LivePlay editing. |
| `1419f68a8` Use the laser settings of the weapon that fires | 26.12.21b (`code/techno.cpp`) | clean | yes (visual/weapon match) | no | Passed the firing weapon to `Laser_Zap`. |
| `796762d81` Don't open a gate while it is being sold | 26.12.21b (`code/building.cpp`) | clean | yes | no | Rejected `Open_Gate` while a gate is selling. |
| `26531a887` Keep the facing of a vehicle when a carryall drops it | 26.12.21b (`code/aircraft.cpp`) | adapted | yes (Definitive only) | no | Preserved carried vehicle facing in Definitive rules; kept north in Classic. |
| `88dad60e1` Don't play DeploySound when a transport unloads | 26.12.21b (`code/unit.cpp`) | adapted | no | no | Suppressed `DeploySound` for cargo-only unloading while retaining unload command and voice. |
| `d098482c1` Use the green and blue of LaserOuterColor | 26.12.21b (`code/laser.cpp`) | clean | no (drawing) | no | Used specified outer green and blue channels for nonblinking lasers. |
| `afd8455ed` Draw no shadow for projectiles with Shadow=no | 26.12.21b (`code/bullet.cpp`, `code/shaderfx.cpp`) | adapted | no (drawing) | no | Checked `IsShadow` in both CPU (`bullet.cpp`) and GPU (`Draw_Orca_Bomb`, `Projectile_Shadow` in `shaderfx.cpp`) paths. |
| `a6ce43b5a` Fix a crash when a player with a long name leaves | 26.12.21b (`code/netdlg.cpp`) | adapted | no | no | Bounded player departure and connection messages by destination buffer size. |
| `fdb7f404` Never give an observer the objects owned by its country | 26.12.21b (`code/house.cpp`) | adapted | no | no | Skipped observer houses in country-based object ownership lookup. |
| `02187d49` Sell and Undeploy fixes and separation (#538) | 26.12.21b (`code/hud.cpp`, `tests/selllogic/`) | adapted | no (input guard) | no | Guarded HUD sell clicks and sell hotkey on deployed vehicles while keeping local undeploy/event protocol. |
| `579db268` Ask the whole war factory list who owns one | 26.12.21b (`code/house.cpp`) | adapted | yes (Definitive AI) | no | Checked full `BuildWeapons` list in Definitive emergency sales; kept first two in Classic. |
| `93ce295e` Carry the scenario file in the save game | 26.12.21b (`code/loaddlg.cpp`, `code/savemgr.cpp`) | partial | no | no | Stopped failed replay/restart before rendering and cleared side overrides on load cancel; scenario embedding deferred. |
| `406473ad` Keep the first binding of a key KEYBOARD.INI binds twice | 26.12.21b (`code/keyboard.cpp`) | adapted | no | no | Retained the first nonzero keyboard binding and left unbound actions alone. |
| `51b52aa3` Fix blitter depth and alpha pointer stepping | 26.12.21b (`code/blitblit.h`, `code/rlerle.h`, `tests/simdblit/`) | adapted | no (drawing) | no | Fixed five software blitter pointer steps; verified all four RLE depth variants and alpha stepping in `SimdBlitTest`. |
| `1bd139c4` Resume the music after ion storms and briefing replays | 26.12.21b (`code/theme.cpp`, `code/theme.h`, `code/themeplan.h`, `code/ion.cpp`, `code/mainloop.cpp`) | adapted | no | no | Preserved `THEME_QUIET`/`THEME_PICK_ANOTHER` and trigger tracks, cancelled queued `IONSTORM` on storm end, and cleared stale `IonSavedTheme`/`IonSavedFraction`. |
| `f7dee463` Pick only allowed music tracks when the playlist runs short | 26.12.21b (`code/theme.cpp`, `code/theme.h`, `code/themeplan.h`, `code/scenario.cpp`) | adapted | no | no | Removed ineligible fallback tracks, added 1-second `RetryAt` backoff (keeping `ListEnded` strictly for repeat-off), reset playlist state across transitions, and cleared `Score` after crossfade-deferred final tracks. |
| `49d66e69` Replace wsprintf with snprintf and a destination size (#155) | 26.12.21b (`code/house.cpp`, `code/event.cpp`) | partial | no | no | Bounded alliance and defeat messages; unrelated legacy formatting deferred. |
| `f8dc4849` Skip drawing shapes whose files are missing | 26.12.21b (`code/alphashp.cpp`, `code/builtype.cpp`, `code/draw.cpp`, `code/isotype.cpp`, `code/progress.cpp`, `code/sidebar.cpp`, `code/techtype.cpp`, `tests/cameooverride/`) | adapted | no (drawing) | no | Guarded missing shapes, alpha images, building depth (header/bounds checked), cell shadows, slope depth and loading bars; used `XXICON` for missing cameos. |
| (ours) Multiplayer host/client save version filtering | 26.12.21b (`code/savever.h`, `code/savever.cpp`, `code/savemgr.cpp`) | written | no | no | Enforced exact internal version and game type in both the multiplayer host picker UI and client load execution. |

Built Release x64 (0 errors) and passed 675/675 CTest checks (including `simlint`, `wheelgate`, `inputlock`, `selllogic`, `cameooverride`, `simdblit`, `themeplan`, `airharv`, `actionids`, `harvrefinery`, `keyhold`, `hudaudio`, `terrainlight`, `gpumesh`).
