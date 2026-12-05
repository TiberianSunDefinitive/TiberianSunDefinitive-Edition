---
key: Status
scope: client-settings
label: Discord status
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Discord]` in `sun.ini`. With it on and the Discord app running, the player's Discord profile shows what they are doing in every part of the game: the menus, a skirmish being set up, a lobby, the World Domination Tour map, or a match with its mode, map or mission and the time since it started. `no` sends nothing. It is mirrored to `[CnCNet] DiscordStatus`, and Discord stays off while either key is off. The Discord status row in the DISCORD group of the Interface page writes both back. A background test run sends nothing whatever it says.
