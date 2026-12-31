---
key: StayConnected
scope: client-settings
label: Stay connected outside the lobby
when_omitted:
  kind: value
  value: "1"
---

With `StayConnected=1` under `[CnCNet]` in `SUN.INI`, the game keeps the connection when you return to the main menu and shows the number of open games. If `ConnectAutomatically=1`, the main menu also signs in with your active player profile. Other players can see your nickname while you are connected.

Set `StayConnected=0` or turn off **Stay connected outside the lobby** under **Options > Online** to limit the connection to the [CnCNet lobby](/systems/cncnet-lobby/) and its rooms.
