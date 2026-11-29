---
title: World Domination Tour
summary: "Opens one map of both Firestorm continents, lets the player fight only on the front line, and returns to that map after each match."
category: maps-scenarios
keys: []
related:
  - type: using
    id: project-status
  - type: system
    id: map-visibility
---

The World Domination Tour is a Firestorm front-end mode. It is offered only while the Firestorm addon is installed. On the v2 main menu it is an entry of its own below Campaign; on the old menu it is on the Firestorm main menu. The Westwood Online ladder that once supplied a live cycle is gone. The engine now runs a local cycle on the same continent maps.

## Entering the tour

The Firestorm menu's World Domination Tour button opens the tour screen, one v2 screen that replaces the old side menu, continent list, territory map and map generator dialogs. The Internet button beside it stays disabled. The screen shows one Earth with both continents at once, framed on the North Atlantic, in the style of the campaign mission selection: GDI ground amber, Nod ground red, contested territories hatched green with a reticle each. The list on the right holds the contested territories of both continents; click or press 1 to 9 to select one, click it again or press Enter to deploy. Hovering a button shows its key in the status bar. Main Menu (Esc) leaves the tour. On a display too small for the v2 shell, the old dialogs are still used.

Tour progress is kept per profile in `Profiles\<name>\WDT.INI`, written atomically with a `.bak` of the previous copy. The `[Tour]` section holds one record: `Side` (2 GDI, 3 Nod), `CycleID`, `Previous`, `Continent` (the last continent fought on), `Difficulty` and one `Owners` list of 60 numbers, North America's 30 territories first and Europe's 30 after. A continent not yet fought on is stored as 255 and counts from its opening front line. A new cycle id clears the other continent's saved front.

The first time a profile reads its tour record and has no `WDT.INI`, the legacy `WDTHist.ini`, looked for in the player's own directory and then in the game folder, is imported: the section named after the player's multiplayer handle, else `Player`, becomes the record. Other sections, including the malformed `[[NONAME]` one, are ignored. The legacy file is then renamed `WDTHist.ini.imported` where it was found, so another profile does not import it again. The main-menu tour tiles show the side and the GDI, Nod and contested counts over all 60 territories; they name no continent.

## The continent

There is no continent choice. All 60 territories belong to one tour with one side, chosen the first time the screen opens (or after a new tour) and kept for the whole cycle. Contested territories on either continent can be picked at any time, and each continent keeps its own front. The header counts GDI, Nod and contested territories over all 60; the info panel adds each continent's share. The tour is won when no contested territory is left on either continent. The screen then names the side holding most ground, or says the world is divided when both hold as much, and offers New Tour, which asks for a second press to confirm, raises the cycle id, clears every owner and asks for a side again. The AI difficulty cycler (Easy, Normal, Hard, default Normal) is saved in the record as `Difficulty` and applies to the tour's bots.

GDI starts on one side of the map, Nod on the other, and the band between them is disputed. Only a disputed territory can be fought. Each territory carries its own starting units, credits, tech level, player count, and generator settings.

Those settings come from `WDTRULES.INI` beside the game when it covers the continent. Each territory there names a rule profile and may override any of the profile's keys; it also gives the territory's generator seed, its neighbours and the side it starts on. With `LockMap=yes` under `[Tour]` the seed and settings, including the ion storm box, cannot be changed in the map preview, so a territory is always the same battlefield. When the file is missing or does not list every territory of the continent, rules compiled into the game are used and the front runs through the territory list in order.

The screen reads the territory outlines and reticles from `Shell\WDTMAP_V2.TXT` (written by `modernization/tools/wdt/extract_wdt_map.py`) and the Earth from `Shell\EARTHMAP.PNG` and `Shell\EARTHVEC.BIN`. The outlines are Westwood's territories cut to the land of `EARTHMAP.PNG`: coasts follow its coastline, sea crossings between territories are open water, and islands under about 1,500 km² are dropped. The Black Sea territory keeps the water it covers. When the geometry file or the Earth art is missing, the screen shows the territory list and info panel without the map.

## Starting the battle

The battle is a local skirmish against computer players. It does not use Westwood Online or another human. The local player sits the chosen side. A two-player fight is one enemy bot. A four-player fight is two against two: one allied bot and two enemy bots. Alliances cannot be changed. The generated map has start positions for that player count, and the preview shows 1 on 1 or 2 on 2 to match.

Houses use the campaign's side colours, not the player's skirmish colour: GDI is gold and Nod is dark red, for the player and every computer. In a two against two fight the second house on a side takes a lighter shade of the same colour (light gold for GDI, red for Nod) so allied units can be told apart. Radar dots, the sidebar accents and the score screen follow the house colour.

The territory's rules replace whatever the last skirmish used. The battle is played on the Definitive ruleset in the standard game mode, with shroud and weather on, capture the flag and ghosts off, the balanced AI style and the player's own game speed; multi-engineer follows the territory. The map gets the generator's default tech structures (on, up to 4), so a territory with a set map always generates the same battlefield. The battle's scenario name is the territory's name, which saves and the score screen show. `AllowMCV=no` stops every house, computers included, from building an MCV. `Superweapons=no` stops every house from gaining a superweapon power, including from an ICBM crate, and from building any structure that grants one: the Firestorm generator, EMP cannon, Temple of Nod, missile silo and the upgrade-centre superweapon upgrades. Types that need one of those as a prerequisite go with them (for example the Firestorm wall, waste refinery, mobile EMP, cyborg commando, mutant hijacker and mobile war factory). Computer houses are bound the same way and leave those structures out of their base plan. A territory with `Bases=no` is never a short game, because each side starts with no building and no MCV and would otherwise lose on the first frame. These rules are saved with a game in progress. They bind the tour's battles only: a campaign mission ignores them, and any other new match starts with MCVs and superweapons allowed.

Deploy generates the battlefield on the tour screen itself, with a progress bar, from the territory's settings and writes `RandMap.Sed`; the player cannot change them. The battle then starts.

Every territory with a set seed has a battlefield preview in the info panel: the generated map in full colour with its numbered start positions, framed as in the skirmish map picker. The tour screen makes missing previews while it is open, one map at a time, starting with the territory being looked at and the contested ones; the footer counts how many are left, and Esc stops them for that visit. Previews are kept in `Cache\Previews` and made again only when the territory's seed or generator settings, or the generator itself, change. The battle is generated from the same settings, so it is the map the preview shows. A territory with `Seed=0` has no preview, since its battlefield is rolled when it is deployed.

## After the match

A win gives the fought territory to the player's side. A loss or surrender gives it to the other side. The loser's territories next to it are then opened as disputed, so the front moves; `FrontSize` under `[Tour]` is the most a continent holds disputed at once. If the front closes while both sides still hold ground, it reopens where they touch. Aborting the match leaves the map unchanged.

A saved tour battle remembers its territory. Loaded later, even in a new session, it returns to the tour screen when it ends and its result moves that territory's front. The result is not counted if the tour has been restarted or the side changed since, or if the territory is no longer contested (for example, the battle was already won from the same save). Loading a save of an ordinary skirmish or a campaign mission during a tour battle leaves the tour.

The tour screen opens again after every battle, on the updated front, until the player presses Main Menu. The previous battlefield is not started again.

A continent whose front closes while the other still has contested ground stays as it is. See the tour-won rule above.
