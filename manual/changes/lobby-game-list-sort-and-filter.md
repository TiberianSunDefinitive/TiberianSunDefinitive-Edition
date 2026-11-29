---
title: Sort and filter the open games in the CnCNet and local network lobbies
category: feature
release: 0.2.0
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The list of open games has column headings: name, host, map, players and, on CnCNet, the ping to the game's relay. Clicking a heading sorts by it, clicking again turns the order round, and a third click goes back to the default: games that can be joined first, the fullest at the top.

Above the headings are a search box, which matches a game's name, host or map, and filters that leave out games with a password, full games, locked or saved games, games on another version, and games with no friend in them. Where other games' rooms are listed, the list can be narrowed to one game. The lobby shows how many of the open games are on show, and offers to clear the filters when they hide everything.

The list scrolls with the mouse wheel. The sort and the filters are kept under `[CnCNet]` in `SUN.INI`; the search text is not. Tab moves the keyboard between the chat line and the search box, and Escape or Enter leaves the search box.

In the skirmish map list, Firestorm's multiplayer maps are now tagged and filtered as FS. They are recognised by the game's own map packets rather than by the archive that holds them, which is shared with Tiberian Sun's maps.
