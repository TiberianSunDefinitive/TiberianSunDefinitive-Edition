---
title: Bring back the XWIS lobby beside CnCNet
category: feature
release: 26.11.17
targets:
- type: system
  id: xwis-lobby
  effect: added
---

The multiplayer menu has a second online entry, Online XWIS, next to Online CnCNet. It opens a
sign-in screen (nickname, password, remember me), a Create account step, and, once signed in,
a lobby with lobbies, open games, chat and a game room. A started game is handed to the same
spawner that CnCNet and local network matches use.

Nothing connects until `[XWIS] ChatHost=` and `ChatPort=` are set in `sun.ini`: the game
names no server. Passwords are never written to `sun.ini` or logged. Remember me stores the
password sealed with the Windows per-user data protection API in the current user's
registry hive, and Forget saved clears it.

Several steps of the service's protocol are not confirmed and are marked unfinished; the
page lists them. Options, Online has two rows for XWIS: Remember XWIS sign-in and Use
unfinished XWIS steps (off by default).
