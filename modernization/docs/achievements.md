# Achievements

Design and rationale: `_triage/design-achievements.md`. This file records what is built.
Milestone 1 (catalog, per-profile progress, retroactive scan, screen) and milestone 2 (main menu
entry, match tracking for every catalog event, the in-game unlock notice and the "earned this
match" panel) are in. Built, not run.

Before milestone 2 the screen existed but was hard to find: its only entry points were the
small `ACHIEVEMENTS n/85` text link in the main menu footer (beside INTRO, CREDITS, VERSION) and
the `ACHIEVEMENTS [A]` button on the Statistics screen. No option or profile setting hid it.
Matches unlocked nothing live; the retroactive scan picked up campaign wins and service-record
totals only once the player was back in the menus.

## Files

| File | Role |
| :--- | :--- |
| `ACHIEVEMENTS.INI` (game directory) | The catalog: 85 entries. Read through `CCFileClass`, so the data directory applies. |
| `Profiles/<name>/ACHIEVE.INI` | What the profile has earned. Written like `CAMPAIGN.INI`: `.tmp`, size check, `.bak`, atomic replace (`ProfileClass::Save_Achievements`). |
| `code/achievements.h/.cpp` | Catalog loader, progress load and save, retroactive scan, `Achievements_Report`, match tracking (`Achievements_Match_*`, `Achievements_Note_*`). |
| `code/shellachieve.h/.cpp` | The v2 screen, its glyph drawing, the badge and the "earned this match" panel other screens borrow. |
| `code/hud.cpp` | `Update_Achievement_Toast`: the in-game unlock notice. |

New `.cpp` files need no `CMakeLists.txt` edit: it globs `code/*.cpp` with `CONFIGURE_DEPENDS`.

## ACHIEVEMENTS.INI

`[Catalog] Version=` is raised whenever entries or conditions change; a profile saved under an
older version is scanned and written again. `[Achievements]` lists the section ids in file order;
display order is category, then `Order=`. A listed id with no section, no `Name`, or an unknown
`Category` is skipped with a debug-log line; a duplicate id is ignored.

Keys per `[ACH_*]` section: `Order`, `Name`, `Description`, `Category` (CampaignGDI, CampaignNod,
Firestorm, Skirmish, GameModes, WorldDomination, Multiplayer, CombatEconomy, ExplorationEggs,
Mastery), `Tier` (Bronze, Silver, Gold, Single), `Hidden`, `Type` (OneShot, Counter), `Goal`
(forced to 1 for OneShot), `Event`, `Retroactive`, `Glyph`, `Group`, and any `Condition.<Key>`.
The file header documents the condition keys. Values must not contain `;`.

`Retroactive=yes` marks the entries the scan evaluates. The `RetroSource=` documentation key of
the proposed list was dropped from the installed file.

Glyphs drawn: MEDAL (also the fallback), CHEVRON, STAR, TARGET, SHIELD, HELMET, TANK, FACTORY,
BOLT, SKULL, GLOBE, CRATE, BIOHAZARD, RADAR, EMP, FLAME, TACITUS. All are vector shapes in
`shellachieve.cpp`; no bitmap art.

## ACHIEVE.INI

```ini
[Meta]
Version=1
CatalogVersion=1
Profile=Default
Updated=2026-11-15T18:30:00
RetroScanned=1

[Progress]
; <id>=<unlocked 0|1>,<progress>,<goal>,<date>[,R]
ACH_GDI_FIRST_BLOOD=1,1,1,2026-11-15T18:30:00,R
ACH_SKIRM_10_WINS=0,4,10,

[Sets]
; The maps or stages that counted toward a set achievement.
ACH_GDI_ALL_BRANCHES=GDI1A,GDI2A,GDI3A
```

`,R` marks an unlock recorded from existing profile data rather than earned live. Only entries
with progress or an unlock are written. Loading is tolerant: an unreadable file reads as empty,
malformed fields fall back to 0, progress is clamped to `0..Goal` (the goal in the catalog wins
over the stored one), `unlocked=1` or progress at the goal makes the entry unlocked, set items
are upper-cased, deduplicated and limited to letters, digits and `_`. Saving re-reads the file
and updates it in place, so unknown sections and keys survive. Hand edits are honoured and never
revoked.

## Retroactive scan

`Achievements_Refresh()` loads the catalog once, loads the profile's progress when the active
profile changes, and re-runs the scan whenever the size or write time of the profile's
`CAMPAIGN.INI`, `RECORD.INI` or `WDT.INI` changes. At the end of a match the same scan runs
once more as a live scan (below), so what the match's records prove counts as earned in it. The scan only raises progress and
unlocks. It records them silently, counts them, and `Achievements_Take_Notice` returns one line
("N PRIOR SERVICE RECORDS IMPORTED") once; the screen shows it as a banner.

- Campaigns: the campaign record is probed by the map names of the four campaigns under every
  campaign slot 0..15, because the slot number comes from rules that may not be loaded. A map
  counts as won when `State=Completed`; its difficulty is `BestDifficulty`, or `LastDifficulty`
  for older records. Missions won before a difficulty was recorded count toward completion and
  "any difficulty" entries only, not toward the Normal and Hard tiers (decision 5). A campaign
  counts as finished when `TimesCompleted` is set for it (looked up by `IniName`, only when the
  campaign table is loaded) or its last map is won (GDI12A, NOD12A or NOD12B, FSGDI09, FSNOD09).
- Skirmish, harvest and kill counters come from the `RECORD.INI` totals through
  `Play_Stats_Load`. Hard-AI and speedrun entries read the last 60 matches. The multiplayer
  entries (`ACH_MP_LINK_ESTABLISHED`, `_TEN_WINS`, `_FIFTY_WINS`, `ACH_MP_NO_QUIT`) count only
  LAN and online matches among those 60 that kept no AI difficulty, because that is the only
  record proving every opponent was human; older multiplayer wins wait for the live hooks.
  Hard AI reads the difficulty `RECORD.INI` keeps for the match: since 2026-11-16 (b35) that is
  the level of the hardest enemy computer actually played, taken from its house's handicap. Older
  skirmish records kept the setup screen's label, which played the opposite table (an "Easy" record
  was the strongest computer, a "Hard" record the weakest; see `ai_review.md` item 1).
