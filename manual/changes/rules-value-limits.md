---
title: Hold rules values to what the game can use
category: fix
release: 26.12.20
targets:
- type: key
  id: MaxEC
  effect: changed
- type: key
  id: StateAIAdvance
  effect: changed
- type: key
  id: FinalDamageState
  effect: changed
- type: key
  id: XVelocity
  effect: changed
- type: key
  id: YVelocity
  effect: changed
- type: key
  id: ZVelocityRange
  effect: changed
- type: key
  id: SpawnFrames
  effect: changed
- type: key
  id: SpawnRadius
  effect: changed
- type: key
  id: Slowdown
  effect: changed
- type: key
  id: ParticleCap
  effect: changed
- type: key
  id: Radius
  scope: particletype
  effect: changed
- type: key
  id: MaxXYVel
  scope: animtype
  effect: changed
- type: key
  id: MaxXYVel
  scope: voxelanimtype
  effect: changed
- type: key
  id: MaxZVel
  effect: changed
- type: key
  id: MinZVel
  scope: animtype
  effect: changed
- type: key
  id: MinZVel
  scope: voxelanimtype
  effect: changed
- type: key
  id: MaxAngularVelocity
  effect: changed
- type: key
  id: MinAngularVelocity
  effect: changed
- type: key
  id: RunningFrames
  effect: changed
- type: key
  id: TrailerSeperation
  effect: changed
- type: key
  id: RepairRate
  effect: changed
- type: key
  id: RepairStep
  effect: changed
- type: key
  id: PatrolScan
  effect: changed
- type: key
  id: FlashFrameTime
  effect: changed
- type: key
  id: HoverBob
  effect: changed
- type: key
  id: LeptonsPerSightIncrease
  effect: changed
- type: key
  id: SpotlightLocationRadius
  effect: changed
- type: key
  id: SpotlightMovementRadius
  effect: changed
- type: key
  id: CruiseHeight
  effect: changed
- type: key
  id: JumpjetCruiseHeight
  scope: aircrafttype
  effect: changed
- type: key
  id: DropPodInfantryMinimum
  effect: changed
- type: key
  id: DropPodInfantryMaximum
  effect: changed
- type: key
  id: LightSize
  effect: changed
- type: key
  id: IntentionalDriftVelocity
  effect: changed
- type: key
  id: TeamDelays
  effect: changed
- type: key
  id: AIHateDelays
  effect: changed
- type: key
  id: FillEarliestTeamProbability
  effect: changed
- type: key
  id: MinimumAIDefensiveTeams
  effect: changed
- type: key
  id: MaximumAIDefensiveTeams
  effect: changed
- type: key
  id: TotalAITeamCap
  effect: changed
- type: key
  id: MultiplayerAICM
  effect: changed
- type: key
  id: AIIonCannonConYardValue
  effect: changed
- type: key
  id: AIIonCannonWarFactoryValue
  effect: changed
- type: key
  id: AIIonCannonPowerValue
  effect: changed
- type: key
  id: AIIonCannonEngineerValue
  effect: changed
- type: key
  id: AIIonCannonThiefValue
  effect: changed
- type: key
  id: AIIonCannonHarvesterValue
  effect: changed
- type: key
  id: AIIonCannonMCVValue
  effect: changed
- type: key
  id: AIIonCannonAPCValue
  effect: changed
- type: key
  id: AIIonCannonBaseDefenseValue
  effect: changed
- type: key
  id: AIIonCannonPlugValue
  effect: changed
- type: key
  id: AIIonCannonHelipadValue
  effect: changed
- type: key
  id: AIIonCannonTempleValue
  effect: changed
- type: key
  id: RadarEventSuppressionDistances
  effect: changed
- type: key
  id: RadarEventVisibilityDurations
  effect: changed
- type: key
  id: RadarEventDurations
  effect: changed
- type: key
  id: DebrisMaximums
  effect: changed
- type: key
  id: HarvesterUnit
  effect: changed
- type: key
  id: PadAircraft
  effect: changed
- type: key
  id: BuildConst
  effect: changed
- type: key
  id: BuildRefinery
  effect: changed
- type: key
  id: BuildWeapons
  effect: changed
- type: key
  id: MovementZone
  effect: changed
- type: key
  id: SpeedType
  effect: changed
