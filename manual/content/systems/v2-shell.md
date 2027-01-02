---
title: Menu screens
summary: "The full-screen menus the game opens on, their options pages, and the settings the options screen keeps in SUN.INI."
category: interface-controls
keys: []
related:
  - type: system
    id: cncnet-lobby
  - type: system
    id: epic-lobby
  - type: system
    id: achievements
  - type: system
    id: player-statistics
  - type: system
    id: credits-screen
  - type: system
    id: world-domination
---

The holotable groups Campaigns, World Domination Tour, Skirmish, Map Editor, Multiplayer and Options above Saves, Statistics and Achievements. Select a row to see its shortcuts and current information. The classic menu calls Saves the Archive. Both menus include Quit. World Domination Tour is available only when Firestorm is installed.

Select **Campaigns** to start a campaign or open its mission list. The list gives the full campaign name. The globe marks the operation and its available action. Each medal shows the hardest difficulty you have won on. Alternate routes count once in the campaign total. Choose **Easy**, **Medium** or **Hard** when you start or replay a mission. Press `Esc` to go back. Loading a save keeps its difficulty.

On the Directive Map, `Enter` or `Space` skips the flight to the mission. Once the view arrives, either key selects the mission and `R` replays the approach. On the globe, `O` or `Home` centers the mission and restores the default zoom.

In **Skirmish**, choose **Official** for the maps that come with the game or **Custom** for downloaded maps and saved maps you generated. Put downloaded multiplayer maps in `Maps\Custom`. Choose **Map Generator** under **Custom** to set up your own terrain. **Random Map** on either tab generates and selects a new map with random terrain and dimensions scaled to the player count. For a fixed Huge or Gigantic map, choose **Map Generator**. Hover over a rule in Skirmish or a room to see what it does.

Choose Tiberian Sun or Firestorm in Skirmish or when hosting a room. Guests receive the host's choice along with the room rules. Each setup remembers its last choice. Select a house color in Skirmish, CnCNet or LAN rooms to open the swatches. Pick a color or press `Esc` to close them. A 2:1 diamond grid scrolls behind the menus and fades at the edges. Navigation sounds use `ui_select.wav`, `ui_rollover.wav`, `ui_back.wav` and `ui_toggle.wav`.

Tabs, sections and the pages of a list change at once, on the holotable and in the settings menu during a match.

Choose **Options > Interface > Shell theme** to set the colors of menus and dialogs. **Auto** follows your World Domination Tour side on the holotable and your faction during a match. Observers get the Unassigned theme in Auto. Choose **Unassigned**, **GDI** or **Nod** to keep that theme in both places. **HUD colors** controls whether the battlefield interface uses your side or house color.

Turn off **Options > Interface > Skip intro** to play the Westwood logo at startup. The holotable then plays the intro for your saved shell theme and fades into the live menu. With **Auto**, you get the intro for your tour side, or the green Unassigned intro if you have no side. Press `Esc` to skip the current movie. The menu opens directly after the logo if the matching movie is missing or **Reduce flashes** is set to **Reduced**.

When a button opens a dialog, the dialog expands from that button and returns to it when you close it. Choose **Options > Accessibility > Reduce flashes > Reduced** to skip these effects.

Drag the scrollbar or use the mouse wheel to browse long lists, including profiles, missions, cutscenes, saves and the playlist. The profile picker opens with the active profile in view.

In **Player Profiles**, select a profile, pick a theme logo and choose **Apply** or **Switch**. The arrow keys move between profiles and themes. **Cancel** discards the theme selection. **New Profile** (`N`) opens the name, profile type and theme choices. Hover over **Local** or **Epic** to see what each stores. The [online commander record](/systems/online-commander/) explains the Epic cloud backup.

In **Achievements**, **Service record**, **Commander dossier**, **Campaign cutscenes** and **Credits**, press `Tab` for the next tab or `Shift+Tab` for the previous one. The left and right arrows also switch tabs. After a match, use the same keys to switch between **Summary** and **Statistics**.

## Map Editor

**Map Editor** on the main menu opens a map to set up a battle on it and play that battle live. Choose a map, sides and rules as in Skirmish, then select **Open editor**. The map opens with time held and the starting forces in place. Shroud and fog of war are off. The page has its own setup: the first visit copies the Skirmish choices, with three computer players if Skirmish has no opponents. Later changes do not affect Skirmish.

The editor places and changes vehicles and infantry, called units below. It cannot place structures, change terrain or save a map, and your setup lasts until you leave.

