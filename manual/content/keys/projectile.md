---
key: Projectile
summary: The BulletType the weapon launches.
see_also: ["Warhead", "Speed", "ProjectileRange", "Range", "system:target-selection"]
when_omitted:
  kind: value
  value: none
---

The projectile decides how the shot travels and what it may be aimed at, while the weapon decides how hard it hits and how often. Whether the shot homes, arcs, bounces, burns fuel, or is drawn at all belongs to the named BulletType; so do the [`AA`](/keys/aa/), [`AG`](/keys/ag/) and [`AV`](/keys/av/) flags that decide which kinds of object the weapon may be fired at and, through them, [what an object scanning for a target asks for](/systems/target-selection/#what-each-kind-of-object-considers).

```ini title="rules.ini"
[MyMissileGun] ; example WeaponType
Projectile=MyRocket ; a BulletType, registered by a weapon naming it as its Projectile
Warhead=AP         ; a WarheadType registered in [Warheads]
Damage=60
Range=8

[MyRocket] ; example BulletType
ROT=20
AA=yes
```

The choice also decides whether the weapon's own [`Speed=`](/keys/speed/#scope-weapontype) survives: a projectile that does not home has the weapon's launch speed recomputed from its [`Range=`](/keys/range/) once the rules have been read.

A name the game does not already know is registered as a new projectile of that name rather than rejected, so a misspelling produces a projectile with none of the intended settings instead of an error. Writing the key with nothing after the `=` is a different thing again: the read finds no value and keeps whatever an earlier rules file set.

:::caution[A weapon with no projectile cannot be fired]
`Projectile=none`, and leaving the key unwritten, both leave the weapon with nothing to fire. Its holder counts as armed but can fire at nothing with it, and the weapon adds nothing to the ratings a computer house gives a defense. A [`Spawner=yes`](/keys/spawner/) weapon still launches its aircraft, except from a vehicle. Uses that read only the warhead and the damage, such as a hunter-seeker's detonation or [`DropPodWeapon`](/keys/droppodweapon/), work without a projectile.
:::