- type: key
  id: Land
  effect: changed
- type: key
  id: Locomotor
  effect: changed
- type: key
  id: ShareSource
  effect: changed
- type: key
  id: ShareBodyData
  effect: changed
- type: key
  id: ShareTurretData
  effect: changed
- type: key
  id: ShareBarrelData
  effect: changed
- type: key
  id: Foundation
  scope: terraintype
  effect: changed
- type: key
  id: VoxelBarrelOffsetToPitchPivotPoint
  effect: changed
- type: key
  id: VoxelBarrelOffsetToRotatePivotPoint
  effect: changed
- type: key
  id: VoxelBarrelOffsetToBuildingPivotPoint
  effect: changed
- type: key
  id: VoxelBarrelOffsetToBarrelEnd
  effect: changed
- type: key
  id: PowersUpToLevel
  effect: changed
- type: key
  id: AirburstWeapon
  effect: changed
- type: key
  id: PipWrap
  effect: changed
- type: key
  id: AnimList
  effect: changed
- type: key
  id: ColorList
  effect: changed
- type: key
  id: TiberiumToSpawn
  effect: changed
- type: key
  id: ROF
  scope: weapontype
  effect: changed
- type: key
  id: Spawns
  scope: voxelanimtype
  effect: changed
- type: key
  id: Spawns
  scope: aircrafttype
  effect: changed
- type: key
  id: NextParticle
  effect: changed
- type: key
  id: Crew
  effect: changed
- type: key
  id: NaturalParticleSystem
  effect: changed
- type: key
  id: MaxVeinholeGrowth
  effect: changed
- type: system
  id: crates
  effect: changed
- type: system
  id: starting-forces
  effect: changed
- type: system
  id: ai-base-building
  effect: changed
- type: key
  id: Name
  scope: aitriggertype
  effect: changed
---

Values in the rules of a mod or a map that the game cannot use no longer stop it. With the rules that ship with the game nothing changes.

- A `0` that would divide or set an interval mostly counts as the smallest figure that works; the page of each key says what it does. `MaxEC=0`, `SpawnFrames=0` and `TrailerSeperation=0` are read as `1`, `RepairRate=0` and `PatrolScan=0` as one frame. `CruiseHeight` and `JumpjetCruiseHeight` are at least `1`, and a drop pod count is at least `0`. A weapon with `ROF=0` adds nothing to an object's anti-air rating, and a computer player weighs a defense with `Cost=0` as one that costs `1`. The companion file of a campaign scenario can lower `MaxVeinholeGrowth` but not raise it.
- A list with one value for each difficulty or each kind of radar event repeats its last value where it is too short. A debris type without a figure in `DebrisMaximums` throws no pieces, and a `TiberiumToSpawn` past the end of the `[Tiberiums]` list seeds nothing. A blast with damage below zero shows the first animation of its `AnimList`, and a spark or railgun particle with too few colors in its `ColorList` is drawn black.
- `HarvesterUnit`, `PadAircraft`, `BuildConst`, `BuildRefinery` and `BuildWeapons` keep their entries when an assignment names no type.
- An unknown name in `MovementZone`, `SpeedType`, `Land` or `Locomotor` leaves the value as it was. A terrain object whose `Foundation` has no cell list of its own covers one cell, and the voxel barrel offsets start at `0,0,0`.
- A projectile whose `AirburstWeapon` leads back to it releases nothing, a meteor whose `Spawns` lead back to it breaks into no pieces, and a craft whose `Spawns` lead back to it launches none. While the map holds 2,000 particles, a smoke system replaces none that expire.
- A debris type goes on showing the model it borrows when a later file names its section or the lender's again. A plug that fills several slots frees all of them when it is removed. The plume of a structure that cloaks goes with all its particles.
- The search for a crate's cell ends after 100 draws, and the draw of a starting army after 1,000. Where 100 picks in a row name a second engineer for the crew of a sold structure, that survivor does not appear. A levitating unit moves no further than the next cell in one frame. A particle system with a `LightSize` above `75` casts no light at its brightest stages.
- `PipWrap` counts up to `100`.
- A percent sign in a type's `Name` is shown as written in cameo captions, in tooltips and on the dropship loadout screen, and a name too wide for its cameo may end in a hyphen.
