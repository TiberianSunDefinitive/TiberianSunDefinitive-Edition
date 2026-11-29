---
command_id: HoldFire
---

Gives every selected vehicle and infantry unit of the player that is armed and can move, other than an engineer or an aircraft, the hold fire stance. A unit holding fire never picks a target by itself: it does not open fire on enemies that come into range, does not fire on the move and does not return fire when shot. It moves and takes orders as usual. An ordered attack still works, and once it is over the unit holds fire again. When every such unit in the selection already holds fire, the command puts them back on guard.

The stance lasts until [`StopObject`](/commands/stopobject/), [`GuardObject`](/commands/guardobject/) or another stance command replaces it. It is part of the game state, so it is kept in saved games and carried out alike on every machine in a network game. Computer players are unaffected.

It takes Alt+F when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's hold fire button, after aggressive, runs the same command. It is lit when every eligible selected unit holds fire and shows a half-width foot bar when only some do. The owner sees a small white `F` under a unit holding fire.
