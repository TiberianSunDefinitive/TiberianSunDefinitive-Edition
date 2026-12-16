---
title: Skirmish setup has one tab for maps and one for random maps
category: feature
release: 26.12.17
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

Two tabs stand above the map list in the skirmish setup: Maps and Random map. They replace the Random map row at the top of the list and the GEN filter.

Maps lists the finished maps, with the filters for where a map comes from and how many players it seats.

Random map shows what the generator is set to (environment, size, players and seed), two buttons and the random maps you have saved, each with the cross that deletes it. Settings opens the generator's window, which works as before. New map builds another map at once, with the same settings and a new seed. The progress shows in the tab and in the picture. If a map cannot be built the tab says why, and the picture says that it still shows the map before it.

Opening Random map selects the random map you built or picked last. If there is none yet, nothing is built by itself and Play waits for a map. Going back to Maps selects the map you last chose there. A setup left with a random map opens on Random map with that map, also after the game was restarted; until now it opened with the first map of the list.

A map that the game mode does not take is never selected on either tab. In Horde Defence, which is played on its own maps, Random map offers nothing to build and says so. In Duel, New map refuses settings for more than four players, and closing the generator on a larger map selects nothing.

The left and right arrow keys switch the tabs. On Random map the up and down keys move over Settings, New map and the saved maps, Enter or Space uses the marked one and Delete asks whether to delete a saved map. With nothing marked, Enter starts the match as before. The mouse wheel over a tab switches too.

The CnCNet and LAN lobbies do not offer the generator and keep their map lists.