- World Domination Tour entries read the `[Tour]` record (`Side`, `CycleID`, `Owners`). Owner
  values are 1 for GDI and 2 for Nod; `Side` is 2 or 3. The first-drop entry unlocks when the side
  holds more territories on a visited continent than it could have opened with: the larger of the
  compiled front (12 of 30 for either side) and the side's `Start=` count in `WDTRULES.INI`
  (13 per continent in the shipped file). A new cycle id proves nothing, since changing side
  starts one.
- Entries that count other entries (`RequireAchievements`, `ExcludeSelf`) are recomputed after
  every pass until stable.

Retroactive entries never unlock from data that cannot prove them; the multiplayer entries are
therefore limited to the recent match history.

## The screen

`Shell_Achievements_Screen()`. Entry points:

- Main menu item `07 ACHIEVEMENTS` (hotkey `V`), between STATISTICS and OPTIONS. OPTIONS is now
  08 and QUIT 09. Its preview pane shows a completion ring, the three latest unlocks with their
  medal and date, and a bar per category; the strip below reads `ACH 07` with UNLOCKED, COMPLETE,
  GOLD and LAST EARNED tiles. Nav arithmetic in the 3840 x 2160 design space: eight 152-unit rows
  with 12-unit gaps from y=340 end at 1652, QUIT sits at 1706..1818, the controls legend at
  1870..1958, the footer links at 2024..2076; the nav column (x 160..1280) stays clear of the
  preview (x 1440..3680). At 1920 x 1080 everything is half that.
- The footer link was dropped on 2026-11-19 (it listed Achievements a second time beside list item 07). The
  earned count now sits in item 07's sub-line: `Medals earned by this profile · n/85`, refreshed when the
  page is built and when the player comes back from the Achievements screen.
- The Statistics screen's `ACHIEVEMENTS [A]` button, `A` key and header tile.

It never needs a loaded catalog: with none it shows an explanatory line. Layout in the
3840 x 2160 design space (`code/shellachieve.cpp`; every figure below is a named constant there):

- Header: the PROFILE tile only. The completion count is not repeated there; it is the big number
  of the overall strip.
- Tabs, y = 328, two rows of six slots, each 576 x 72 with 12-unit gaps: ALL and the ten
  categories in the order 1..9, 0, `-`, then the twelfth slot holds the status filter. A tab shows
  its jump key as a keycap, its short name, `done/total` and a gauge along its foot. The longest
  label (MULTIPLAYER, EXPLORATION) takes 282 of the 397 units it has, so no label is cut.
- Status filter, the twelfth slot: a cycler reading `STATUS . ALL`, `STATUS . UNLOCKED` or
  `STATUS . LOCKED` (key `F`; a click on the left arrow steps back, anywhere else forward). It narrows the list by state; it is not a second category control.
