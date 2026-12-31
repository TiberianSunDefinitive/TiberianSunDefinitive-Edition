---
format_id: keyboard-ini
title: KEYBOARD.INI
summary: Maps registered command names to integer keyboard identifiers.
kind: file
filenames:
  - KEYBOARD.INI
source_files:
  - code/init.cpp
  - code/keyboard.h
  - code/options.cpp
  - code/shellkeys.cpp
---

`[Hotkey]` keys are the exact registered command names. Each value is an integer keyboard identifier: the key's Windows virtual-key code, plus 256 for Shift, 512 for Control and 1024 for Alt.

```ini title="KEYBOARD.INI"
[Hotkey]
SelectView=577      ; A with Control
ToggleRepair=338    ; R with Shift
ScatterObject=88    ; X
```

After the file loads, OpenTS clears the current hotkey table, tracks any registered command explicitly written as `0` so it stays unbound, and adds entries whose command name is registered and whose keyboard identifier is not zero. Unknown command names are ignored, and a name has to match the registered spelling exactly, including its case.

The table is cleared only once the file has been read, so a file that is missing or that cannot be parsed leaves the bindings already in force rather than emptying them. OpenTS looks the file up through the ordinary file layer, so a loose `KEYBOARD.INI` in the game directory stands in for an archived one. The keyboard dialog writes every registered command back to the loose `KEYBOARD.INI` (writing `0` for unbound commands, alongside `[Modifiers]` settings in `SUN.INI`), and its reset control deletes the file and rebuilds the defaults.

`[Hotkey]` also accepts the four modifier entries `ForceMove`, `ForceAttack`, `Select`, and `QueueMove` (case-insensitive). Each valid non-zero integer identifier populates both key slots for that action; omitted entries keep the values loaded from `SUN.INI` `[Modifiers]` or the defaults (`Alt`, `Ctrl`, `Shift`, and `Q`). Invalid values (zero, negative, greater than `65535`, or modifier-only codes without a base key) leave the prior valid binding intact. Both keyboard configuration screens write all four modifier entries into `[Hotkey]` on save and reset modifier keys before calling `Init_Hotkeys`.

A command that carries a forced binding is bound again once the file has been processed, taking that key back from whatever the file gave it. The file's own binding for that command is left alone, so it can end up answering to two keys. Plain `Delete` and `Escape` are forced in this way, so the Hotkeys page, which shows the bindings on a drawn keyboard, refuses them for any other command.

Built-in defaults — such as [`ChatToAll`](/commands/chattoall/) (`Enter`), [`ChatToAllies`](/commands/chattoallies/) (`Backspace`), [`ToggleScoreboard`](/commands/togglescoreboard/) (`Tab`), [`SidebarTab1`](/commands/sidebartab1/)–[`SidebarTab4`](/commands/sidebartab4/) (`Q`, `W`, `E`, `R`), [`WaypointMode`](/commands/waypointmode/) (`Z`), selection actions (`I`, `Y`, `U`, `P`, `O`), superweapon slots (`Shift+F1`–`F4`), [`QuickSave`](/commands/quicksave/) (`F2`), [`QuickLoad`](/commands/quickload/) (`F4`), and taunts (`F5`–`F10`, `F12`) — are filled in only when neither the command (including explicit `0` entries) nor the default key was claimed in the file. A file that binds a command to another key, unbinds it with `0`, or gives its default key to another command is left as written.

:::caution[Two commands on one key are both kept]
Nothing rejects an entry for a key that is already bound. Both entries are added to the table, and the key runs one of the two commands without regard to the order they appear in the file.
:::
