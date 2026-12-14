---
title: Tour battlefields always place their starts, and snow maps keep their ice
category: fix
release: 26.12.14
targets:
- type: system
  id: map-generation
  effect: changed
---

A World Domination Tour territory whose battlefield cannot place a start for
every side is no longer offered as ready: the tour screen says the battlefield
could not be built. Should a territory's fixed seed fail the generator's start
check, the next seeds derived from it are tried in a fixed order, so the
territory stays playable and its preview, its battle and every player's
machine get the same map. The older map generator dialog (small displays and
network lobbies) reports a map whose starts do not all fit and does not offer
it to the lobby, and the lobby's entry for a generated map now carries the
identity of the map last built, not of the first. On Tundra maps the choice
between the three ice tile patterns now follows the map's seed, so the preview
shows the same ice as the played map and every machine in a network game
builds the same tiles. Tundra maps from existing seeds look different from
before.
