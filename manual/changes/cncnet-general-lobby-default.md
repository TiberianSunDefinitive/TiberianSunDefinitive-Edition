---
title: The CnCNet lobby opens in General chat, and a hidden game is no longer kept selected
category: feature
release: 0.2.0
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The chat beside the CnCNet game list opens in CnCNet's General chat (`#cncnet`) the first time, and when a saved channel is no longer one the lobby knows. The game's own Tiberian Sun lobby is one arrow press away, and the lobby shown last is remembered under `ChatLobby` in `[CnCNet]` in `SUN.INI`. The list of open games does not depend on the chat shown.

A game that drops out of the list, whether it closed or a filter now hides it because it filled up, is no longer kept selected, so JOIN cannot act on a game that is not on screen. A ping sort saved from CnCNet no longer orders the local network list, which has no ping column.

CnCNet has clan ladders on its ranked site, but the lobby protocol carries no clan field, so the lobby shows no clan tags.
