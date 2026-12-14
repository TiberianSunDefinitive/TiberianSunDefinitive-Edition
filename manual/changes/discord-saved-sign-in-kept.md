---
title: Keep the Discord sign-in between game starts
category: fix
release: 26.12.13
targets:
- type: system
  id: v2-shell
  effect: changed
---

The Discord bridge refreshed the saved sign-in at every start once the access token had less than 12 hours left, and could delete `Discord/Profiles/discord_auth.ini` when Discord refused the refresh with `invalid_client`, so the account had to be connected again in Options. The bridge now uses a saved access token that is still valid as it is, refreshes only an expired one (or when Discord says it is about to expire), keeps the saved tokens on any refusal other than `invalid_grant`, and stays signed in with the old access token if a refresh fails while it is still valid. Clicking CONNECT DISCORD while the saved session is still being restored no longer starts a new sign-in. The log line `DiscordSDK [info]: Saved Discord session: access valid (N h left), refresh present` shows what was found at start-up. A sign-in now holds until its access token expires (about seven days); while Discord refuses every refresh with `invalid_client`, the account has to be connected again after that.
