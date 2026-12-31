---
title: Observers and coach mode
summary: "How to watch a match, compare players and follow battles, and what defeated players can see in coach mode."
category: multiplayer-networking
keys:
  - MultiplayPassive
  - ShroudGrow
  - ShroudRate
  - FogRate
  - CreditTicks
related:
  - type: format
    id: spawn-ini
  - type: format
    id: save-games
  - type: system
    id: map-visibility
  - type: system
    id: cloaking
  - type: system
    id: multiplayer-score-screen
  - type: system
    id: sidebar
  - type: system
    id: veterancy
  - type: system
    id: power
  - type: system
    id: ion-storms
---

An observer is a seat that watches a skirmish or network game from its first frame. The skirmish setup and the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) offer Observer after the sides, and a client marks the seat in [the launch file](/formats/spawn-ini/#who-is-playing). A CnCNet or local network room seats none. The sidebar art and the EVA voice follow the country the client wrote for the seat, which the CnCNet client picks at random; in the skirmish setup and the classic network lobby they follow the side chosen last there. The house starts defeated, is given no start position, construction vehicle or units, and holds no alliances: its own alliance entries and any naming it are ignored, and nobody can ally with it during play. Its view opens on the start position of a random playing house, or on the middle of the map when no house plays.

Starting defeated is what keeps the house out of the contest. It is never tested for defeat, never counted among the houses or people still alive, never asked whether everyone left is allied, and cannot surrender or change an alliance. It is also left out of three places a defeated player still appears in: the [score screen](/systems/multiplayer-score-screen/), the radar pane's name and kill list, and the statistics report. The house survives a [saved game](/formats/save-games/) as an observer, and a launch file that resumes the save must still mark the seat as watching.

## The whole map

An observer is given the whole map, and so is a defeated player outside [coach mode](#coach-mode). The engine keeps one flag for that state, so both are shown the same match:

| Subject | What is shown |
| --- | --- |
| Shroud and fog | Every cell is revealed and unfogged, the stand-ins fogged structures leave behind are discarded, and neither [regrowth pass](/systems/map-visibility/#losing-ground-again) runs again |
| Radar | The pane stays up whatever the [power](/systems/power/#radar) and [ion storm](/systems/ion-storms/#radar) tests say, and shows what the map shows |
| Hidden objects | A cloaked, submerged or subterranean object is drawn shadowy and plotted on the radar as its owner sees it, may be clicked and read, and never raises a [detection](/systems/cloaking/#on-the-radar) event or line |
| Decorations | Condition pips, cargo pips, [rank insignia](/systems/veterancy/#rank-display), the healer's cross, a structure's power figures and the true name in a tooltip are drawn for every house, and a selected factory shows the cameo of what it is building |
| Disguises | Kept, as from every player but the owner |
| Chat | Messages to everyone only, and for an observer to the other observers as well; a private or team message to a player is refused ([in-game chat](/systems/chat/)) |

A player given the whole map owns nothing, so every click is a look rather than an order. Of the orders an observer's machine sends, only leaving, saving, the game speed and the network timings count; the Connection slider of the classic options dialog has no effect.

## What an observer hears

EVA speaks most lines to the house they belong to: money, silos, power, a lost unit or structure, a harvester or base under attack, a superweapon, the sidebar, and the house's own defeat or victory. An observer owns nothing and is never given a verdict, so it hears none of them, and its end-of-match banner and score screen name the winners ("Player wins", "Player and Bob win" or "Draw") instead of a victory or defeat. A line spoken to everyone still reaches it: another player's defeat, a missile launch, an approaching ion storm, and anything a scenario scripts. The observer sees scripted radar alerts and separate [battle markers](#read-battle-reports). The text messages announcing a defeat or a departure appear as they do for every player.

## The sidebar and the credit readout

The classic [sidebar](/systems/sidebar/) leaves both strips empty. Its credit readout shows elapsed time in real seconds while the match is running, as `Time:MM:SS` and from the first hour `Time:HH:MM:SS`. It plays no [`CreditTicks`](/keys/creditticks/) sound.

On displays at least 700 pixels tall, the v2 sidebar gives observers and defeated players with the whole map a read-only roster. Players in [coach mode](#coach-mode) keep their ordinary sidebar. Watching a house leaves the map revealed and gives the observer no control over that house.

Choose army value, spendable credits, income per minute or harvester count above the roster to compare all houses. Click a row to watch one house's economy, power and production, or double-click to center its base. The eye in the house switcher returns to the roster. A computer's details show its difficulty and actual play style, even when set to Random. Click a structure, vehicle, aircraft or soldier on the map to inspect it and watch its owner. Click open ground to clear the watch.

### Watch and move the camera

| Key | Action |
| --- | --- |
| `1`–`9`, `Shift+1`–`Shift+7` | Watch roster entries 1–9 and 10–16 respectively. Press the same number again to center the base. |
| `[`, `]` | Watch the previous or next surviving house. |
| `B` | Center the watched house's construction yard. If none remains, look for a construction vehicle, then another structure. |
| `F` | Start or stop following the inspected vehicle, aircraft or soldier. Pan or zoom to stop following. |
| `Space` | Jump to the highest-priority fight in the current activity filter from the last 30 game seconds. |
| `Backspace` | Return to the view before the last jump or follow. With no position to restore, the usual key binding applies. |
| `0`, `Escape` | Return to the roster from a watched house or comparison. |

### Compare players

With at least two houses on the roster, press `C` to open or close a comparison. Click either heading to cycle through players on that side, or right-click to go back. The two choices stay pinned while you inspect objects on the battlefield.

Press `T` to switch between players and teams. Team comparisons require at least two sides and at least one mutual alliance. Every pair of teammates must be mutual allies and the teams cannot overlap. The comparison counts each player's own funds once, even when allies share credits.

| Tab | What it shows |
| --- | --- |
| Overview (`O`) | Army value over the last game minute, combat unit count, credits, income, spending, harvesters, power and human command rate. |
| Army (`A`) | Combat forces by type, most numerous first. Army value totals the replacement costs of infantry, vehicles and aircraft on the field with a primary weapon, excluding harvesters. |
| Build (`P`) | Current order and progress for each queue (`Q`), followed by pending orders. Consecutive copies share a count. In team view, `P` identifies the player. |

On Overview, `KILLS (CR)` totals the replacement cost of enemy forces and structures the player destroyed. `LOSSES (CR)` totals the cost of the player's own losses. Both count only fights with an identified attacker and defender since you started observing, even after the reports leave the activity list.

Income and spending use up to the last game minute of samples and appear after five game seconds. `CMD APM` counts human commands per game minute over the match. A group order counts once. Team view adds the human command rates and replaces net power with the number of players on low power.

### Read battle reports

Activity keeps the latest 100 events. Click the heading to switch between All and Watched, or between All and Pinned during a comparison. A fight appears for either participant. Hover over a fight to see the losses on each side. Click a report to center its last location. Older and Newer browse the history while the match continues. Live returns to the newest entry.

Hits between the same two houses form one fight when each new hit falls within six cells and five game seconds of the previous one. Return fire adds to the same report. For example, `P1 vs P2  800 / 2400 CR LOST` shows 800 credits in losses for P1 and 2,400 for P2, at replacement cost.

A hit on a harvester marks a raid. A hit on a structure marks a base assault and takes precedence over a raid. The camera shortcut favors ongoing fights, costly losses and attacks on key targets.

Radar marks up to four fights matching the activity filter. An amber diamond marks the highest-priority fight, and white diamonds mark the others. Each marker disappears five game seconds after the last hit.

## Coach mode

`CoachMode=yes` in the launch file's `[Settings]` decides what a defeated player keeps. The CnCNet client writes it whenever two or more teams each hold two or more people; it is not a lobby option.

Without coach mode a defeated player is given the whole map, as an observer is, and can only message everyone. With it the player keeps what their allies see: the map stays as it was at defeat, fog stays drawn, the regrowth passes keep running, the radar follows its ordinary tests, hidden objects and decorations stay hidden, and private and team messages stay open, so the player can keep talking to their allies. Either way the player stays in the score screen, the name list and the statistics report.

## When the match ends

A match with at least one person playing ends as it always has: when one side is left, or when nobody playing is left. A match in which every person watches ends only when the last enemy of the surviving houses falls. An allied house lost to a scripted event does not end it, and a match that only ever had one side never ends; an observer leaves it through the menu.

## Seating

Any number of people may watch as long as somebody plays, a computer included; a launch file in which everyone watches and no computer plays is refused. One person playing beside observers is accepted, and nothing can end that match. An observer who leaves is announced like any other player, and nothing is handed to the computer.

:::caution[Reshroud map still darkens a whole-map viewer]
The [Reshroud map](/mapping/actions/taction-reshroud/) trigger action re-shrouds the map for the player at this machine whoever they are, and nothing reveals it again for an observer. A map that uses the action cannot be watched.
:::
