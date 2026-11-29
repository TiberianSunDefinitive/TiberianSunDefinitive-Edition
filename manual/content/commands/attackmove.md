---
command_id: AttackMove
---

Puts the next left click on the battlefield in attack-move mode. A click on open ground gives every selected vehicle and infantry unit of the player that has a damaging weapon and can move, other than an engineer, a harvester or an aircraft, a patrol order to its share of the ground around the clicked cell. A patrolling object leaves its route for an enemy object within its threat range, structures included, fights it, and then resumes the route; with `[General] PatrolGuardsOnArrival=yes` it then guards where it stops. The other selected objects, medics among them, get the order a plain click there gives. A click on an enemy object is an ordinary attack order, and a click on one of the player's own objects selects it. Either click ends the mode, as do a right click and Escape. The mode also ends when the selection empties.

It takes Alt+A when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's attack-move button runs the same command and stays lit while the mode is up. A force-move key held from the chord does not turn the click into a forced move.
