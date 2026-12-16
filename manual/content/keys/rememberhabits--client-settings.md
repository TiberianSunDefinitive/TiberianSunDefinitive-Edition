---
key: RememberHabits
scope: client-settings
label: "Computers remember your habits"
see_also: ["AIChatter"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Options]` in `sun.ini` and stored per player profile. With `yes`, standard single-player skirmish matches, World Domination Tour battles included, lasting at least ten game minutes record the player habits that hostile new computer seats actually observed into `COMMANDERS.INI` in the active profile folder, and load those expectations once at the start of eligible single-player skirmishes and tour battles. With `no`, `COMMANDERS.INI` is neither read for match expectations nor updated at match end. The options row "Computers remember your habits" (Game, Gameplay) writes it back. Campaign missions, network games, replays, observer games, and special modes never read or update commander habit memory.
