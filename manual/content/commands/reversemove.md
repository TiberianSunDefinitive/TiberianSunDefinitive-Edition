---
command_id: ReverseMove
---

Puts the next left click on the battlefield in reverse mode, under the Definitive rules with `[General] ReverseMove=yes` (their setting); otherwise it plays the refusal sound. A click on open ground sends each selected vehicle of the player that can reverse a reverse order to its share of the ground around the clicked cell. Such a vehicle drives the whole way rear first: one that faces the point turns round on the spot first, then backs up to it at `[General] ReverseSpeed` times its speed (0.75 in the Definitive rules). The other selected objects get the order a plain click there gives.

A vehicle can reverse when it has a weapon that does not heal, moves on the Drive or Mech locomotor of its own, and its type does not set `Reverse=no`. Harvesters, trains, visceroids, unarmed vehicles, the Mobile Repair Vehicle, hover, tunnelling and jumpjet units, infantry and aircraft cannot. A turreted vehicle keeps its turret over the hull while it has no target. A vehicle with a fixed gun that fires on the move keeps firing at targets within `[General] ReverseFireArc` degrees either side of the hull (22.5 in the Definitive rules, never less than its usual arc), picks only targets inside that arc, and drops a target that leaves it.

Any later order ends the reverse order, Stop, Scatter and Deploy included, as do arriving, being picked up, entering a transport or structure, and a path that runs into a tunnel. A vehicle that stops to fight an enemy blocking its path backs on afterwards. Waypoint paths and the queue key do not apply: the order is one leg.

A click on an enemy object is an ordinary attack order, and a click on one of the player's own objects selects it. Either click ends the mode, as do a right click and Escape. The mode also ends when the selection empties or no longer holds a vehicle that can reverse. It takes Alt+D when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's reverse button runs the same command and stays lit while the mode is up.
