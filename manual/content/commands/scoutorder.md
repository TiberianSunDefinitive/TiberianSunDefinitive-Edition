---
command_id: ScoutOrder
---

Sends every selected infantry unit, vehicle and aircraft of the player that can move exploring by itself. Harvesters, weed eaters, MCVs and units inside a transport or structure are left out. Each scout is sent move orders one leg at a time: first toward the nearest ground the player has not uncovered, with scouts started together taking different ground; then, with fog of war on, toward the ground the player has not seen for longest; otherwise round the start positions, the far corners and the middle of the map. An aircraft stops at the edge of the shroud, because it cannot be sent into it.

The legs are ordinary move orders chosen on the ordering player's machine from that player's own view, so other players see only moves. A scout that makes no headway toward its goal for ten game seconds leaves that ground alone for two game minutes and takes other ground. Any other order to a scout ends its scouting, as do its death, its capture and entering a transport. When every eligible unit in the selection already scouts, the command stops them instead. Scouting is not kept in a saved game: after a load a unit finishes the leg it was on and stops. The command is also refused in the campaign on a map shown whole without fog of war.

It takes Alt+S when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's scout button runs the same command. It is lit when every eligible selected unit scouts and shows a half-width foot bar when only some do.