- Overall strip, y = 508, 124 high, full width: `done / total`, the percentage, one bar, and the
  four tier tallies (gold, silver, bronze, single). Nothing else on the screen repeats the total
  except the ALL tab, whose count is its own.
- Cards: three columns by five rows, 1147 x 233 each with a 20-unit gap, scrolled by row (wheel
  one row a detent, Up/Down, PgUp/PgDn, Home/End, or drag the scroll bar, which is hit-tested 40
  units wide; the pointer holds the middle of the thumb, so grabbing it does not move the list).
  Wheel scrolling works from anywhere on the screen.
  - Emblem (radius 46): earned, the same badge the unlock notice and the score screens draw (tier
    metal disc, dark glyph); not earned, a dark outlined disc with a dim glyph; sealed, a lock.
  - Title (Michroma 32, stepped down to 24 before any ellipsis) and description (26, then 24, 22,
    20, up to the room under the title).
  - One status line at the same place on every card, 64 units above the foot. Left: the tier word
    (in the tier metal once earned) and, on the ALL tab only, the category, with the side in
    faction colour for GDI, Nod and Firestorm entries of one side. Right: `UNLOCKED yyyy-mm-dd`
    in green, a count `4 / 10`, or `LOCKED`.
  - A blue gauge along the foot only on entries that count something and are not yet earned.
    All-or-nothing and earned entries have no bar, so every earned card has the same shape. The
    design document's full green bar on every earned card was dropped for this reason.
  - Earned cards carry a green 6-unit edge and the brighter panel fill; sealed hidden entries show
    CLASSIFIED, the sealed-conditions line, a lock, a dashed border, HIDDEN in place of the tier
    word (the tier is revealed with the name on unlock, as section 1.3 of the design asks) and no
    count. Faction colour is
    used only on the side word, no longer as an unexplained card edge. State always has a word
    (UNLOCKED, a count, LOCKED), never colour alone.
- Order, in every view: entries under way (a counter with progress, not yet earned), nearest done
  first; then earned, newest first; then the rest in catalog order; then the sealed hidden ones.
  The design document gives only "hidden at the bottom" and keeping tier families adjacent; the
  state order is the brief for this screen, so a tier family can be split between the groups.
- The import notice (`N PRIOR SERVICE RECORDS IMPORTED`) sits in the header row beside the title
  and no longer pushes the list down.
- Footer: `WHEEL SCROLL`, `< > CATEGORY`, `F STATUS`, `ESC BACK`, BACK button; hovering BACK or the
  status filter shows the stats screen's HOTKEY tooltip. The profile file name is no longer shown.

Keys: Left/Right and Tab/Shift+Tab categories, `1` to `9`, `0`, `-` jump to a tab, `F` cycles the
status, Esc/Backspace backs out.

Checked offline with `modernization/tools/shellshot` (see its README comment in `shellshot.cpp`):
it builds the engine's own screen class and widgets without the engine and writes the screen to a
PNG. `shellshot.exe --audit` fits all 85 entries (and their sealed form) into the card and reports
none cut, no title stepped down, none over two lines and no status line crowded. The tool does
not run the real input loop, so mouse hit-testing, hover and the wheel are checked by reading the
code only. The unlock notice (`hud.cpp`) and the "earned this match" panel are unchanged; they
share the badge, the white display-font name, the soft body line and the metal tier word.

## Match tracking

Everything is judged from the local player's view of the synchronised game. The hooks read game
objects and keep notes in `achievements.cpp`; they write no game state, draw no random numbers,
send nothing and change no CRC, so lockstep play is unaffected. Disk writes (`ACHIEVE.INI`) happen
only when something unlocks and once at the end of the match.

Who earns: a match records nothing unless the active profile is loaded, the catalog is present,
`PlayerPtr` is a player (not an observer), and it is not a replay (`Session.Play`), the map editor
(`Debug_Map`) or a benchmark. A match that uses cheats at any point (`Cheats::Match_Unrated()`)
earns nothing: when cheats go on, the progress the profile had at the start of the match is put
back and saved, and the earned list and pending notices are cleared. Multiplayer entries are
earned in LAN and CnCNet matches as the catalog's conditions allow.

Calls:

| Where | Call | What it decides |
| :--- | :--- | :--- |
| `mainloop.cpp`, after `Shell_Score_Sample` | `Achievements_Match_Sample` | Starts a match record (snapshot for the cheat rollback, service-record totals at the start); watches for cheats; every frame the hill; every 3 frames burrowing units and sinking enemies; every 15 frames structures owned, construction yard and MCVs, limpets on enemy harvesters, Weed Eater deliveries and the lifetime kill, structure and harvest counters. |
| `scenario.cpp` `Do_Win`/`Do_Lose` (after the profile records are written, before the score or debrief screen), `Do_Abort`, `queue.cpp` `Stop_Game` | `Achievements_Match_End(result)` | Every non-retroactive `MATCH_END` entry, the `WDT_BATTLE_WIN` counter, then a live retroactive scan of the records the match just wrote (campaign missions and completions, skirmish and multiplayer wins, Hard AI, speedrun, kill and harvest totals). Once per match. |
| `saveload.cpp` `Load_Game`, after `Post_Load_Game` | `Achievements_Match_Loaded` | Drops the record of the match the save replaced; the next sample starts one for the loaded game. |
| `scenario.cpp` `Do_Win`, after `WDT_Note_Outcome` | `Achievements_Tour_Recorded` | Live scan of the tour board (territory, continent, hegemony and cycle entries). |
| `techno.cpp` `Record_The_Kill` | `Achievements_Note_Kill` | `UNIT_KILL` feats, first kill of the match, kills inside superweapon, drop pod, burrow, bridge and chain-reaction windows. |
| `vein.cpp` `VeinholeMonsterClass::Take_Damage` | `Achievements_Note_Veinhole` | The Veinhole Monster, which is not a techno. |
| `building.cpp` `Captured`, `infantry.cpp` (hijack, thief), `unit.cpp` (hijacker run over) | `Achievements_Note_Capture` | `UNIT_CAPTURE`. |
| `empulse.cpp` `EMPulseClass::Create` | `Achievements_Note_Emp` | `EMP_BLAST`: enemy vehicles inside the pulse radius. A limpet mine's pulse has no source and does not count. |
| `building.cpp` `Proximity_Mines_AI` | `Achievements_Note_Limpet` | `LIMPET_ATTACH` under the Definitive rules, where limpet mines never latch: the player's mine set off by an enemy unit whose type is in `TargetType`. The latch poll in `Achievements_Match_Sample` still serves the Classic and CnCNet rules and the campaign, which keeps the latch. |
| `cell.cpp` `Goodie_Check` | `Achievements_Note_Crate` | `CRATE_PICKUP`, and a Unit or Squad crate in Sole Survivor. |
| `house.cpp` `Place_Special_Blast` | `Achievements_Note_Super` | Opens a strike window for the player's superweapon. |
| `unit.cpp` visceroid merge | `Achievements_Note_Visceroid` | `VISCEROID_MERGE` when the cell is mapped and visible to the player. |
| `building.cpp` `Crossing_Firestorm` | `Achievements_Note_Firestorm` | `FIRESTORM_BLOCK`. |
| `combat.cpp` `Explosion_Damage` | `Achievements_Note_Hazard` | Ice cracked, bridge damaged, chain reaction set off by the player's fire. |

`MATCH_END` conditions evaluated live: `Category` (Campaign, Skirmish (includes the tour),
Multiplayer = LAN or online), `Result` (Win, AnyDecided = win or loss), `Mode` (the `MODES.INI`
section id of `GameModes::Active()`, never in the campaign), `MinOpponents`, `MaxAllies`,
`MinAllies`, `MinHumanOpponents`, `MinHumanAllies` (fighting houses, not observers or passive
houses), `MaxSeconds`, `ForceBases`, `BuiltAll` and `ForbidBuilt` (every structure type the
player owned at any 15-frame look), `MinOwnedAtEnd=TYPE:n`, `NoMCVLostEarly` (an MCV was seen and
none was lost before the first construction yard), `HillVictory` (the hill was decided for the
player's team), `HillUnbroken` (once the team held it alone, it never lost it or had it contested
before the decision), `NoCrateUnitSwap`, `RequireAllModes` (the mode id is added to the entry's
`[Sets]` line; progress is the number of distinct modes won, goal 12 of the 13 modes in
`MODES.INI`). An unknown condition key fails the entry. Entries marked `Retroactive=yes` are left
to the records, so the counters and the records never disagree.

Windows and distances (game frames at 15 per second):

