---
title: World Domination Tour
summary: "Choose a contested territory on the globe, fight for it and see how the front changes after the match."
category: maps-scenarios
keys: []
related:
  - type: using
    id: project-status
  - type: system
    id: map-visibility
---

World Domination Tour is a local Firestorm mode. Select **World Domination Tour** on the main menu to open the globe. Firestorm must be installed.

## Entering the tour

Choose **GDI** or **Brotherhood of Nod**, select **Easy**, **Medium** or **Hard**, then choose **Start Tour**. Both choices stay fixed throughout the tour. Returning to an existing tour keeps your faction, difficulty and progress.

Solid amber marks GDI ground and solid red marks Nod ground. Contested territories carry diagonal stripes that stay fixed to the terrain as the globe turns. Green means GDI is pressing. Violet with red stripes means Nod is pressing. The two patterns slope in opposite directions.

Select a theatre on the left or press `F1` through `F12` to move the globe. Hover over a contested territory to locate it. Select it to see its battle details, then select it again or choose **Deploy** to fight there. Moving the pointer leaves the chosen target in place. Click the ocean or press `Home` or `O` to return to the overview. After a battle, the W3N report shows the latest changes to the front.

The game keeps each profile's tour in `Profiles\<name>\WDT.INI` with a `.bak` copy. The `[Tour]` record includes the player's side, cycle, last theatre, AI difficulty, territory owners, challenges and recent battles. A new cycle clears the old front.

The first time a profile reads its tour record and has no `WDT.INI`, the legacy `WDTHist.ini`, looked for in the player's own directory and then in the game folder, is imported: the section named after the player's multiplayer handle, else `Player`, becomes the record. Other sections, including the malformed `[[NONAME]` one, are ignored. The legacy file is then renamed `WDTHist.ini.imported` where it was found, so another profile does not import it again. The main menu shows how much ground each side holds and how many territories are contested.

## Theatres

The tour covers 12 theatres of 30 territories each. Each theatre has its own front. You can fight in any theatre with contested ground. When all fronts close, the side with the most territory wins. Equal shares divide the world. Choose **New Tour** to choose a new faction and difficulty. Select **Back** to keep your current tour. If a tour is still in progress, starting its replacement asks for confirmation.

GDI starts on one side of the map, Nod on the other, and the band between them is disputed. Only a disputed territory can be fought. Each territory carries its own starting units, credits, tech level, player count, and generator settings.

Those settings come from `WDTRULES.INI` beside the game when it covers the continent. Each territory there names a rule profile and may override any of the profile's keys; it also gives the territory's generator seed, its neighbours and the side it starts on. With `LockMap=yes` under `[Tour]` the seed and settings, including the ion storm box, cannot be changed in the map preview, so a territory is always the same battlefield. When the file is missing or does not list every territory of the continent, rules compiled into the game are used and the front runs through the territory list in order.

The screen reads the territory outlines and reticles from `Shell\WDTMAP_V2.TXT` (written by `modernization/tools/wdt/extract_wdt_map.py`) and the Earth from `Shell\EARTHMAP.PNG` and `Shell\EARTHVEC.BIN`. The outlines are Westwood's territories cut to the land of `EARTHMAP.PNG`: coasts follow its coastline, sea crossings between territories are open water, and islands under about 1,500 km² are dropped. The Black Sea territory keeps the water it covers. When the geometry file or the Earth art is missing, the screen shows the territory list and info panel without the map.

## Starting the battle

The battle is a local skirmish against computer players. It does not use Westwood Online or another human. The local player sits the chosen side. A two-player fight is one enemy bot. A four-player fight is two against two: one allied bot and two enemy bots. Alliances cannot be changed. Each territory names a GDI and a Nod commander (`CommanderGDI=` and `CommanderNod=` in `WDTRULES.INI`, names of the commander roster) and the playing style of its enemies (`Style=`: Balanced, Rusher, Turtle, Guerrilla, Steamroller or Urbanist). The enemy bot is the territory's commander of the other side; in two against two the second enemy is the next commander of that side's roster and the ally is the territory's commander of the player's side, so all three differ. A name the roster does not hold, or a territory without the key, takes a commander picked by the territory's place in the tour. The enemies play the territory's style and the ally the skirmish setting. The info panel names the opposing commanders and their style. Tour battles count as skirmishes for the commanders' memory of the player (`RememberHabits`). The generated map has start positions for that player count, and the preview shows 1 on 1 or 2 on 2 to match.

