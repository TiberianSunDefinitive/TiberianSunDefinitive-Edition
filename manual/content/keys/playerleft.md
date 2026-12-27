---
key: PlayerLeft
summary: Sound played in the classic network lobby when a player drops out of the game being set up.
see_also: [PlayerJoined, GameForming, GameClosed, OptionsChanged]
when_omitted:
  kind: value
  value: none
---

```ini title="rules.ini"
[AudioVisual]
PlayerLeft=PLYRLEFT ; a sound ID registered in SOUND.INI
```

The sound belongs to the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) and is played without a position. The host hears it when a player in the game signs off, and a guest hears it when the host's list no longer names a player the guest's list still had. It plays once for each player removed. The host hears nothing when it kicks a player, and a player who leaves the chat list is silent for everybody.
