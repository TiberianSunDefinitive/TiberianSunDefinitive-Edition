---
title: Team credits
summary: "Lets allies spend from one pool of credits, or give credits to each other."
category: multiplayer-networking
keys: []
related:
  - type: system
    id: friendly-fire
  - type: system
    id: v2-hud
  - type: format
    id: spawn-ini
  - type: format
    id: save-games
---

Skirmish and multiplayer matches have two ways to move credits inside a team. With the lobby row "Shared credits" on, allies spend from one pool. With it off, which is the default, any player can give credits to an ally. A campaign mission has neither.

## Who counts as a teammate

Two houses are a team while each is allied with the other. A one-sided alliance shares nothing. Neutral houses and observers are left out. Computer players count like people: they spend from the pool, pay into it and can be given credits.

## Shared credits

- The credits readout and everything that asks what a house can afford use the whole team's cash and stored Tiberium.
- A purchase is paid from the buyer's own credits first, cash before Tiberium, then from the allies' in the order of their houses.
- Every house still holds what it earned. Income, refunds and crates go to the house that made them, and harvested Tiberium needs room in that house's own silos.
- When an alliance ends, each side keeps what it holds at that moment.
- A beaten ally's remaining credits stay in the pool.
- A spy steals a share of what the owner of the building holds, not of the pool.
- The credits spent in the score belong to the house that bought.

The row is in the skirmish setup and in the LAN and CnCNet rooms. It is part of the identity machines compare when a match starts. `spawn.ini` carries it as `SharedCredits=` in `[Settings]`, and saves carry it from save format 0x000251; an older save loads with it off. An XWIS room and a World Domination battle always play with it off. A game mode can fix the row with `Force.SharedCredits=` in its section of `MODES.INI`.

## Giving credits

The "Give credits" button on the command bar, or the `GiveCredits` command (Ctrl+G where that key is free), opens an arch with 500, 1,000, 2,500, 5,000, 10,000, Half and All. Hold, point at a sum and let go, or click the button and then a sum. The keys 1 to 7 pick them in that order. Sums the player cannot afford are grey.

The gift goes to the owner of the selected object when that is an ally, else to the ally of the last gift, else to the first ally. With more than one ally, the button NEXT ALLY in the arch changes whom it goes to. The middle of the arch shows the ally's color and name, and for a computer ally its level and playing style.

A gift is an order like any other, so every machine carries it out on the same frame. It is checked again on that frame: it is dropped when the alliance has ended or the receiver is beaten, and a player who holds less by then gives what is left. Giver and receiver each see a message with the sum. A gift counts as neither spent nor harvested credits. With "Shared credits" on there is nothing to give, and the button is grey.
