---
key: GameClosed
summary: Sound played in the classic network lobby when a listed game reports that it is closed.
see_also: [GameForming, PlayerJoined, PlayerLeft, SystemError]
when_omitted:
  kind: value
  value: none
---

```ini title="rules.ini"
[AudioVisual]
GameClosed=GAMESHUT ; a sound ID registered in SOUND.INI
```

The sound belongs to the game list of the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) and is played without a position. It marks one announcement: a listed game that was open answers that it is closed. The chat panel prints a matching line beside it.

The announcement is made only while the player has not yet been confirmed into a game, so a game closing behind an already-joined player is silent. A game that drops off the list, rather than reporting itself closed, is also silent. A host of this version never reports its game closed: it gives no answers once its match has started, and the list drops the game after five seconds, unless it is the one selected.
