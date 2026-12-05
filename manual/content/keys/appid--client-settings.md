---
key: AppId
scope: client-settings
label: Discord application ID
when_omitted:
  kind: value
  value: "1571700625933213778"
---

Read from `[Discord]` in `sun.ini`: the Discord application the status is shown under. An ID other than the built-in one wins over `[CnCNet] DiscordAppId`; otherwise `[CnCNet] DiscordAppId` is used, and with neither the built-in ID. The game writes the ID in use back to both sections.
