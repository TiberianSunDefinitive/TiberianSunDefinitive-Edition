---
key: SidebarCameoText
summary: Draws each sidebar cameo's object name across the bottom of the cameo.
see_also: ["system:sidebar"]
when_omitted:
  kind: value
  value: "yes"
---

The caption carries the name alone, in capitals, on one line and in one letter size for every card. A name wider than the card is shortened: the names of the game's own types have fixed short forms, and any other name has its common words abbreviated and is cut with dots only if that is not enough. Both forms follow the type's `Name=`, so a type renamed by a map or a mod shows its new name. The tooltip always gives the full name and the price.

On displays with fewer than 700 lines, which keep the original sidebar, the caption is wrapped at spaces and hyphens onto at most two lines.

The in-game options dialog carries the same switch and writes the choice back to `sun.ini`.
