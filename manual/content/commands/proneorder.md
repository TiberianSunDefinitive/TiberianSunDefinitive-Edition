---
command_id: ProneOrder
---

Makes the player's selected infantry lie down and stay down. Civilians that panic, cyborgs, jumpjet infantry, types that do not crawl (`Crawls=no`) and types without lying-down art are left out. If any eligible soldier in the selection is not holding, all of them hold; when every eligible soldier already holds, the command releases them.

A holding soldier lies down at once, or as soon as its current animation allows, and does not stand up by itself: it crawls when ordered to move, fires from the ground and takes each warhead's prone damage share, using the game's existing prone rules. Move, attack and other orders leave the hold in place. Entering a transport or a structure ends it, and the soldier stands up when it comes out. A released soldier stands up unless it is still frightened, in which case it gets up once its fear passes. The hold is part of the game state, so it is kept in saved games and carried out alike on every machine in a network game.

It takes Alt+P when [`KEYBOARD.INI`](/formats/keyboard-ini/) binds neither the command nor the key. The command bar's prone button runs the same command. It is lit when every eligible selected soldier holds and shows a half-width foot bar when only some do.
