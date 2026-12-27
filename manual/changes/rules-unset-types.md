---
title: Go on without the types the rules leave out
category: fix
release: 26.12.20
targets:
- type: key
  id: Projectile
  effect: changed
- type: key
  id: Warhead
  scope: weapontype
  effect: changed
- type: key
  id: Secondary
  effect: changed
- type: key
  id: Airburst
  effect: changed
- type: key
  id: Splits
  effect: changed
- type: key
  id: WeaponType
  effect: changed
- type: key
  id: AttachedParticleSystem
  effect: changed
- type: key
  id: UseFireParticles
  effect: changed
- type: key
  id: UseSparkParticles
  effect: changed
- type: key
  id: IsRailgun
  effect: changed
- type: key
  id: SplashList
  effect: changed
- type: key
  id: OnFire
  effect: changed
- type: key
  id: TreeFire
  effect: changed
- type: key
  id: SmallFire
  effect: changed
- type: key
  id: EMPulseSparkles
  effect: changed
- type: key
  id: Webby
  effect: changed
- type: key
  id: MetallicDebris
  effect: changed
- type: key
  id: BarrelParticle
  effect: changed
- type: key
  id: DefaultFirestormExplosionSystem
  effect: changed
- type: key
  id: FirestormActiveAnim
  effect: changed
- type: key
  id: FirestormIdleAnim
  effect: changed
- type: key
  id: NaturalParticleSystem
  effect: changed
- type: key
  id: HoldsWhat
  effect: changed
- type: key
  id: Particle
  effect: changed
- type: key
  id: TurretAnim
  effect: changed
- type: key
  id: MoveFlash
  effect: changed
- type: key
  id: GDIHunterSeeker
  effect: changed
- type: key
  id: NodHunterSeeker
  effect: changed
- type: key
  id: SmallVisceroid
  scope: global-rules
  effect: changed
- type: key
  id: LargeVisceroid
  scope: global-rules
  effect: changed
- type: key
  id: Crew
  effect: changed
- type: key
  id: Technician
  effect: changed
- type: key
  id: BaseUnit
  effect: changed
- type: key
  id: WoodCrateImg
  effect: changed
- type: key
  id: CrateGoodie
  scope: unittype
  effect: changed
- type: key
  id: UnitCrateType
  effect: changed
- type: key
  id: VeinholeTypeClass
  effect: changed
- type: key
  id: CliffSet
  effect: changed
- type: key
  id: ToOverlay
  effect: changed
- type: key
  id: GDIPowerPlant
  effect: changed
- type: key
  id: GDIPowerTurbine
  effect: changed
- type: key
  id: NodRegularPower
  effect: changed
- type: key
  id: NodAdvancedPower
  effect: changed
- type: key
  id: BuildPower
  effect: changed
- type: key
  id: ConcreteWalls
  effect: changed
- type: key
  id: EWGates
  effect: changed
- type: key
  id: NSGates
  effect: changed
- type: key
  id: WallTower
  effect: changed
- type: key
  id: RepairBay
  effect: changed
- type: key
  id: Image
  scope: aircrafttype
  effect: changed
- type: system
  id: drop-pods
  effect: changed
---

Rules that name no type where the game wants one no longer stop it; the game goes on without what is missing. The rules that ship with the game play as before.

- A weapon without a `Projectile` cannot be fired. A shot without a `Warhead` ends without damage, and a splitting projectile without a usable `AirburstWeapon` releases nothing. An object with a web weapon and no `Secondary` does not fire back at an attacker the web cannot hold.
- What has no type does not appear: the stream, sparks or trail of a weapon, the particles of a web, the sparkles of an EM pulse, splashes, fires, debris, smoke and plumes, the animations of a firestorm wall and of a landing drop pod, the marker of a move order, hunter-seekers, visceroids, and the survivors of a sale. The rest of the shot, the strike or the sale stays as it is.
- A vehicle whose artwork is not found and a voxel projectile without an `Image` are not drawn.
- Without a `BaseUnit` a match starts without base units, and without a `WoodCrateImg` it has no random crates. A unit crate with no vehicle to give pays money.
- Without a `VeinholeTypeClass` there are no veinhole monsters, and without a theater's `CliffSet` a random map has no cliff faces. A wall structure without a `ToOverlay` cannot be placed.
- A computer player builds on without the power plants, turbine, walls, gates and towers the rules do not name. Without a `RepairBay` its harvesters are not sent there to be sold when they have run out of Tiberium.
