---
title: XWIS lobby
summary: "The sign-in, account, lobby and game steps of the XWIS online service, the keys that point the game at a server, and which steps of the service are not yet confirmed."
category: multiplayer-networking
keys: []
related:
  - type: system
    id: chat
  - type: system
    id: leaving-a-match
---

XWIS is a service compatible with Westwood Online: IRC-style lines for chat and lobbies, nickname accounts, and game channels whose players' addresses are handed to the game at the start. The original Westwood Online client talked to it through `wolapi.dll`, which is gone from this build. The multiplayer page of the main menu offers Online XWIS beside Online CnCNet; the two do not share a connection or a name.

## Setting up

The game names no server. Nothing connects, and Sign In stays disabled, until `sun.ini` has these keys in `[XWIS]`:

| Key | Meaning |
| --- | --- |
| `ChatHost=` | Host name or IPv4 address of the lobby server. |
| `ChatPort=` | Its port. |
| `RegisterUrl=` | The `http` or `https` page the Create account step opens. Empty by default. |
| `ServerListHost=`, `ServerListPort=` | Reserved. The server list request is not built. |
| `RememberSignIn=` | `1` keeps the sign-in. Default `0`. Set from the sign-in screen or Options, Online. |
| `AllowUnfinishedSteps=` | `1` sends the stand-in lines for game options and game start. Default `0`. |

The nickname and password are never stored in `sun.ini`.

## Signing in

The screen asks for a nickname (up to 9 characters) and a password (up to 8), the limits of the Westwood Online dialog. Remember me keeps the password sealed with the Windows data protection API for the current Windows user, under `HKEY_CURRENT_USER\Software\OpenTS\XWIS\Logins`; up to 32 nicknames are kept, and the Saved sign-ins row cycles through them. Forget saved removes all of them. A saved password is opened only when Sign In is pressed. The password field shows asterisks, and the game wipes its copies once the line that carries it has been sent. The debug log records the result of a sign-in, never the nickname or the password.

Plain messages cover an unset or unreachable server, a name that does not resolve, a timeout, a dropped connection, a nickname already in use, a wrong password, an unknown nickname, a ban, and a refusal the game has no message for. A wrong password also forgets the saved one.

## Creating an account

The original client could register a nickname inside the game. The messages it used are not known for XWIS, so the Create account step explains how an account is made and opens the page named by `RegisterUrl=` in the browser when the button is pressed. The button that would register in the game is shown disabled.

## Lobby and games

After signing in the game lists the lobbies and open games, joins the first lobby with room, and shows chat and the people present. Host Game opens a channel with a player limit and an optional password. Join asks for the game password. `/me` sends an action. Start, for the host with two or more players, asks the service to start the game; the reply carries every player's address, and the game writes the same launch files as a CnCNet match and starts a fresh copy, played directly between the machines on UDP port 1234.

## Not confirmed

Only plain IRC line syntax and the old client's own data are taken as known. These are not confirmed against the service, and the game marks them:

- The sign-in lines (`PASS`, `NICK`, `USER`, welcome `001`) are standard IRC and unconfirmed.
- The password is sent as typed. The old client changed a freshly typed password before sending it; the change is unknown.
- The serial number and game version the old client sent are not sent. Serial and version refusals, and disabled accounts, cannot be told apart from any other refusal.
- The server list service is not asked; set `ChatHost=` directly.
- Which channels are games, how a game's options travel (`GAMEOPTIONS`) and how a game starts (`GAMESTART`) are stand-ins and are sent only with `AllowUnfinishedSteps=1`. Starting a game needs them.
- Ladder and results are not built.
