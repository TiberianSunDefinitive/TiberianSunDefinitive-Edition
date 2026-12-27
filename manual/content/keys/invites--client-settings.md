---
key: Invites
scope: client-settings
label: Discord invites
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Discord]` in `sun.ini`. With it and `Status` on, a CnCNet or local network room the player hosts shows on their Discord profile with a Join button, the game listens for Discord join events and registers its launch command. `no` keeps the status but sends no party or ticket; the two players of a [Discord match](/using/discord-invites/) still find their room. It is mirrored to `[CnCNet] DiscordInvites`, and invites stay off while either key is off. The Discord invites row in the DISCORD group of the Interface page writes both back.
