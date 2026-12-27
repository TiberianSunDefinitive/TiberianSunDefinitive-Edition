# Infantry Physics

This system replaces binary instant-delete vehicle squishing with deterministic integer collision, ramming, shove, blast knockback, and ground slide physics across Tiberian Sun Definitive Edition.

## Simulation Architecture

All simulation math lives in `code/infantryphysics.h` using integer fixed-point Q8/Q12 arithmetic and a 256-entry sine lookup table aligned with `Dir256` (`0 = North (0, -Q12)`, `64 = East (Q12, 0)`). Zero floating-point or trig instructions run inside simulation state updates so every lockstep peer produces bit-identical outcomes.

`KnockbackLocomotionClass` (`code/knockback.h`, `code/knockback.cpp`, `CLSID_KnockbackLocomotion`) piggybacks on the soldier's base locomotor during airborne flight, ground skidding, and allied side-steps, then hands control back upon landing and restores `CellClass::Flag.Occupy` bits cleanly. Mid-knockback saves persist the full trajectory state, peak height, source ID, resume destination, and piggybacked locomotor under save stamp `SaveStamps::Infantry_Physics` (`0x00026D`).

## Two-Regime Vehicle Collisions

`UnitClass::Process_Infantry_Collisions()` runs each frame from `UnitClass::AI()` and on `Overrun_Square(..., false)` when `Rule->IsInfantryPhysics` is enabled:

- **Effective mass overrides** eliminate rules quirks such as `HARV` (`Weight=1.0`) feeling lighter than a tank or fast bikes out-massing walkers: trains (`5000`), harvesters/MCVs (`>= 3800`), crushers (`>= 2600`, mechs `>= 2800`), and non-crushers (`650..2100`).
- **Under-hull crush:** Heavy crushers and trains hitting crushable enemy infantry within the centerline (`|lateral| <= 58`, prone/webbed, or train) execute a reliable one-pass lethal crush with subtle hull rocking and speed dip. Unconditionally under `Rule->IsInfantryPhysics`, dry-land crushes spawn synced `Rule->DeadBodies` corpses (`OwnerHouse` set for faction HD art; `Rule->InfantryExplode` for cyborgs; persistent resting GPU corpses for dogs) and emit directional crush blood pools, tread smears, and splatter drops via `DamageFX::Object_Crushed` and `ShaderFX::Object_Hit`. Classic `Overrun_Square()` triggers render-only crush blood without allocating synced `AnimClass` objects or consuming RNG.
- **Glancing fender deflection:** Crusher hits outside the centerline launch the soldier laterally with partial damage and stun instead of deleting them at full health.
- **Fast non-crusher ramming:** Fast moving vehicles (`Class->MaxSpeed >= 8` on `MISSION_MOVE`/`MISSION_QMOVE`) can path through non-cyborg crushable infantry and ram them sideways when `SpeedLpt >= 3`, taking suspension rock and speed dip.
- **Heavy Cyborg shove:** Uncrushable cyborgs resist knockback and damage; crushers shove and stun them, while light vehicles bounce off hard.
- **Allied side-step nudge:** Allied vehicles gently push friendly infantry sideways on the ground (`PHASE_SLIDE`, zero vertical hop, walk/crawl cycle, subtle lean) over 11–17 frames with zero damage and zero stun, blocking pushes into water or cliff drops, smoothly gliding out of occupied spots instead of snapping on landing, and restoring their previous move destination on completion.
- **Per-soldier cooldown:** `UnitClass::RecentInfHits[4]` prevents repeated hits against the same soldier within 15 frames and is serialized and checksummed.
- **Preserved captures:** Vehicle Thief capture and Commandeer interactions bypass collision damage.

## Blast & Roller Shockwaves

In `Explosion_Damage` (`code/combat.cpp`), `InfantryPhysics::Evaluate_Blast_Impulse` reads `WarheadTypeClass::Knockback` (`-1` auto, `0` disabled, `1..300` percent scale). Under auto mode, fire, EMP, webby, and organic warheads are excluded while `IsRocker`, wide `InfDeath=2` blasts (`CellSpread >= 0.50`), and contact bites (`RollerFX::Is_Bite`) generate radial outward knockback with distance falloff and deterministic zero-distance tie-breaking.

## Walls, Cliff Edges, Bridges, and Terrain Friction

- Blocking buildings, walls (except open gates), monoliths, and raised cliffs inflict wall-slam damage proportional to horizontal impact speed and terminate the impulse (zero damage for allied nudges).
- Crossing from a bridge deck onto a non-bridge cell always clears `IsOnBridge`; crossing onto a lower cell switches back to airborne flight and extends `MaxTicks` up to `96` so soldiers fall cleanly down cliffs and bridges.
- Falls of 2, 3, or 4+ elevation levels scale damage up to lethal; landing on water without `SPEED_FLOAT` plays splash effects and drowns the soldier.
- Ground skids read synced weather state (`IonStormClass::Sim_Wetness()` / `IonStormClass::Sim_Snow_Cover()`), ordering slide distance `ice > mud/snow > dry` with downhill ramp bias.

## Presentation (GPU World View Only)

`InfantryPhysicsFX` (`code/infantryphysicsfx.h`, `code/infantryphysicsfx.cpp`) is 100% render-only, gated on `GpuSprite_Skip_Cpu && Options.InfantryRagdolls`, consumes zero simulation RNG, and uses a fixed 128-slot ring buffer:

- Live knocked-back soldiers tilt, tumble, or lean through `GpuSprite_Set_Warp` inside `TechnoClass::Techno_Draw_Object`.
- Killed soldiers spawn flung tumbling ragdolls (emitting landing blood pools via `DamageFX::Corpse_Landed`) or resting ground corpses using the unit's actual death/prone end frame (`RestShapeNum`) for 600 ticks before fading out (`FLUNG_LIFE_FRAMES = 36` when a stock `InfDeath=1/2` death spawns `Rule->DeadBodies`, avoiding duplicate bodies).
- Lethal `KineticRam`, wall-slam, and fall-damage kills also notify `ShaderFX::Object_Hit` and `DamageFX::Object_Hit` (plus `Rule->InfantryExplode` for dry-land lethal cyborg rams).
- When `InfDeath=1` or `2` keeps the infantry object alive to play a stationary death sprite, `InfantryClass::Draw_It` suppresses it while an active ragdoll matches its `Fetch_ID()`.

## Rules, Options, and Verification

- `[General] InfantryPhysics=` defaults to `yes` under Definitive rules and `no` under classic rules.
- `[Video] InfantryRagdolls=` toggles GPU tumbling/ragdoll visuals (never affects simulation).
- `[Developer] InfantryPhysics=` disables infantry physics in skirmish when toggled off.
- `[Benchmark] InfantryPhysicsTest=yes` runs the automated 4-stage check (`MMCH` centerline vs fender, `BIKE` allied nudge + enemy ram, `MMCH` vs `CYBORG` + wall pin-slam, HE blast knockback + mid-knockback save/load + `0x1C` occupy bit audit).
- Standalone integer math unit test: `tests/infantryphysics/infantryphysicstest.cpp`.