The editor needs a screen at least 700 lines high. A battle in it cannot be observed, recorded or played back. Its page leaves out the Horde Defence, Disc Arena, Reinforcements, Sole Survivor and Siege modes, and any other mode that needs shroud or fog of war.

### Set up the battle

While time is held, the sidebar shows the units you can place instead of what you can build. Scrolling, zooming, selection and orders work as usual. Orders wait until time moves. Selected vehicles and infantry take an order up on the first frame and start to move on the next one.

1. In the row above the cards, choose the side the units are for. **YOU** is your own side. Every side can receive GDI and Nod units.
2. Open the **Infantry** or **Vehicles** tab and click a card. The types of the chosen side come first.
3. Click open ground. Keep clicking to place more of the same type. Up to three soldiers of one side or its allies share a cell. A red cross marks a cell that cannot take the unit. Bridges, intact walls and structures never can.

A placed unit starts on guard for a human player and on area guard for a computer player. A placed harvester looks for Tiberium.

The buttons above the tabs change units that are already on the map:

| Tool | Effect |
| --- | --- |
| **Move** | Lift the selected units, then click where to set them down. A group keeps its shape. A unit whose own cell is taken goes to the nearest open one. |
| **Copy** or `Ctrl+C` | Place more of the selected unit's type for the same side. |
| **Remove** or `Delete` | Take the selected units off the map. |
| **Undo** or `Ctrl+Z` | Take back the last change made in this pause. The list of changes ends when time moves or a mark is set. Orders are not part of it: give the unit a new order, or press Stop. |

With nothing selected, choose **Move**, **Copy** or **Remove** first and then click a unit. **Move** and **Remove** then stay in hand for the next one. Right-click or press `Esc` to put a tool away.

A moved unit keeps a standing order such as guard or area guard, and loses its destination and target. Units attacking it go on doing so, and it leaves its team when time moves. Units in the air, underground, on a dock or in the middle of deploying cannot be changed.

### Play it live

The bar at the top of the battlefield stays in the same place whether time is held or runs. Once time runs, the sidebar is the usual one and you build and fight as in any battle.

| Control | Effect |
| --- | --- |
| **Play** or `Space` | Run the battle. The same button and key hold time again at the next complete frame. |
| **+1** or `.` | Advance one frame and hold again. |
| **Reset** or `Ctrl+R` | Go back to the starting setup. |
| **Mark** or `Ctrl+M` | Keep this moment as it is, whether time is held or runs. A new mark takes the place of the earlier one. |
| **To mark** or `Ctrl+B` | Go back to the marked moment. |

Holding time puts away a structure that waits to be placed and ends the repair, sell, power and waypoint modes.

The starting setup is kept when time first moves, and changes made after a **Reset** become part of it. A mark stays as it was made. To keep later changes with it, select **Mark** again before time moves. A mark never replaces the starting setup. Both remain available after the battle has ended.

A battle in the map editor is unrated. Options cheats, regular saves, quicksaves and autosaves are disabled. To leave, open the options menu and choose **Exit map editor**. The battle, its starting setup and its mark are discarded. The map file stays unchanged.

## Save archive

Select **Saves** on the holotable. Use the left and right arrow keys, scroll over the picture or choose a neighbouring thumbnail to browse the archive. Open the large picture to find that save in the load screen.

The load screen groups saves under **Campaign**, **Skirmish** and **WDT**. Click a tab or press `Tab` or `Shift+Tab` to switch categories. Each tab remembers your selection while the screen is open. When saving, the current game determines the category.

Each row shows the faction emblem, save name and date. Select a row or a neighbouring preview to bring that save to the centre. Click the main picture to enlarge the current frame or map. While loading, `Space` does the same. Press `Esc` to return to the list.

The selected preview alternates between a short, silent movie loop and the battlefield map when both are available. Each fills the whole frame. Campaign footage comes from the mission. Skirmish footage comes from the side's victory or defeat movies and does not indicate the outcome. Reducing flashes keeps the preview still. A missing movie or `.PRV` picture never prevents loading.

New campaign, skirmish and local tour saves can show a scorecard event, elapsed time, kills and losses below the picture. Older saves without those records omit the statistics.

## Multiplayer

By default, the main menu connects to [CnCNet](/systems/cncnet-lobby/) using your active player profile. Other players can see your profile name while you are connected. The open game count includes compatible rooms with space for you, even if they require a password. To stop the background connection, turn off **Stay connected outside the lobby** under **Options > Online**.

