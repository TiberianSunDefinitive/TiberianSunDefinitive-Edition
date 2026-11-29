---
command_id: AggressiveStance
---

Gives every selected vehicle and infantry unit of the player that is armed and can move, other than an engineer or an aircraft, the aggressive stance. An aggressive unit that is guarding attacks any enemy unit or structure it can see, out to its sight range, and walks out to engage it. That includes structures that cannot shoot back, which units on guard leave alone. When several are in sight it picks vehicles, aircraft and armed structures first, then infantry, then other structures, and within each group the target it would choose on guard. A target its weapon cannot hurt comes last. It chases no further than its sight range plus four cells from where it stood; it then walks back to that post, and also returns there once nothing is left in sight. When every such unit in the selection is already aggressive, the command puts them back on guard.

The stance lasts through move and attack orders, so the unit hunts from wherever it next stops to guard, until [`StopObject`](/commands/stopobject/), [`GuardObject`](/commands/guardobject/) or another stance command replaces it. It is part of the game state, so it is kept in saved games and carried out alike on every machine in a network game. Computer players are unaffected.

It takes Alt+G when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's aggressive button, after hold ground, runs the same command. It is lit when every eligible selected unit is aggressive and shows a half-width foot bar when only some are. The owner sees a small red `A` under an aggressive unit.
