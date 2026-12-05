---
key: DiscordAppId
scope: client-settings
label: Discord application ID (CnCNet copy)
when_omitted:
  kind: value
  value: "1571700625933213778"
---

Read from `[CnCNet]` in `sun.ini`, the copy of `[Discord] AppId` that the CnCNet client and earlier builds use. It is used when `[Discord] AppId` is absent or names the built-in ID. The game writes the ID in use back to both sections.
