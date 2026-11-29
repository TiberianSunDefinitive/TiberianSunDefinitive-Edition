---
title: Add Horde Defence vehicles, air raids, lobby setup, Versus and the difficulty vote
category: feature
release: 0.2.10
targets:
- type: key
  id: LevelChoices
  effect: added
- type: key
  id: Maps
  effect: added
- type: key
  id: BrutalPercent
  effect: added
- type: key
  id: Crushable
  effect: added
- type: key
  id: VehicleBase
  effect: added
- type: key
  id: AirRaidBase
  effect: added
- type: command
  id: HordeVoteHarder
  effect: added
- type: format
  id: save-games
  effect: changed
---

Players of Horde Defence may build vehicles, aircraft and helipads and use support powers again; `Vehicles=`, `Aircraft=` and `Barred=` in `HORDE.INI` now default to that, and MODES.INI forces support powers on. Horde soldiers cannot be crushed (`Crushable=no`). The horde brings vehicles from the bands of `[HordeVehicleBands]`, which drive in at the open map edge stretches and must be killed to clear a level, and air raids from the bands of `[HordeAirBands]`, pairs of aircraft that attack a player structure and fly off. Both grow with the level, the difficulty and the number of players (`VehicleBase=`, `VehiclePerLevelPerMille=`, `VehiclePlayerScalePercent=`, `VehicleSeconds=`, `VehicleLivingCap=`, `VehicleLivingCapPerPlayer=`, `VehicleLivingCapMax=`, `AirRaidBase=`, `AirRaidPerLevelPerMille=`, `AirRaidPlayerScalePercent=`, `AirRaidGroup=`, `AirRaidDelaySeconds=`, `AirRaidSeconds=`).

The skirmish, LAN and CnCNet lobbies offer the mode only on the maps in `Maps=` and add three rows: the Horde difficulty (Easy, Normal, Hard, Brutal; `BrutalPercent=`), separate from the computers' difficulty; the levels (`LevelChoices=`: 30, 50, 100 or Endless, which has no last level); and Teams. Co-op allies every seat, and the team column reads CO-OP. Versus keeps the lobby's teams, which fight each other while the horde attacks everyone; the last team holding a Construction Yard wins, or every team still in at the last level. Between levels a player can vote to raise the difficulty one step with the button under the tracker or the HordeVoteHarder command; it rises once every human player still in has voted. On the GPU world view every horde unit looks Tiberium contaminated. The vote is a new network event and the lobby setup travels with the match options, so this version cannot play network matches with an earlier one.
