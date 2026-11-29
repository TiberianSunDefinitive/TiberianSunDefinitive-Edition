---
title: One World Domination Tour screen for both continents
category: feature
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

The tour opens one v2 screen with North America and Europe on the same Earth map. The side is
chosen once per tour, contested territories on either continent can be picked at any time, the
battlefield is generated on the screen, and the screen returns after each battle. `Difficulty` in
`WDT.INI` sets the bots' difficulty.

Selecting a territory (list row, marker, number or arrow keys) eases the map camera about 1.4 times closer, centred between the territory and its continent, over one second. The zoom is reduced when it would push every contested territory of the other continent off the map. `O` or `Home` eases back to the view of both continents.

The side prompt shows on the first entry with a new tour or a record imported from `WDTHist.ini`, pre-selecting the imported side, and the choice must be confirmed once (click a card, `G`, `N`, or Enter on the pre-selected side). Picking the other side there starts a new tour after a second press. `SideConfirmed` in `WDT.INI` `[Tour]` records it. The header always shows the side, and a Change Side button (`C`) beside New Tour starts a new tour after a second press.