On the multiplayer globe, circles mark example CnCNet sites and cyan diamonds mark example Epic regions. These markers show approximate locations. They do not indicate live availability or your current route. Epic chooses a relay automatically for Private Play.

- **Online · Epic** (`O`) opens the [Epic lobby](/systems/epic-lobby/), with its own list of games. It needs an Epic account.
- **Invite a Friend** (`Q`) opens the [service and friend picker](/systems/cncnet-lobby/#invite-a-friend). Choose Discord, Epic Games, Steam or a room code before opening CnCNet.
- **Epic Private Game** (`E`) opens [Private Play](/systems/private-play/), a match with one friend over an Epic relay. Choose **Host by Code** or **Host via Discord**, or join with a friend's code or invitation.

The main menu shows **Review Invite** for an incoming [Discord friend invite](/using/discord-invites/) and **Join a Friend** when the details are ready. The invitation determines whether you enter CnCNet or Private Play.

## Options pages

Open Options from the main menu or during a match. The pages are Game, Video, Audio, Interface, Controls, Accessibility, Online and Developer. Resting the pointer on a row shows what it changes, in a box under the row's column or, where the column is full, at the foot of the page.

Use the up and down arrows to move through the list on the left. `Tab` moves down and `Shift+Tab` moves up. To switch tabs above the settings, use the left and right arrows or `Page Up` and `Page Down`.

The Game page holds game speed, automatic placement of upgrades, saving and cheats. Set cheats before a match. They become read-only when it starts.

Under **Video**, **Display & Filtering** holds the display mode, the frame rate cap, High Dynamic Range, the shroud and the filtering of the picture. **World** holds water, ground, lights and crowds. **Animation & Destruction** holds movement, HD artwork and what happens to things that are hit. A picture beside the rows shows the setting you changed last at its present value, as a short film where it is about movement; the Interface page shows units and the sidebar the same way. Films stand still in a network match and with [reduced flashes](/systems/v2-shell/#accessibility-page). The pictures are the files of `Shell/Preview`; a page whose files are missing shows none. Under [Audio](/systems/audio-options/), choose **Mixer & Music** for levels, voices and the playlist or **Ambience & Acoustics** for environmental sound, spatial effects, radio filters and interface sounds.

Under **Options > Online**, the **Epic Online Services** group has the [cloud backup](/systems/online-commander/) switch and its status, **Invites from Epic friends** for [CnCNet room invitations](/systems/cncnet-lobby/#invite-a-friend), and links to Epic's **Terms of Service** and **Privacy Policy**. The **Discord** group has **Discord status** and **Discord invites**. Both must be on for Discord invitations to CnCNet rooms and Private Play. When the Discord bridge is installed, you can check its status and connect or disconnect your account here. The group also warns if a Windows compatibility setting blocks the Discord overlay.

The Developer page (enabled with `[Debug] Developer=yes`) holds render-only visual scales, diagnostic toggles, `HTOL demo` (testing the `HTOL.INI` skirmish overlay), and the `TEST & NET BENCHMARK` group (`Net profile` selector, `RUN SUITE`, and `VIEW REPORT` opening a scrollable benchmark report modal and writing `Debug\DEVBENCH_REPORT.TXT`).

## Accessibility page

The Accessibility page keeps its settings in `SUN.INI` under `[Accessibility]`. They change only what the local player sees and presses; none of them reaches a save, a recording or the network. They cover the reduction of lightning flashes, screen shake, the health bar display, the colour and keys of the build grid, menu video static, and the caption and chat speech settings. Screen shake defaults to off. With cutscene captions on, a movie that has a caption file shows its text over the picture. With announcer captions on, each line spoken by EVA, CABAL or a scripted mission voice also shows as text at the bottom centre of the battlefield, with the speaker's name. Chat speech reads the chat lines other players send, and chooses its voice by language.

## Menu video

The video behind the main menu's pages plays muted stretches taken from random places in the cutscene files in the game's `cutscenes` folder. The EVA and CABAL logo in the header shows the side's colour at its left edge while it speaks.

## Vehicle idle animations

A vehicle that has stood idle in view for 12 seconds now and then moves on the spot: subtle motions every 30 to 45 seconds, and a character piece every 3 to 5 minutes, one at a time on screen. The motions are drawn only, so the game plays the same with them on or off. `[Video] VehicleIdleAnimations=` chooses `All`, `Subtle` or `Off`, and the Animation group of the Video page has a row for it. `IDLEANIM.INI` in the game folder sets the rates and which unit types play which motions; without it a built-in table applies.