Houses use the campaign's side colours, not the player's skirmish colour: GDI is gold and Nod is dark red, for the player and every computer. In a two against two fight the second house on a side takes a lighter shade of the same colour (light gold for GDI, red for Nod) so allied units can be told apart. Radar dots, the sidebar accents and the score screen follow the house colour.

The territory's rules replace whatever the last skirmish used. The battle is played on the Definitive ruleset in the standard game mode, with shroud and weather on, capture the flag and ghosts off, the territory's AI style and the player's own game speed; multi-engineer follows the territory. The map gets the generator's default tech structures (on, up to 4), so a territory with a set map always generates the same battlefield. The battle's scenario name is the territory's name, which saves and the score screen show. `AllowMCV=no` stops every house, computers included, from building an MCV. `Superweapons=no` stops every house from gaining a superweapon power, including from an ICBM crate, and from building any structure that grants one: the Firestorm generator, EMP cannon, Temple of Nod, missile silo and the upgrade-centre superweapon upgrades. Types that need one of those as a prerequisite go with them (for example the Firestorm wall, waste refinery, mobile EMP, cyborg commando, mutant hijacker and mobile war factory). Computer houses are bound the same way and leave those structures out of their base plan. A territory with `Bases=no` is never a short game, because each side starts with no building and no MCV and would otherwise lose on the first frame. These rules are saved with a game in progress. They bind the tour's battles only: a campaign mission ignores them, and any other new match starts with MCVs and superweapons allowed.

Deploy generates the battlefield on the tour screen itself, with a progress bar, from the territory's settings and writes `RandMap.Sed`; the player cannot change them. The battle then starts.

Every territory with a set seed has a battlefield preview in the info panel: the generated map in full colour with its numbered start positions, framed as in the skirmish map picker. The tour screen makes missing previews while it is open, one map at a time, starting with the territory being looked at and the contested ones; the footer counts how many are left, and Esc stops them for that visit. Previews are kept in `Cache\Previews` and made again only when the territory's seed or generator settings, or the generator itself, change. The battle is generated from the same settings, so it is the map the preview shows. A territory with `Seed=0` has no preview, since its battlefield is rolled when it is deployed.

## After the match

A win gives the fought territory to the player's side. A loss or surrender gives it to the other side. The loser's territories next to it are then opened as disputed, so the front moves; `FrontSize` under `[Tour]` is the most a continent holds disputed at once. If the front closes while both sides still hold ground, it reopens where they touch. Aborting the match leaves the map unchanged.

Each territory's battle also carries one challenge, `Challenge=<Type>[,<number>]` in its `WDTRULES.INI` section: win within n minutes of the in-game clock (`Blitz`), lose no structure to enemy action (`IronWall`), lose no more than n units (`FewLosses`), destroy n enemy units (`KillCount`), destroy n enemy units for each one lost (`Exchange`), build no aircraft (`GroundWar`), build no base defences (`NoDefences`), build no more than n structures, walls, pavement and upgrades not counted (`Frugal`), harvest n credits (`Tycoon`), or end with n elite units (`Elite`). A type the territory's rules cannot fairly test (one that needs a base where `Bases=no`, or no aircraft where none can be built at its tech level), an unknown type or a missing number means no challenge. The info panel shows the challenge and marks it when met; the battle names it on the message line shortly after it starts. When the battle is decided the challenge is judged from the player's totals as the game keeps them, so a saved and loaded battle is judged the same; only a win meets it, and a match that used cheats is not judged. The score screen says whether it was met. The `[Tour]` record keeps the territories whose challenge was met this cycle as `Challenges` (tour slots, comma separated); a new cycle clears it. The latest battle report says when its challenge was met. A met challenge changes nothing on the front.

A saved tour battle remembers its territory. Loaded later, even in a new session, it returns to the tour screen when it ends and its result moves that territory's front. The result is not counted if the tour has been restarted or the side changed since, or if the territory is no longer contested (for example, the battle was already won from the same save). Loading a save of an ordinary skirmish or a campaign mission during a tour battle leaves the tour.

The tour screen opens again after every battle, on the updated front, until the player presses Main Menu. The previous battlefield is not started again.

A theatre whose front closes keeps its territory owners while battles continue elsewhere.
