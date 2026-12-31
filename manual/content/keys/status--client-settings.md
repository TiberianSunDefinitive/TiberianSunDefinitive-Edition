---
key: Status
scope: client-settings
label: Discord status
when_omitted:
  kind: value
  value: "yes"
---

With `[Discord] Status=yes` in `SUN.INI` and the Discord app running, your Discord profile shows when you are in the menus, setting up a skirmish, in a lobby or on the World Domination Tour map. In a match it shows the mode, map or mission and elapsed time. Background tests send nothing.

**Discord status** under **Options > Online** writes both this setting and `[CnCNet] DiscordStatus`. Turning either off disables status updates and Discord invitations to both CnCNet and Private Play.
