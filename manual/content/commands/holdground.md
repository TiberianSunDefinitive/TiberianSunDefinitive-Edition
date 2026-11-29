---
command_id: HoldGround
---

Gives every selected vehicle and infantry unit of the player that is armed and can move, other than an engineer or an aircraft, the hold ground stance, and stops it where it stands. A unit holding ground fires at enemies inside its weapon range and never moves to chase: it drops a target that leaves that range, and answers fire only from a shooter already in range. It does not step aside when hit. A move or attack order the player gives still carries it there, and it holds ground again at the new spot; an ordered attack chases as usual. When every such unit in the selection already holds ground, the command puts them back on guard.

The stance lasts until [`StopObject`](/commands/stopobject/), [`GuardObject`](/commands/guardobject/) or another stance command replaces it. It is part of the game state, so it is kept in saved games and carried out alike on every machine in a network game. Under the original rules and for computer players the command is not offered.

It takes Alt+H when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's hold ground button runs the same command. It is lit when every eligible selected unit holds ground and shows a half-width foot bar when only some do. The owner sees a small yellow `H` under a unit holding ground. The older `[Sticky]` mission, which scripted teams still use, shows the same mark.