| Entry | Rule |
| :--- | :--- |
| ACH_FEAT_ION_OVERKILL | Enemy deaths within 6 cells of the Ion Cannon's aim point, 8 s after firing, credited to nobody or to the player; 4 or more. |
| ACH_FEAT_CLUSTER_SWEEP | The same for the Multi-Missile, 8 cells and 25 s; 5 or more. |
| ACH_FEAT_DROP_POD | A kill by the player's infantry within 12 cells of the drop point, within 40 s of the call (30 s of the catalog's window plus 10 s for the pods to land). |
| ACH_EGG_SUBTERRANEAN | An enemy structure killed by the player within 10 cells of where a Subterranean APC or Devil's Tongue came up, within 20 s. |
| ACH_FEAT_BRIDGE_DROP | An enemy vehicle dying uncredited within 4 cells of bridge damage the player's fire did, within 10 s. |
| ACH_FEAT_THIN_ICE | An enemy vehicle sinking within 2 cells of ice the player's fire cracked, within 10 s. |
| ACH_EGG_TIB_CHAIN | 3 enemy deaths, uncredited, within 6 cells of a chain reaction the player's fire set off, within 10 s. |
| ACH_FEAT_EMP_SURGE | 5 enemy vehicles (not visceroids or the Core Defender) inside the pulse radius of the player's EMP. |

Lifetime counters (`ACH_MAST_*_KILLS`, `ACH_MAST_1000_STRUCTS`, `ACH_FEAT_HARVEST_*`) are raised
during the match to the service-record total at the start plus the match's own figures, the same
numbers `Play_Stats_Record` folds in, so their notices come up in battle.

## The unlock notice

`Update_Achievement_Toast` in `hud.cpp`, gadget `_AchGadget` (interface, so no shader touches it).
It drains `Achievements_Take_Unlocked()` into a queue and shows one notice at a time for 4.5 s,
with 0.4 s between notices; `+n` in its head counts those waiting. It plays the `Notify` sound
(falling back to `GenericClick`) as each notice comes up. Size 760 x 140 design units scaled by
the HUD scale (380 x 70 pixels at 1080p, 760 x 140 at 2160p): 8-unit tier-colour bar, the
earned badge (r 50), `ACHIEVEMENT UNLOCKED` in the tier colour, the name (34, shrinking to 22
before an ellipsis) and the description (20, down to 15). It is centred across the tactical view
at the top and drops below the mission timer, the hill or Orbital Drop readout and the
superweapon watch when it would overlap any of them, 12 units clear; the chat message strip drops
below it the same way. A notice whose entry cheats have just taken back closes at once. With the classic sidebar there is no notice; the unlock still counts and
shows on the score screen.

## Earned this match

`Achievements_Match_Earned()` lists the ids unlocked live in the last match, including the ones
the end-of-match scan finds. `Shell_Draw_Earned_Panel` draws them as a 150-unit panel (head `ACH
EARNED THIS MATCH` and the count, then badge, name and tier for as many as fit at 440 units each,
the last place `+N MORE`). The score screen puts it at the foot of the right column (1750..1900),
shortening KEY MOMENTS to 1036..1726; the campaign debrief puts it above BEST SCORES (1272..1422),
shortening KEY MOMENTS to 984..1248. With nothing earned both screens are unchanged. A spectator's
score screen never shows it.

## Approximations and limits

- Tour territory entries unlock after the score screen (the board is written after it), so they
  appear on the achievements screen but not in that match's panel.
- A bullet stopped by the player's firestorm counts whoever fired it, since a bullet does not say.
- `ACH_FEAT_CONYARD_THEFT` accepts any capture of an enemy construction yard; engineers are the
  only capturers in the shipped rules.
- Superweapon, drop pod, burrow, bridge, ice and chain-reaction entries are judged by the windows
  above, not by the engine crediting the kill, which it does not do for those deaths.
- Loading a saved game starts a new record (`Achievements_Match_Loaded`, called from
  `Load_Game` after `Post_Load_Game`): the cheat rollback snapshot is the profile as it stood at
  the load, so a save that carries cheats never takes back what an earlier match earned. Notes
  kept before the load (structures owned, MCV history, hill hold, strike windows) start again
  from the loaded state, so `BuiltAll`, `NoMCVLostEarly` and `HillUnbroken` only see what happens
  after the load.
- Kill counters can run slightly ahead of `RECORD.INI` after a restarted campaign mission, whose
  kills are not folded into the record; progress never goes down.
- `ACH_SKIRM_HARD_AI` scans the last 60 recorded matches, so a skirmish won before 2026-11-16 against
  a seat labelled Hard (the weakest computer then) would still count. No such win is in the
  current profile's record.

Open decisions kept easy to change: retroactive notice style (`Unlock`,
`Achievements_Take_Notice`), campaign difficulty backfill (`Campaign_Progress`, the `qualifies`
lambda), the windows (`Strike_Window`, `Strike_Reach`, `HAZARD_FRAMES`).
