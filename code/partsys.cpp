/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "partsys.h"

#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_surface.h"
#include "_tactica.h"
#include "bgfxbackend.h"
#include "ccrand.h"
#include "cell.h"
#include "compositedirty.h"
#include "devoptions.h"
#include "dsurface.h"
#include "edgescenery.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "house.h"
#include "ilocos.h"
#include "inline.h"
#include "ion.h"
#include "laser.h"
#include "light.h"
#include "lowbridge.h"
#include "lowbridge3d.h"
#include "maprules.h"
#include "matrix3d.h"
#include "mechprint.h"
#include "meshvehicle.h"
#include "motlib.h"
#include "ovrlight.h"
#include "particle.h"
#include "psystype.h"
#include "ptype.h"
#include "renderinterp.h"
#include "savestream.h"
#include "scenario.h"
#include "shaderfx.h"
#include "sun.h"
#include "tactical.h"
#include "techno.h"
#include "techtype.h"
#include "tracker.h"
#include "trackmath.h"
#include "unit.h"
#include "unittype.h"
#include "vector.h"
#include "vehicledustmath.h"
#include "vehicle3d.h"
#include "renderinterp.h"
#include "voxlib.h"
#include "wave.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

extern short SineTable[];

// The second visual core shares the first one's spawn tick, endpoint and lifetime.
// Only the stock particle system participates in damage, RNG, attachment and rearm.
static std::unordered_map<int, Coord> _TwinRails;
void Note_Twin_Rail(ParticleSystemClass const & system, Coord const & other)
{
	_TwinRails.insert_or_assign(system.ID, other);
}


/// <summary>
/// Creates a particle system of the specified type.
/// This routine adds the new system to the global particle system list and places
/// it on the map. The system aims its particles at the target object, or at the
/// spawn coordinate when no target was given. A system given a source object rides
/// along with it and inherits whatever that source is currently shooting at.
/// </summary>
/// <param name="target">The object the system should aim at, if any.</param>
/// <param name="source">The object the system is attached to, if any.</param>
/// <param name="spawn_coord">The coordinate to aim at when no target object was given.</param>
ParticleSystemClass::ParticleSystemClass(ParticleSystemTypeClass const * type, Coord const & coord, AbstractClass * target, AbstractClass * source, Coord const & spawn_coord) :
	BASECLASS(),
	Class((ParticleSystemTypeClass *)type),
	CoordOffset(0, 0, 0),
	SystemParticles(),
	SpawnCoord(COORD_NONE),
	Source(NULL),
	Target(NULL),
	SpawnFrames(Class->SpawnFrames),
	Lifetime(Class->Lifetime),
	SparkSpawnFrames(Class->SparkSpawnFrames),
	SparkRadius(29),
	IsMarkedForDeletion(false),
	IsRandomSparkDirection(false)
{
	Create_ID();
	ParticleSystems.Add(this);

	SystemParticles.Clear();

	if (target != NULL) {
		SpawnCoord = target->Center_Coord();
		if (Map[target->Center_Coord()].IsUnderBridge && target->RTTI == RTTI_CELL) {
			SpawnCoord.Z += BRIDGE_LEPTON_HEIGHT;
		}
	} else {
		SpawnCoord = spawn_coord;
	}

	Coord spawn;
	spawn.X = coord.X;
	spawn.Y = coord.Y;
	spawn.Z = coord.Z;

	if (source != NULL) {
		Source = source;
		TechnoClass * techno = Dynamic_Cast<TechnoClass *>(source);
		if (techno != NULL) {
			Target = techno->TarCom;
		}
	} else {
		Source = NULL;
		Target = target;
	}

	Unlimbo(spawn);

	if (Source != NULL) {
		CoordOffset = Coord(Position) - Source->Center_Coord();
	}

	ObjectPtrTracker.Add(this);
}


/// <summary>
/// Creates a particle system with no type attached.
/// The system adds itself to the global particle system list, but it has no type
/// to take its behavior from until one is assigned to it.
/// </summary>
ParticleSystemClass::ParticleSystemClass(void) :
	BASECLASS(),
	Class(NULL),
	SystemParticles(),
	SpawnCoord(COORD_NONE),
	Source(NULL),
	Target(NULL),
	SpawnFrames(0),
	Lifetime(0),
	SparkSpawnFrames(0),
	SparkRadius(0),
	IsMarkedForDeletion(false),
	IsRandomSparkDirection(false)
{
	SystemParticles.Clear();
	ParticleSystems.Add(this);
	ObjectPtrTracker.Add(this);
}


/// <summary>
/// Destroys this particle system.
/// Every particle the system is still holding dies along with it, and the system
/// removes itself from the global tracking lists.
/// </summary>
ParticleSystemClass::~ParticleSystemClass(void)
{
	_TwinRails.erase(ID);
	Detach_This_From_All(this);
	Limbo();

	while (SystemParticles.Count()) {
		ParticleClass * particle = SystemParticles[0];
		SystemParticles.Delete(particle);
		delete particle;
	}

	Class = NULL;

	ParticleSystems.Delete(this);
	AbstractTypePtrTracker.Delete(this);
	ObjectPtrTracker.Delete(this);
}


/// <summary>
/// Draws the momentary light this particle system casts.
/// The particles themselves are rendered by the layer they belong to; only systems
/// whose type calls for a one frame light draw anything here. The light waxes and
/// wanes with how full of particles the system currently is.
/// </summary>
void ParticleSystemClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	if (Class->OneFrameLight) {
		if (Class->LightSize > 0 && SystemParticles.Count() > 0) {
			float cap = (float)SystemParticles.Count() / (float)Class->ParticleCap;
			float fullness = std::max(0.4f, std::min(1.0f, cap));
			int spotsize = (int)(fullness * Class->LightSize);
			SpotLightClass * spotlight = new SpotLightClass(PositionCoord, spotsize);
			spotlight->Set_Radius(SparkRadius);
			spotlight->Draw_It();
			delete spotlight;
		}
	}
}


/// <summary>
/// Creates one of the particles this system is built to hold.
/// The kind of particle comes from this system's own type, so a system that holds
/// nothing will quietly create nothing.
/// </summary>
/// <param name="coord1">The coordinate to create the particle at.</param>
/// <param name="coord2">The coordinate the particle should head toward.</param>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Held_Particle(Coord const & coord1, Coord const & coord2)
{
	if (Class->HoldsWhat == PARTICLE_NONE) {
		return(NULL);
	}

	ParticleClass * particle = new ParticleClass(ParticleTypes[Class->HoldsWhat], coord1, coord2, this);
	if (particle != NULL) {
		SystemParticles.Add(particle);
		return(particle);
	}
	return(NULL);
}


/// <summary>
/// Creates a particle of the specified type within this system.
/// Unlike the held particle routines, the kind of particle is dictated by the
/// caller rather than by this system's own type.
/// </summary>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Particle(ParticleTypeClass * type, Coord const & coord)
{
	ParticleClass * particle = new ParticleClass(type, coord, COORD_NONE, this);
	if (particle != NULL) {
		SystemParticles.Add(particle);
		return(particle);
	}
	return(NULL);
}


/// <summary>
/// Creates a held particle and slips it in at a random place in the system.
/// This routine is used where the draw order of the newest particles should vary,
/// so that a stream does not always paint its freshest particle on top of the
/// others.
/// </summary>
/// <param name="coord1">The coordinate to create the particle at.</param>
/// <param name="coord2">The coordinate the particle should head toward.</param>
/// <param name="v">How many of the trailing particles the new one may be shuffled among.</param>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Held_Particle_Random(Coord const & coord1, Coord const & coord2, int v)
{
	if (Class->HoldsWhat == PARTICLE_NONE) {
		return(NULL);
	}

	ParticleClass * particle = new ParticleClass(ParticleTypes[Class->HoldsWhat], coord1, coord2, this);
	if (particle == NULL || v <= 0) {
		return(NULL);
	}

	SystemParticles.Add(particle);

	int active_count = SystemParticles.Count();
	ParticleClass **vector = &SystemParticles[0];

	int random_range = std::min(active_count, v);
	int random_offset = abs(Scen->RandomNumber) % random_range;

	int source_index = active_count - 2;
	int stop_index = active_count - random_offset - 2;
	int insert_position = active_count - random_offset;

	if (source_index > stop_index) {
		ParticleClass **source = &vector[source_index];
		int move_count = source_index - stop_index;
		do {
			source[1] = *source;
			source--;
		} while (--move_count != 0);
	}
	vector[insert_position - 1] = particle;
	return(particle);
}


/// <summary>
/// Removes the specified particle from this system.
/// </summary>
/// <param name="index">Index of the particle to be removed.</param>
/// <returns>bool; Was there a particle at that index to remove?</returns>
bool ParticleSystemClass::Delete_Particle(int index)
{
	if (index < SystemParticles.Count()) {
		SystemParticles[index]->Delete_Me();
		SystemParticles.Delete(SystemParticles[index]);
		return(true);
	}
	return(false);
}


/// <summary>
/// Removes every particle this system is holding.
/// </summary>
void ParticleSystemClass::Clear_System(void)
{
	for (int i = SystemParticles.Count() - 1; i >= 0; i--) {
		Delete_Particle(i);
	}
}


/// <summary>
/// Handles the per-frame logic for a gas particle system.
/// This routine drifts the system's particles along and, as each one expires,
/// spawns the successor particle its type calls for, so that the cloud can change
/// character as it ages.
/// </summary>
void ParticleSystemClass::Gas_AI(void)
{
	int i;

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE) {
				Coord coord = spart->PositionCoord;
				ParticleTypeClass *next = ParticleTypes[spart->Class->NextParticle];
				Coord ncoord = coord + spart->Class->NextParticleOffset;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.Add(npart);
					npart->Speed = spart->Speed;
					npart->GasDrift = spart->GasDrift;
					npart->CreditHouse = spart->CreditHouse;
				}
			}
			spart->Delete_Me();
		} else {
			spart->Motion_AI();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for a spark particle system.
/// While the system has spark frames left it throws out bursts of particles, each flung
/// along a randomly perturbed direction, either the type's spawn direction or one picked at
/// random for the burst. A light is cast on the first spark frame, and the spark radius
/// wanders from frame to frame so the shower appears to flicker. The system retires once the
/// spark frames run out.
/// </summary>
void ParticleSystemClass::Spark_AI(void)
{
	if (SparkSpawnFrames > 0) {

		if ((SparkSpawnFrames == 1 || Random_Double(0.0, 1.0) <= Class->SpawnSparkPercentage) && Class->HoldsWhat != PARTICLE_NONE) {

			int random = Scen->RandomNumber();
			int count = Class->ParticleCap / 2 + abs(random) % MapRules::Divisor(Class->ParticleCap / 2);

			ParticleTypeClass * held = ParticleTypes[Class->HoldsWhat];

			int rand_a = Scen->RandomNumber();
			int rand_b = Scen->RandomNumber();

			Vector3 spark;
			spark.Z = (float)(Scen->RandomNumber() % held->ZVelocityRange);
			spark.X = (float)(rand_b % held->XVelocity);
			spark.Y = (float)(rand_a % held->YVelocity);

			while (count > 0) {
				ParticleClass * particle = Spawn_Held_Particle(PositionCoord, PositionCoord);

				ParticleTypeClass const * ptype = particle->Class;
				Vector3 & dir = particle->MovementDirection;

				particle->MovementDirection.X = (float)(Scen->RandomNumber() % ptype->XVelocity);
				particle->MovementDirection.Y = (float)(Scen->RandomNumber() % ptype->YVelocity);
				particle->MovementDirection.Z = (float)(ptype->MinZVelocity + abs(Scen->RandomNumber()) % ptype->ZVelocityRange);

				float speed = (float)dir.Length();
				if (IsRandomSparkDirection) {
					particle->MovementDirection = spark + particle->MovementDirection;
				} else {
					Vector3 & spawndir = (Vector3 &)Class->SpawnDirection;
					particle->MovementDirection = spawndir + particle->MovementDirection;
				}
				particle->MovementDirection = Normalize(particle->MovementDirection);
				particle->MovementDirection = speed * particle->MovementDirection;

				count--;
			}

			if (Options.DetailLevel == 2) {
				if (SparkSpawnFrames == Class->SparkSpawnFrames && Class->LightSize > 0 && !Class->OneFrameLight) {
					new SpotLightClass(PositionCoord, Class->LightSize);

					// Modern HD draws this as a small soft glow instead of the spot light box.
					LightSourceClass::Register_Dynamic_Light(PositionCoord, CELL_LEPTON, 1400, 1400, 1150, 700, 2,
						FALLOFF_INVERSE_SQUARE, std::clamp(Class->LightSize / 2, 8, 20), DLIGHT_EXPLOSION);
				}
			}
		}

		SparkSpawnFrames--;
		if (SparkSpawnFrames <= 0) {
			IsMarkedForDeletion = true;
		}

		double chance = Random_Double(0.0, 1.0);
		if (chance < 0.3) {
			int radius = SparkRadius - 3;
			if (radius <= 17) {
				radius = 17;
			}
			SparkRadius = radius;
		} else if (chance < 0.6) {
			int radius = SparkRadius + 3;
			if (radius >= 41) {
				radius = 41;
			}
			SparkRadius = radius;
		}
	}

	for (int i = 0; i < SystemParticles.Count(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (int j = SystemParticles.Count() - 1; j >= 0; j--) {
		ParticleClass * particle = SystemParticles[j];
		if (particle->IsToDie) {
			particle->Delete_Me();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for a smoke particle system.
/// The system rides along with whatever it is attached to, unless that is a building, ages
/// its particles, and replaces each expiring one with a pair of successors thrown out to
/// either side, so that the column spreads as it rises. Fresh particles are emitted on the
/// spawn interval, which lengthens as the system tires until it finally retires.
/// </summary>
void ParticleSystemClass::Smoke_AI(void)
{
	// A chain doubles the particles at every link and can lead back to its own start, so on a map this full none is replaced.
	static int const SUCCESSOR_LIMIT = 2000;

	int i;

	if (Source->As_ObjectClass() != NULL && Source->What_Am_I() != RTTI_BUILDING) {
		Set_Coord(Source->Center_Coord() + CoordOffset);
	}

	for (i = 0; i < SystemParticles.Count(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = SystemParticles.Count() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE && ::Particles.Count() < SUCCESSOR_LIMIT) {
				Coord coord = spart->Get_Coord();
				int x = coord.X;
				int y = coord.Y;
				int z = coord.Z;

				int xspread = MapRules::Divisor(spart->Class->Radius >> 3);
				int xrand = Scen->RandomNumber() % xspread;
				if (xrand <= 0) {
					xrand = xrand - xspread;
				} else {
					xrand = xspread + xrand;
				}

				ParticleTypeClass const *type = spart->Class;
				int yspread = MapRules::Divisor(type->Radius >> 3);
				int yrand = Scen->RandomNumber() % yspread;
				if (yrand <= 0) {
					yrand = yrand - yspread;
				} else {
					yrand = yspread + yrand;
				}

				ParticleTypeClass *next = ParticleTypes[type->NextParticle];

				Coord ncoord;
				ncoord.Y = y + yrand;
				ncoord.Z = z;
				ncoord.X = x + xrand;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.Add(npart);
					if (npart != NULL) {
						npart->Speed = spart->Speed;
						npart->Translucency = spart->Translucency + (Scen->RandomNumber() % 6 != 0 ? 25 : 0);
					}
				}

				Coord pcoord;
				pcoord.X = x - xrand;
				pcoord.Y = y - yrand;
				pcoord.Z = z;
				ParticleClass *ppart = new ParticleClass(next, pcoord);
				if (ppart != NULL) {
					SystemParticles.Add(ppart);
					ppart->Speed = spart->Speed;
					ppart->Translucency = spart->Translucency + (Scen->RandomNumber() % 6 != 0 ? 25 : 0);
				}
			}
			spart->Delete_Me();
		} else {
			SystemParticles[i]->Motion_AI();
		}
	}

	if (!IsMarkedForDeletion && IsActive && (Frame % MapRules::Divisor((int)SpawnFrames)) == 0) {
		FootClass *foot = Source->As_FootClass();
		if (foot == NULL || foot->CurrentTube < 0) {
			int xrand = Scen->RandomNumber();
			int yrand = Scen->RandomNumber();
			int range = Class->SpawnRadius + 1;
			Coord scoord = Get_Coord() + Coord(xrand % range, yrand % range, 10);

			if (Class->HoldsWhat != PARTICLE_NONE) {
				ParticleClass *npart = new ParticleClass(ParticleTypes[Class->HoldsWhat], scoord, SpawnCoord, this);
				if (npart != NULL) {
					SystemParticles.Add(npart);
					if (SpawnFrames > Class->SpawnTranslucencyCutoff) {
						npart->Translucency += 25;
					}
					npart->Speed = npart->Speed - (SpawnFrames - Class->SpawnFrames) * 0.35f;
					if (npart->Speed < 2.0) {
						npart->Speed = 2.0;
					}
				}
			}
		}
	}

	SpawnFrames = Class->Slowdown + SpawnFrames;
	if (SpawnFrames > Class->SpawnCutoff) {
		IsMarkedForDeletion = true;
	}
}


/// <summary>
/// Handles the per-frame logic for a railgun particle system.
/// The first pass lays a spiral of particles along the line from the firer to the
/// target, jittering each one so that the trail looks ragged, and draws the
/// accompanying laser beam if the type calls for one. After that the system merely
/// ages its particles until the last of them has faded.
/// </summary>
void ParticleSystemClass::Railgun_AI(void)
{
	int i;

	if (!IsMarkedForDeletion && !SystemParticles.Count()) {
		Coord pos = Get_Coord();
		int dx = SpawnCoord.X - pos.X;
		int dy = SpawnCoord.Y - pos.Y;
		int dz = SpawnCoord.Z - pos.Z;

		double dz_double = (double)dz;
		double dy_double = (double)dy;
		double dx_double = (double)dx;
		int total_dist = (int)std::sqrt(dx_double * dx_double + dy_double * dy_double + dz_double * dz_double);
		int horiz_dist = (int)std::sqrt(dy_double * dy_double + dx_double * dx_double);

		int clamped_z = dz;
		int clamped_x = dx;

		if (clamped_z >= total_dist) clamped_z = total_dist;
		if (clamped_z <= -total_dist) clamped_z = -total_dist;

		if (clamped_x >= horiz_dist) clamped_x = horiz_dist;
		if (clamped_x <= -horiz_dist) clamped_x = -horiz_dist;

		int num_particles = (int)((double)total_dist * Class->ParticlesPerCoord);
		float dist_f = (float)total_dist;

		float elevation = (float)std::asin((double)clamped_z / (double)dist_f);
		float azimuth = (float)std::acos((double)clamped_x / (double)horiz_dist);

		if (dy < 0) {
			azimuth = -azimuth;
		}

		Matrix3D mat;
		mat.Make_Identity();
		mat.Rotate_Z(azimuth);
		mat.Rotate_X(elevation);

		float velocity_accum = 0.0f;
		i = 0;
		if (num_particles > 0) {
			float num_particles_f = (float)num_particles;
			do {
				float frac = (float)i / num_particles_f;
				double angle = (double)dist_f * (double)frac * Class->SpiralDeltaPerCoord;

				double sine = std::sin(angle);
				double cosine = std::cos(angle);
				Vector3 spiral(0.0f, cosine, sine);
				spiral = mat * spiral;
				Vector3 scaled = spiral * (float)Class->SpiralRadius;
				Vector3 tmp = Vector3(Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient);

				scaled += tmp;
				Coord ic((int)scaled.X, (int)scaled.Y, (int)scaled.Z);
				Coord particle_pos = ic + Lerp(PositionCoord, SpawnCoord, frac);

				ParticleClass * particle = Spawn_Held_Particle(particle_pos, particle_pos);
				if (particle == NULL) break;		// The system holds no particle type.

				particle->MovementDirection = spiral;
				particle->MovementDirection += Vector3(Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient);
				particle->MovementDirection = Normalize(particle->MovementDirection);

				double vp = (Random_Double(-0.5, 0.5) + velocity_accum) * (Class->VelocityPerturbationCoefficient * 0.5);
				velocity_accum = (float)std::max(std::min(vp, Class->VelocityPerturbationCoefficient), -Class->MovementPerturbationCoefficient);
				particle->Speed = velocity_accum + particle->Class->Velocity;
				i++;
			} while (i < num_particles);
		}

		auto const twin = _TwinRails.find(ID);
		if (Class->IsLaser) {
			auto core = [&](Coord const & origin, bool light) {
				auto * beam = new LaserDrawClass(origin, SpawnCoord, 0, true, Class->LaserColor,
					RGBClass(0, 0, 0), RGBClass(0, 0, 0), 10, false, true, 0.5f, 0.0f, light);
				beam->FxStyle = LaserDrawClass::FX_RAIL;
			};
			core(PositionCoord, true);
			if (twin != _TwinRails.end()) {
				core(twin->second, false);
			}
		}
		if (twin != _TwinRails.end()) _TwinRails.erase(twin);

		IsMarkedForDeletion = true;
	}

	for (i = 0; i < SystemParticles.Count(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (int j = SystemParticles.Count() - 1; j >= 0; j--) {
		ParticleClass * particle = SystemParticles[j];
		if (particle->IsToDie) {
			particle->Delete_Me();
		}
	}
}


/*
 * These are the unit-step tables used to nudge a fire particle's spawn point sideways,
 * indexed by facing in the order N, NE, E, SE, S, SW, W, NW. Only Fire_AI reads them.
 */
static int _FireStepX[FACING_COUNT] = { 1,  1,  0, -1, -1, -1,  0,  1 };
static int _FireStepY[FACING_COUNT] = { 0,  1,  1,  1,  0, -1, -1, -1 };


/// <summary>
/// Handles the per-frame logic for a fire stream particle system.
/// The stream follows the firer's aim while its turret is turning, and each fresh
/// particle is launched toward a point that swings in and out along the line of fire, so
/// that the jet appears to pulse.
/// </summary>
void ParticleSystemClass::Fire_AI(void)
{
	int i;

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		spart->Behavior_AI();
		spart->Motion_AI();
	}

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			spart->Delete_Me();
		}
	}

	bool reaimed = false;
	TechnoClass *source = Dynamic_Cast<TechnoClass *>(Source);
	if (source != NULL) {
		if (source->IsActive) {
			if (source->TarCom != NULL && source->PrimaryFacing.Is_Rotating()) {
				Coord cc = source->TarCom->Center_Coord();
				Coord delta = cc - source->Get_Coord();
				int dist = (int)std::sqrt((double)delta.X * (double)delta.X + (double)delta.Y * (double)delta.Y + (double)delta.Z * (double)delta.Z);
				SpawnCoord = Move_Coord(source->Get_Coord(), source->PrimaryFacing.Current(), dist);
				Set_Coord(source->Fire_Coord(0));
				reaimed = true;
			}
		}
		// A firer that has moved since the stream began carries the muzzle with it, so the jet leaves the gun and not an old spot.
		if (source->IsActive && !reaimed) {
			Coord const muzzle = source->Fire_Coord(0);
			if (muzzle != Get_Coord()) {
				Set_Coord(muzzle);
			}
		}
		if (!source->IsActive) {
			Delete_Me();
		}
	} else {
		Delete_Me();
	}

	if (!IsMarkedForDeletion && (!(Frame % Class->SpawnFrames) || (!(Frame % 3) && reaimed))) {
		int index = Frame % 500;

		Coord pos = Get_Coord();
		int dx = pos.X - SpawnCoord.X;
		int dz = pos.Z - SpawnCoord.Z;
		int dy = pos.Y - SpawnCoord.Y;
		int distsq = dx * dx + dy * dy + dz * dz;

		int divisor;
		if ((float)std::sqrt((double)distsq) < 200.0f) {
			divisor = 3;
		} else {
			divisor = 1;
		}

		int offset = (int)((double)(12 * SineTable[index]) / ((float)divisor * 3.0f));

		FacingType face = Facing_Between_Points(Get_Coord(), SpawnCoord);

		Coord spawn = Coord(SpawnCoord.X + offset * _FireStepX[face], SpawnCoord.Y + offset * _FireStepY[face], SpawnCoord.Z);

		Spawn_Held_Particle_Random(Get_Coord() + Coord(0, 0, 1), spawn, 4);
	}
}


/// <summary>
/// Handles the per-frame logic for a web particle system.
/// This routine drifts the system's particles along and, as each one expires,
/// spawns the successor particle its type calls for in its place.
/// </summary>
void ParticleSystemClass::Web_AI(void)
{
	int i;

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = SystemParticles.Count()-1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE) {
				Coord coord = spart->PositionCoord;
				ParticleTypeClass *next = ParticleTypes[spart->Class->NextParticle];
				Coord ncoord = coord + spart->Class->NextParticleOffset;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.Add(npart);
					npart->Speed = spart->Speed;
					npart->GasDrift = spart->GasDrift;
					npart->CreditHouse = spart->CreditHouse;
				}
			}
			spart->Delete_Me();
		} else {
			spart->Motion_AI();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for this particle system.
/// This routine hands the system over to the update handler for whatever behavior
/// its type calls for, ages the system, and retires it once its lifetime has run
/// out and the last of its particles is gone.
/// </summary>
void ParticleSystemClass::AI(void)
{
	switch (Class->BehavesLike) {
		case PSYS_BEHAVIOR_SMOKE:
			Smoke_AI();
			break;
		case PSYS_BEHAVIOR_GAS:
			Gas_AI();
			break;
		case PSYS_BEHAVIOR_WEAKGAS:
			Gas_AI();
			break;
		case PSYS_BEHAVIOR_FIRE:
			Fire_AI();
			break;
		case PSYS_BEHAVIOR_SPARK:
			Spark_AI();
			break;
		case PSYS_BEHAVIOR_RAILGUN:
			Railgun_AI();
			break;
		case PSYS_BEHAVIOR_WEB:
			Web_AI();
			break;
	}

	Lifetime--;
	if (Lifetime == 0) {
		Delete_Me();
	}
	if (IsActive && (IsMarkedForDeletion && SystemParticles.Count() == 0)) {
		Limbo();
		IsActive = false;
		ObjectsToDelete.Add(this);
	}
}


/// <summary>
/// Has this particle system finished its work?
/// A system is spent once it has been marked for deletion and the last of the
/// particles it was holding has died off.
/// </summary>
/// <returns>bool; Is the particle system spent?</returns>
bool ParticleSystemClass::Is_Inactive(void) const
{
	return(IsMarkedForDeletion && SystemParticles.Count() == 0);
}


/// <summary>
/// Determines which display layer this system is rendered in.
/// </summary>
/// <returns>Returns with the layer that this object should be drawn in.</returns>
LayerType ParticleSystemClass::In_Which_Layer(void) const
{
	return(LAYER_GROUND);
}


/// <summary>
/// Removes any reference this particle system has to the specified object.
/// This routine is called when an object is about to disappear, so that nothing
/// is left pointing at it. Losing the source object the system was attached to
/// also marks the system itself for deletion.
/// </summary>
/// <param name="target">The object that is going away.</param>
/// <param name="all">Is the object going away for good, as opposed to merely cloaking?</param>
void ParticleSystemClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	SystemParticles.Delete((ParticleClass *)target);
	if (target == Class) {
		Class = NULL;
	}
	if (target == Target) {
		Target = NULL;
	}
	if (target == Source) {
		IsMarkedForDeletion = true;
		Source = NULL;
	}
}


/// <summary>
/// Lists the members this particle system carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ParticleSystemClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(CoordOffset);
	stream.Serialize(SystemParticles);
	stream.Serialize(SpawnCoord);
	stream.Serialize(Source);
	stream.Serialize(Target);
	stream.Serialize(SpawnFrames);
	stream.Serialize(Lifetime);
	stream.Serialize(SparkSpawnFrames);
	stream.Serialize(SparkRadius);
	stream.Serialize(IsMarkedForDeletion);
	stream.Serialize(IsRandomSparkDirection);
}


/// <summary>
/// Adds this particle system's state to the running game checksum.
/// This routine is used by the multiplayer sync check to notice when two machines
/// have drifted out of step with each other.
/// </summary>
/// <param name="crc">The checksum engine to submit this object's data to.</param>
void ParticleSystemClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	for (int i = 0; i < SystemParticles.Count(); i++) {
		crc(SystemParticles[i]->Fetch_ID());
	}
	if (Source != NULL) {
		crc(Source->Fetch_ID());
	}
	if (Target != NULL) {
		crc(Target->Fetch_ID());
	}
	crc(SpawnFrames);
	crc(Lifetime);
}


/// <summary>
/// Fetches the class identifier for this object.
/// This routine is part of the persistence support. The save process records the
/// identifier so that the load process knows what kind of object to build.
/// </summary>
/// <param name="retval">Pointer to the class identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE ParticleSystemClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_ParticleSystemClass;
	return(S_OK);
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_PARTICLESYSTEM.</returns>
RTTIType ParticleSystemClass::Fetch_RTTI(void) const
{
	return(RTTI_PARTICLESYSTEM);
}


/// <summary>
/// Fetches the type object this particle system was created from.
/// </summary>
/// <returns>Returns with a pointer to the particle system type class object.</returns>
ObjectTypeClass const * ParticleSystemClass::Class_Of(void) const
{
	return(Class);
}


/***********************************************************************************************
 * GroundMarkSystem & Non-Sync Modern HD In-Motion VFX Implementation                          *
 *                                                                                             *
 *    Provides persistent fading vehicle tread/tire tracks, alternating infantry boot          *
 *    footprints, terrain dust clouds, heavy diesel exhaust plumes, and low-altitude           *
 *    rotorcraft ground/water wash ripples.                                                    *
 *                                                                                             *
 *    DETERMINISM INVARIANT: All state and random variation below are 100% client-visual       *
 *    only. Never touches Scen->RandomNumber, Create_ID(), or authoritative simulation         *
 *    object lists/CRCs.                                                                       *
 *=============================================================================================*/

GroundMarkEntry GroundMarkSystem::Marks[GroundMarkSystem::MAX_MARKS] = {};
int GroundMarkSystem::Head = 0;
static MechPrint::Profile _PrintProfiles[GroundMarkSystem::MAX_MARKS];
struct PrintStance { unsigned Raised = 0; int Seen = -1; MechPrint::Footfall Last; };
static std::unordered_map<int, PrintStance> _PrintStances;

namespace {

enum VisualPuffKind : uint8_t {
	VPUFF_DUST = 0,
	VPUFF_EXHAUST = 1,
	VPUFF_ROTOR_RING = 2,
	VPUFF_WATER_RIPPLE = 3,
	VPUFF_CLOD = 4,			// A clod of earth: falls under gravity, drawn small and dark like dust.
	VPUFF_MUZZLE = 5
};

struct VisualPuffEntry {
	float X;
	float Y;
	float Z;
	float VelX;
	float VelY;
	float VelZ;
	float StartRadius;
	float EndRadius;
	uint8_t R;
	uint8_t G;
	uint8_t B;
	uint8_t MaxAlpha;
	int16_t InitialLifetime;
	int16_t RemainingFrames;
	VisualPuffKind Kind;
	bool IsVehicleDust;
	bool Active;
};

static const int MAX_VISUAL_PUFFS = 2048;
static VisualPuffEntry _VisualPuffs[MAX_VISUAL_PUFFS] = {};
static int _VisualPuffHead = 0;
static bool _GpuDrawsVehicleDust = false;
static int _LastGroundMarkUpdateFrame = -1;
static float _SnowfallAge = 0.0f;		// Part of a tick by which falling snow has aged the tracks.
static uint32_t _VisualVfxRng = 0xA53C9E21u;

static inline int Vfx_Visual_Random(int range)
{
	if (range <= 1) return 0;
	_VisualVfxRng = _VisualVfxRng * 1664525u + 1013904223u;
	return static_cast<int>((_VisualVfxRng >> 8) % static_cast<uint32_t>(range));
}

static bool Vfx_Contains_Ignore_Case(char const * haystack, char const * needle)
{
	if (haystack == NULL || needle == NULL || *needle == '\0') return false;
	for (char const * h = haystack; *h != '\0'; ++h) {
		char const * p = h;
		char const * n = needle;
		while (*p != '\0' && *n != '\0' &&
		       std::tolower(static_cast<unsigned char>(*p)) == std::tolower(static_cast<unsigned char>(*n))) {
			++p;
			++n;
		}
		if (*n == '\0') return true;
	}
	return false;
}

static inline void Vfx_Unpack_Hicolor(uint16_t pixel, int & r, int & g, int & b)
{
	r = ((pixel >> DSurface::RedRight) << DSurface::RedLeft) & 0xFF;
	g = ((pixel >> DSurface::GreenRight) << DSurface::GreenLeft) & 0xFF;
	b = ((pixel >> DSurface::BlueRight) << DSurface::BlueLeft) & 0xFF;
}

static inline uint16_t Vfx_Blend_Hicolor(uint16_t dst_pixel, int src_r, int src_g, int src_b, int alpha_256)
{
	if (alpha_256 <= 0) return dst_pixel;
	if (alpha_256 >= 256) return static_cast<uint16_t>(DSurface::Build_Hicolor_Pixel(src_r, src_g, src_b));
	int dr, dg, db;
	Vfx_Unpack_Hicolor(dst_pixel, dr, dg, db);
	int inv = 256 - alpha_256;
	int nr = (dr * inv + src_r * alpha_256) >> 8;
	int ng = (dg * inv + src_g * alpha_256) >> 8;
	int nb = (db * inv + src_b * alpha_256) >> 8;
	return static_cast<uint16_t>(DSurface::Build_Hicolor_Pixel(nr, ng, nb));
}

static inline void Vfx_Blend_Pixel(void * buffer, int stride, Rect const & clip, int sx, int sy, int r, int g, int b, int alpha_256)
{
	if (alpha_256 <= 0) return;
	if (sx < clip.X || sx >= clip.X + clip.Width || sy < clip.Y || sy >= clip.Y + clip.Height) return;
	uint16_t * ptr = reinterpret_cast<uint16_t *>(static_cast<char *>(buffer) + sy * stride + sx * 2);
	*ptr = Vfx_Blend_Hicolor(*ptr, r, g, b, alpha_256);
}

static void Vfx_Draw_Blended_Segment(
	void * buffer, int stride, Rect const & clip,
	int x0, int y0, int x1, int y1,
	int r, int g, int b, int alpha_256, bool thick)
{
	if (alpha_256 <= 0) return;

	int min_x = std::min(x0, x1) - 1;
	int max_x = std::max(x0, x1) + 1;
	int min_y = std::min(y0, y1) - 1;
	int max_y = std::max(y0, y1) + 1;
	if (max_x < clip.X || min_x >= clip.X + clip.Width || max_y < clip.Y || min_y >= clip.Y + clip.Height) {
		return;
	}

	int dx = std::abs(x1 - x0);
	int sx = (x0 < x1) ? 1 : -1;
	int dy = -std::abs(y1 - y0);
	int sy = (y0 < y1) ? 1 : -1;
	int err = dx + dy;
	int steps = 0;

	for (;;) {
		Vfx_Blend_Pixel(buffer, stride, clip, x0, y0, r, g, b, alpha_256);
		if (thick) {
			int edge_alpha = (alpha_256 * 5) >> 3;
			if (dx >= -dy) {
				Vfx_Blend_Pixel(buffer, stride, clip, x0, y0 + 1, r, g, b, edge_alpha);
			} else {
				Vfx_Blend_Pixel(buffer, stride, clip, x0 + 1, y0, r, g, b, edge_alpha);
			}
		}
		if (x0 == x1 && y0 == y1) break;
		if (++steps > 32) break;
		int e2 = 2 * err;
		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

static void Vfx_Draw_Iso_Ring(
	void * buffer, int stride, Rect const & clip,
	int cx, int cy, int rx, int ry,
	int r, int g, int b, int alpha_256)
{
	if (alpha_256 <= 0 || rx <= 1 || ry <= 0) return;
	if (cx + rx < clip.X || cx - rx >= clip.X + clip.Width ||
	    cy + ry < clip.Y || cy - ry >= clip.Y + clip.Height) {
		return;
	}

	int samples = std::clamp((rx + ry) * 2, 16, 64);
	float step = 6.2831853f / static_cast<float>(samples);
	int last_x = -99999;
	int last_y = -99999;

	for (int i = 0; i < samples; i++) {
		float ang = static_cast<float>(i) * step;
		int px = cx + static_cast<int>(std::lround(std::cos(ang) * static_cast<float>(rx)));
		int py = cy + static_cast<int>(std::lround(std::sin(ang) * static_cast<float>(ry)));
		if (px != last_x || py != last_y) {
			Vfx_Blend_Pixel(buffer, stride, clip, px, py, r, g, b, alpha_256);
			Vfx_Blend_Pixel(buffer, stride, clip, px, py + 1, r, g, b, alpha_256 >> 1);
			last_x = px;
			last_y = py;
		}
	}
}

static void Vfx_Draw_Soft_Puff(
	void * buffer, int stride, Rect const & clip,
	int cx, int cy, int rad,
	int r, int g, int b, int peak_alpha_256)
{
	if (peak_alpha_256 <= 0 || rad <= 0) return;
	int ry = std::max(1, (rad * 4 + 2) / 5);
	if (cx + rad < clip.X || cx - rad >= clip.X + clip.Width ||
	    cy + ry < clip.Y || cy - ry >= clip.Y + clip.Height) {
		return;
	}

	int x_start = std::max(clip.X, cx - rad);
	int x_end = std::min(clip.X + clip.Width - 1, cx + rad);
	int y_start = std::max(clip.Y, cy - ry);
	int y_end = std::min(clip.Y + clip.Height - 1, cy + ry);

	int rad_sq = std::max(1, rad * rad);
	int ry_sq = std::max(1, ry * ry);

	for (int py = y_start; py <= y_end; py++) {
		int dy = py - cy;
		int dy_norm_256 = (dy * dy * 256) / ry_sq;
		if (dy_norm_256 >= 256) continue;

		uint16_t * row = reinterpret_cast<uint16_t *>(static_cast<char *>(buffer) + py * stride);
		for (int px = x_start; px <= x_end; px++) {
			int dx = px - cx;
			int d_norm_256 = dy_norm_256 + (dx * dx * 256) / rad_sq;
			if (d_norm_256 >= 256) continue;

			int falloff = 256 - d_norm_256;
			int local_alpha = (peak_alpha_256 * falloff * falloff) >> 16;
			if (local_alpha > 1) {
				row[px] = Vfx_Blend_Hicolor(row[px], r, g, b, local_alpha);
			}
		}
	}
}

/*
 * GPU world view (gpupost.h GpuPost_Fx_*): the same shapes recorded in tactical-view pixels on
 * the frames the GPU draws the world (the composite holds no ground to blend into then). (ox, oy)
 * is the view's origin on the composite; pixel centres are at +0.5. 8 bits per channel.
 */
/*
 * Depth for a track, tyre mark or footprint: the mark is a groove, so its wall on the sun's side lies in shadow and
 * the far wall catches the light. A dark line toward the sun and a light one away from it, each wall pixels from the
 * mark's middle, as strong as the mark and as square to the sun as the mark lies. The sun is the frame's sun shading
 * direction in ground axes (x right, y toward the viewer, the screen's down); without it a fixed key light from the
 * upper left, softer.
 */
/*
 * The ground is drawn darkened for the hour; the marks' colours are daylight colours, so they take the same share
 * (NightShade), or a groove's lit wall and a snow print shine at night. Set once per rendered frame.
 */
static float _GpuShade[3] = { 1.0f, 1.0f, 1.0f };

static void Vfx_Gpu_Update_Shade(void)
{
	float tint[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, _GpuShade);
}

/*
 * The depth of the ground (or the bridge deck) under the mark being drawn, at a view row: terrain art that stands in
 * front of the mark -- a bridge pier, a cliff, a head -- hides it, as it hides a unit. Rows further down the screen
 * are nearer, one step a pixel.
 */
static float _MarkDepth = GPU_FX_NO_DEPTH;
static float _MarkRow = 0.0f;

static float Vfx_Mark_Depth(float row)
{
	return((_MarkDepth == GPU_FX_NO_DEPTH) ? GPU_FX_NO_DEPTH : _MarkDepth - (row - _MarkRow));
}

static void Vfx_Set_Mark_Depth(Coord const & at, Point2D const & view, bool on_bridge, float margin)
{
	Cell const cell = at.As_Cell();
	int stored = 0;
	_MarkRow = static_cast<float>(view.Y);
	if (!on_bridge && GpuTerrain_Ground_Depth(cell.X, cell.Y, view.X, view.Y, &stored)) {
		_MarkDepth = static_cast<float>(stored) - margin;
	} else {
		_MarkDepth = 32768.0f - _MarkRow - static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z)) - margin;
	}
}

static void Vfx_Gpu_Groove(float sx, float sy, float ex, float ey, float a, float wall = 1.0f)
{
	float const dev = Dev_Look(DEVLOOK_RELIEF);
	float const lx = ex - sx;
	float const ly = ey - sy;
	float const len = std::sqrt(lx * lx + ly * ly);
	if (dev <= 0.0f || a <= 0.0f || len < 0.5f) return;
	GpuSunState sun;
	bool const lit = GpuSprite_Get_Sun(sun);
	float ux = lit ? sun.Ground[0] : -0.45f;
	float uy = lit ? sun.Ground[1] : -0.50f;
	float const ul = std::sqrt(ux * ux + uy * uy);
	if (ul < 0.05f) return;		// The sun straight overhead: no wall in shadow.
	ux /= ul;
	uy /= ul;
	float nx = -ly / len;
	float ny = lx / len;
	float side = nx * ux + ny * uy;
	if (side < 0.0f) {
		nx = -nx;
		ny = -ny;
		side = -side;
	}
	float const k = std::min(1.0f, side * 1.2f) * dev * (lit ? 1.0f : 0.6f);
	bool const snow = (Scen != NULL && Scen->Theater == THEATER_SNOW);
	float const dark = std::min(1.0f, a * 0.9f * k);
	float const light = std::min(1.0f, a * (snow ? 0.8f : 0.6f) * k);
	nx *= wall;
	ny *= wall;
	float const * const sh = _GpuShade;
	GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx + nx, sy + ny, ex + nx, ey + ny, 0.5f, 0.05f * sh[0], 0.045f * sh[1], 0.04f * sh[2], dark, dark, Vfx_Mark_Depth(sy + ny), Vfx_Mark_Depth(ey + ny));
	if (snow) {
		GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx - nx, sy - ny, ex - nx, ey - ny, 0.5f, 0.97f * sh[0], 0.98f * sh[1], 1.0f * sh[2], light, light, Vfx_Mark_Depth(sy - ny), Vfx_Mark_Depth(ey - ny));
	} else {
		GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx - nx, sy - ny, ex - nx, ey - ny, 0.5f, 0.80f * sh[0], 0.74f * sh[1], 0.62f * sh[2], light, light, Vfx_Mark_Depth(sy - ny), Vfx_Mark_Depth(ey - ny));
	}
}

static void Vfx_Gpu_Segment(float ox, float oy, int x0, int y0, int x1, int y1, int r, int g, int b, int alpha_256, bool thick)
{
	if (alpha_256 <= 0) return;
	int const adx = std::abs(x1 - x0);
	int const ady = std::abs(y1 - y0);
	int const major = std::max(adx, ady);
	float ex = static_cast<float>(x1);
	float ey = static_cast<float>(y1);
	if (major > 32) {
		// Vfx_Draw_Blended_Segment stops after 33 pixels.
		ex = static_cast<float>(x0) + static_cast<float>(x1 - x0) * 32.0f / static_cast<float>(major);
		ey = static_cast<float>(y0) + static_cast<float>(y1 - y0) * 32.0f / static_cast<float>(major);
	}
	float const sx = static_cast<float>(x0) - ox + 0.5f;
	float const sy = static_cast<float>(y0) - oy + 0.5f;
	ex += 0.5f - ox;
	ey += 0.5f - oy;
	float const a = static_cast<float>(std::min(alpha_256, 256)) / 256.0f;
	Vfx_Gpu_Groove(sx, sy, ex, ey, a);
	float const * const sh = _GpuShade;
	GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx, sy, ex, ey, 0.5f, r * sh[0] / 255.0f, g * sh[1] / 255.0f, b * sh[2] / 255.0f, a, a, Vfx_Mark_Depth(sy), Vfx_Mark_Depth(ey));
	if (thick) {
		// The edge pixel below (shallow) or to the right (steep) at five eighths.
		float const ea = static_cast<float>(std::min((alpha_256 * 5) >> 3, 256)) / 256.0f;
		float const offx = (adx >= ady) ? 0.0f : 1.0f;
		float const offy = (adx >= ady) ? 1.0f : 0.0f;
		GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx + offx, sy + offy, ex + offx, ey + offy, 0.5f, r * sh[0] / 255.0f, g * sh[1] / 255.0f, b * sh[2] / 255.0f, ea, ea, Vfx_Mark_Depth(sy + offy), Vfx_Mark_Depth(ey + offy));
	}
}

/*
 * One contact strip of a vehicle track: a band from (x0, y0) to (x1, y1) in composite pixels, half pixels either side
 * of that line, with its groove walls on the band's edges. A band wider than a line is pressed earth rather than a
 * stroke, so its middle is drawn up to 30% lighter than a one pixel mark.
 */
static void Vfx_Gpu_Band(float ox, float oy, float x0, float y0, float x1, float y1, float half, int r, int g, int b, int alpha_256)
{
	if (alpha_256 <= 0) return;
	half = std::max(half, 0.5f);
	float sx = x0 - ox + 0.5f;
	float sy = y0 - oy + 0.5f;
	float ex = x1 - ox + 0.5f;
	float ey = y1 - oy + 0.5f;
	float const a = static_cast<float>(std::min(alpha_256, 256)) / 256.0f;
	float const fill = a * std::clamp(1.15f - 0.3f * half, 0.7f, 1.0f);
	Vfx_Gpu_Groove(sx, sy, ex, ey, a, half);
	float const * const sh = _GpuShade;
	GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, sx, sy, ex, ey, half, r * sh[0] / 255.0f, g * sh[1] / 255.0f, b * sh[2] / 255.0f, fill, fill, Vfx_Mark_Depth(sy), Vfx_Mark_Depth(ey));
}

static void Vfx_Gpu_Iso_Ring(float ox, float oy, int cx, int cy, int rx, int ry, int r, int g, int b, int alpha_256)
{
	if (alpha_256 <= 0 || rx <= 1 || ry <= 0) return;
	float const x = static_cast<float>(cx) - ox + 0.5f;
	float const y = static_cast<float>(cy) - oy + 0.5f;
	float const * const sh = _GpuShade;
	float const night_a = NightShade::Alpha(NightShade::Luma(sh));
	float const cr = r * sh[0] / 255.0f;
	float const cg = g * sh[1] / 255.0f;
	float const cb = b * sh[2] / 255.0f;
	// The rim, and the pixel row below it at half strength.
	GpuPost_Fx_Outline(GPU_FX_GROUND, GPU_FX_ALPHA, x, y, static_cast<float>(rx), static_cast<float>(ry), cr, cg, cb, static_cast<float>(std::min(alpha_256, 256)) / 256.0f * night_a, _MarkDepth);
	GpuPost_Fx_Outline(GPU_FX_GROUND, GPU_FX_ALPHA, x, y + 1.0f, static_cast<float>(rx), static_cast<float>(ry), cr, cg, cb, static_cast<float>(std::min(alpha_256 >> 1, 256)) / 256.0f * night_a, _MarkDepth);
}

static void Vfx_Gpu_Soft_Puff(float ox, float oy, int cx, int cy, int rad, int r, int g, int b, int peak_alpha_256, float z = GPU_FX_NO_DEPTH)
{
	if (peak_alpha_256 <= 0 || rad <= 0) return;
	int const ry = std::max(1, (rad * 4 + 2) / 5);
	float const * const sh = _GpuShade;
	float const a = static_cast<float>(std::min(peak_alpha_256, 256)) / 256.0f * NightShade::Alpha(NightShade::Luma(sh));
	GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ALPHA, static_cast<float>(cx) - ox + 0.5f, static_cast<float>(cy) - oy + 0.5f,
		static_cast<float>(rad), static_cast<float>(ry), 2.0f, r * sh[0] / 255.0f, g * sh[1] / 255.0f, b * sh[2] / 255.0f, a, z);
}

/// GPU world view: true the first time this rendered frame (serial from gpupost.h), so a draw
/// called twice in one frame records once.
static bool Vfx_Gpu_First_Call(unsigned & last_serial)
{
	unsigned const serial = GpuPost_Fx_Serial();
	if (serial == last_serial) return false;
	last_serial = serial;
	return true;
}

static unsigned _GpuMarksSerial = 0;
static unsigned _GpuPuffsSerial = 0;

static void Vfx_Push_Puff(VisualPuffEntry const & entry)
{
	_VisualPuffs[_VisualPuffHead] = entry;
	_VisualPuffHead = (_VisualPuffHead + 1) % MAX_VISUAL_PUFFS;
}

static bool Vfx_Is_Cell_Revealed_For_Marks(Cell const & cell)
{
	if (!Map.In_Radar(cell)) return false;
	if (Debug_Map || Debug_Unshroud) return true;
	CellClass const * cellptr = &Map[EdgeScenery::Rim_Of(cell)];
	if (Scen != NULL && Scen->Special.IsFogOfWar) {
		return cellptr->IsFogVisible || cellptr->IsFogMapped;
	}
	return cellptr->IsVisible || cellptr->IsMapped;
}

static bool Vfx_Is_Cell_Actively_Visible(Cell const & cell)
{
	if (!Map.In_Radar(cell)) return false;
	if (Debug_Map || Debug_Unshroud) return true;
	CellClass const * cellptr = &Map[EdgeScenery::Rim_Of(cell)];
	if (Scen != NULL && Scen->Special.IsFogOfWar) {
		return cellptr->IsFogVisible;
	}
	return cellptr->IsVisible || cellptr->IsMapped;
}

// A ground offset in leptons carried to screen pixels by the 2:1 projection (Rectangular_To_Isometric), unrounded.
static inline void Vfx_Ground_To_Screen(float x, float y, float & sx, float & sy)
{
	sx = (x - y) * static_cast<float>(ISO_TILE_PIXEL_W / 2) / static_cast<float>(CELL_LEPTON);
	sy = (x + y) * static_cast<float>(ISO_TILE_PIXEL_H / 2) / static_cast<float>(CELL_LEPTON);
}

/*
 * A walker's footfall (MechPrint): each pad a band from its start along its own direction, (cx, cy) the footfall's
 * centre in composite pixels and radians the foot's facing (as the track marks take it).
 */
static void Vfx_Gpu_Mech_Print(float ox, float oy, float cx, float cy, float radians, int size, int r, int g, int b, int alpha_256, MechPrint::Profile profile, bool left)
{
	if (alpha_256 <= 0) return;
	MechPrint::Pad pads[MechPrint::MAX_PADS];
	int const count = MechPrint::Pads(size, pads, profile, left);
	for (int i = 0; i < count; i++) {
		MechPrint::Pad const & p = pads[i];
		float const fx = std::cos(radians), fy = -std::sin(radians);	// Facing on the ground.
		float const lx = fy, ly = -fx;									// One lepton to the foot's left (facing + 192).
		float const dx = fx * std::cos(p.Angle) + lx * std::sin(p.Angle);
		float const dy = fy * std::cos(p.Angle) + ly * std::sin(p.Angle);
		float sx, sy, ex, ey, nx, ny;
		Vfx_Ground_To_Screen(fx * p.Along + lx * p.Across, fy * p.Along + ly * p.Across, sx, sy);
		Vfx_Ground_To_Screen(dx * p.Length, dy * p.Length, ex, ey);
		Vfx_Ground_To_Screen(dy, -dx, nx, ny);		// One lepton across the pad.
		float const len = std::sqrt(ex * ex + ey * ey);
		float const half = (len > 0.0f) ? std::abs(ex * ny - ey * nx) / len * p.HalfWidth : p.HalfWidth;
		int const a = static_cast<int>(static_cast<float>(alpha_256) * p.Strength);
		float const x0 = cx + sx, y0 = cy + sy;
		if (p.Groove) {
			Vfx_Gpu_Band(ox, oy, x0, y0, x0 + ex, y0 + ey, half, r, g, b, a);
		} else {
			float const * const sh = _GpuShade;
			float const fa = static_cast<float>(std::min(a, 256)) / 256.0f;
			GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, x0 - ox + 0.5f, y0 - oy + 0.5f, x0 + ex - ox + 0.5f, y0 + ey - oy + 0.5f, std::max(half, 0.5f),
				r * sh[0] / 255.0f, g * sh[1] / 255.0f, b * sh[2] / 255.0f, fa, fa, Vfx_Mark_Depth(y0 - oy), Vfx_Mark_Depth(y0 + ey - oy));
		}
	}
}

// Gauges measured so far, by voxel body; each client measures its own model files.
static std::unordered_map<VoxelLibrary const *, TrackGauge> _TrackGauges;

// Gauges of the types whose models were seen. A model is only posed within the view, and a track must not change its width at the edge of it.
static std::unordered_map<TechnoTypeClass const *, TrackGauge> _ModelGauges;

static constexpr uint8_t TRACK_FLAG_TRACKED    = 1u << 0;
static constexpr uint8_t TRACK_FLAG_HARD       = 1u << 1;
static constexpr uint8_t TRACK_FLAG_BRIDGE     = 1u << 2;
static constexpr uint8_t TRACK_FLAG_START_HARD = 1u << 3;

struct TrackPrevState {
	Coord Location;
	Dir256 Facing;
	int LastFrame;
	int Slot;
	unsigned int Serial;
	float AccumDist;
	float PrevDx;
	float PrevDy;
	TrackGauge Gauge;
	Coord LatestLocation;
	Dir256 LatestFacing;
	int LatestLifetime;
	int LastRamp;
	int LastHeight;
	uint8_t LastSurface;
	uint8_t Seed;
	bool OnBridge;
	bool HasSlot;
	bool IsTracked;
	bool HasPending;
};

static std::unordered_map<int, TrackPrevState> _TrackPrev;
static unsigned int _NextTrackSerial = 0;

static uint8_t Track_Seed_Byte(int vehicle_id)
{
	uint32_t const h = static_cast<uint32_t>(vehicle_id) * 2654435761u;
	return static_cast<uint8_t>(((h >> 24) ^ (h >> 16)) & 0xFFu);
}

static uint8_t Track_Surface_Kind(CellClass const & cellptr, bool on_bridge, bool snow_theater)
{
	if (on_bridge || Overlay_Is_Any_Low_Bridge(cellptr.Overlay) || Low_Bridge_End_Index(cellptr.Overlay) > 0) {
		return TrackMath::SURFACE_BRIDGE;
	}
	LandType const land = cellptr.Land_Type();
	if (land == LAND_ROAD || land == LAND_RAILROAD) {
		return TrackMath::SURFACE_PAVED;
	}
	return snow_theater ? TrackMath::SURFACE_SNOW : TrackMath::SURFACE_SOIL;
}

static double Track_Ground_Z(double cx, double cy, bool on_bridge, double fallback_z, bool & out_on_slope)
{
	Cell const cell(
		static_cast<short>(std::floor(cx / TrackMath::CELL_LEPTON_D)),
		static_cast<short>(std::floor(cy / TrackMath::CELL_LEPTON_D)));
	if (!Map.In_Radar(cell)) {
		out_on_slope = false;
		return fallback_z;
	}
	CellClass const & cellptr = Map[cell];
	Coord const at(static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(cy)), 0);
	if (on_bridge) {
		out_on_slope = false;
		if (cellptr.IsUnderBridge) {
			return static_cast<double>(Map.Get_Height_GL(at) + cellptr.Bridge_Height_Leptons(at));
		}
		return fallback_z;
	}
	double gz = static_cast<double>(Map.Get_Height_GL(at));
	bool const soft_meshed = GpuTerrain_Soft_Cell_Meshed(cell.X, cell.Y);
	if (soft_meshed) {
		gz += static_cast<double>(GpuTerrain_Soft_Delta_Levels(at.X, at.Y)) * TrackMath::LEVEL_LEPTON_D;
	}
	int const low_lift = (Overlay_Is_Any_Low_Bridge(cellptr.Overlay) || Low_Bridge_End_Index(cellptr.Overlay) > 0)
		? LowBridge3D::Lift_Leptons(cellptr, at.X & 0xFF, at.Y & 0xFF)
		: 0;
	gz += static_cast<double>(low_lift);
	if (std::fabs(gz - fallback_z) > TrackMath::MAX_DROP_LEPTONS) {
		out_on_slope = false;
		return fallback_z;
	}
	out_on_slope = (cellptr.Ramp != 0) || soft_meshed || (low_lift > 0);
	return gz;
}

struct TrackStripCache {
	double X[4];
	double Y[4];
	double Wz[4];
	float U[4];
	uint16_t TileDepthAbs[4];
	uint8_t OnSlope[4];
	uint8_t HaveTileDepth[4];
	bool Valid;
};

struct TrackMarkCache {
	unsigned int Serial;
	uint32_t GroundRev;
	uint8_t Flags;		// bit 0: SoftMeshActive, bit 1: SnowDisp, bit 2: OnBridge, bit 3: HasSegment
	TrackStripCache Strip[2];
};

static TrackMarkCache _TrackCache[GroundMarkSystem::MAX_MARKS] = {};

static void Commit_Track_Segment(
	int vehicle_id, TrackPrevState & prev, Coord const & stamped, Dir256 facing,
	TrackGauge const & gauge, int lifetime, bool on_bridge, uint8_t surf, bool is_tracked,
	int ramp, int height, int stamp_frame)
{
	float const dx = static_cast<float>(stamped.X - prev.Location.X);
	float const dy = static_cast<float>(stamped.Y - prev.Location.Y);
	float const dist = std::hypot(dx, dy);
	int const turn = TrackMath::Abs_Turn_Dir256(static_cast<int>(prev.Facing), static_cast<int>(facing));
	float const seg_len = std::max(dist, TrackMath::Pivot_Arc_Leptons(turn, gauge.Left, gauge.Right));

	int const slot = GroundMarkSystem::Head;
	unsigned int serial = ++_NextTrackSerial;
	if (serial == 0) serial = ++_NextTrackSerial;

	bool joined_from = false;
	if (prev.HasSlot && prev.Slot >= 0 && prev.Slot < GroundMarkSystem::MAX_MARKS) {
		GroundMarkEntry & prev_entry = GroundMarkSystem::Marks[prev.Slot];
		if (prev_entry.Active && prev_entry.Type == GROUND_MARK_TRACK && prev_entry.Serial == prev.Serial) {
			prev_entry.JoinedTo = true;
			joined_from = true;
		}
	}

	uint8_t flags = 0;
	if (is_tracked) flags |= TRACK_FLAG_TRACKED;
	if (surf == TrackMath::SURFACE_PAVED || surf == TrackMath::SURFACE_BRIDGE) flags |= TRACK_FLAG_HARD;
	if (on_bridge) flags |= TRACK_FLAG_BRIDGE;
	if (prev.LastSurface == TrackMath::SURFACE_PAVED || prev.LastSurface == TrackMath::SURFACE_BRIDGE) flags |= TRACK_FLAG_START_HARD;

	GroundMarkEntry & entry = GroundMarkSystem::Marks[slot];
	entry.Location = stamped;
	entry.StartLocation = prev.Location;
	entry.Facing = facing;
	entry.StartFacing = prev.Facing;
	entry.Serial = serial;
	entry.Type = GROUND_MARK_TRACK;
	entry.InitialLifetime = lifetime;
	entry.RemainingFrames = lifetime;
	entry.Width = gauge.Contact;
	entry.Gauge = gauge;
	entry.StartDist = prev.AccumDist;
	entry.EndDist = prev.AccumDist + seg_len;
	entry.VehicleID = vehicle_id;
	entry.TrackFlags = flags;
	entry.TrackSeed = prev.Seed;
	entry.LeftFoot = false;
	entry.HasSegment = true;
	entry.JoinedFrom = joined_from;
	entry.JoinedTo = false;
	entry.Active = true;
	_TrackCache[slot].Serial = 0u;
	_TrackCache[slot].Strip[0].Valid = false;
	_TrackCache[slot].Strip[1].Valid = false;

	GroundMarkSystem::Head = (slot + 1) % GroundMarkSystem::MAX_MARKS;
	prev.Location = stamped;
	prev.Facing = facing;
	prev.LastFrame = stamp_frame;
	prev.Slot = slot;
	prev.Serial = serial;
	prev.AccumDist += seg_len;
	prev.PrevDx = (dist >= 1.0f) ? dx : 0.0f;
	prev.PrevDy = (dist >= 1.0f) ? dy : 0.0f;
	prev.Gauge = gauge;
	prev.LatestLocation = stamped;
	prev.LatestFacing = facing;
	prev.LatestLifetime = lifetime;
	prev.LastRamp = ramp;
	prev.LastHeight = height;
	prev.LastSurface = surf;
	prev.OnBridge = on_bridge;
	prev.HasSlot = true;
	prev.IsTracked = is_tracked;
	prev.HasPending = false;
}

static void Commit_Pending_Track_Tail(int vehicle_id, TrackPrevState & prev)
{
	if (!prev.HasPending || prev.LatestLifetime <= 0) {
		prev.HasPending = false;
		return;
	}
	float const dx = static_cast<float>(prev.LatestLocation.X - prev.Location.X);
	float const dy = static_cast<float>(prev.LatestLocation.Y - prev.Location.Y);
	float const dist_sq = dx * dx + dy * dy;
	int const pending_turn = TrackMath::Abs_Turn_Dir256(static_cast<int>(prev.Facing), static_cast<int>(prev.LatestFacing));
	bool const pending_pivot = prev.IsTracked && (prev.Gauge.Left != prev.Gauge.Right) && (pending_turn >= 4);
	if ((!pending_pivot && dist_sq < TrackMath::STOP_COMMIT_LEPTONS * TrackMath::STOP_COMMIT_LEPTONS) ||
	    dist_sq > TrackMath::MAX_CHAIN_LEPTONS * TrackMath::MAX_CHAIN_LEPTONS) {
		prev.HasPending = false;
		return;
	}
	if (prev.HasSlot && TrackMath::Is_Reversal(prev.PrevDx, prev.PrevDy, dx, dy)) {
		prev.HasPending = false;
		return;
	}
	Cell const cell = prev.LatestLocation.As_Cell();
	if (!Map.In_Radar(cell)) {
		prev.HasPending = false;
		return;
	}
	CellClass const & cellptr = Map[cell];
	bool const snow_theater = (Scen != NULL && Scen->Theater == THEATER_SNOW);
	uint8_t const surf = Track_Surface_Kind(cellptr, prev.OnBridge, snow_theater);
	Commit_Track_Segment(
		vehicle_id, prev, prev.LatestLocation, prev.LatestFacing,
		prev.Gauge, prev.LatestLifetime, prev.OnBridge, surf, prev.IsTracked,
		cellptr.Ramp, cellptr.Height, prev.LastFrame);
}

struct TrackStripDraw {
	double C0X, C0Y, C0Z, Rad0;
	double C1X, C1Y, C1Z, Rad1;
	float StartDist, EndDist;
	float OffsetLeptons, ContactLeptons;
	float StartAlpha, EndAlpha;
	float StartRelief, EndRelief;
	float TrackAge;
	float Seed;
	float Wetness;
	float SunX, SunY;
	float BaseR, BaseG, BaseB;
	float NightLuma;
	bool JoinStart;
	bool JoinEnd;
	bool IsTracked;
	bool IsHard;
	bool IsSnow;
	bool OnBridge;
	int Quality;
	int ViewW, ViewH;
	double TacX, TacY;
};

static void Vfx_Gpu_Track_Strip(TrackStripDraw const & d, TrackStripCache * cache = nullptr)
{
	if ((d.StartAlpha <= 0.004f && d.EndAlpha <= 0.004f) || d.Quality == TrackMath::QUALITY_OFF) return;
	bool const snow_disp = d.IsSnow && !d.IsHard && d.Quality == TrackMath::QUALITY_HIGH;
	int const tac_y_int = static_cast<int>(d.TacY);

	TrackMath::StripGroundCorners g;
	float vx[4], vy[4], z_direct[4], z_cfx[4];
	float min_x = 1.0e9f, max_x = -1.0e9f, min_y = 1.0e9f, max_y = -1.0e9f;
	bool const cache_hit = (cache != nullptr && cache->Valid);
	if (cache_hit) {
		for (int k = 0; k < 4; ++k) {
			TrackMath::Project_World(cache->X[k], cache->Y[k], cache->Wz[k], d.TacX, d.TacY, vx[k], vy[k]);
			min_x = std::min(min_x, vx[k]);
			max_x = std::max(max_x, vx[k]);
			min_y = std::min(min_y, vy[k]);
			max_y = std::max(max_y, vy[k]);

			double const gy0 = TrackMath::Ground_Row_At_Zero(cache->X[k], cache->Y[k], d.TacY);
			bool const have_tile_depth = cache->HaveTileDepth[k] != 0u;
			int const stored_z = have_tile_depth ? ((static_cast<int>(cache->TileDepthAbs[k]) + tac_y_int) & 0xFFFF) : 0;
			float const margin = (cache->OnSlope[k] != 0u) ? TrackMath::DEPTH_MARGIN_SLOPE : TrackMath::DEPTH_MARGIN_FLAT;
			z_direct[k] = TrackMath::Corner_Depth_Direct(gy0, have_tile_depth, stored_z, margin);
			z_cfx[k] = TrackMath::Corner_Depth_Cfx_Offset(z_direct[k], vy[k]);
		}
	} else {
		g = TrackMath::Build_Strip_Ground(
			d.C0X, d.C0Y, d.Rad0, d.C1X, d.C1Y, d.Rad1, d.OffsetLeptons, d.ContactLeptons, snow_disp);
		for (int k = 0; k < 4; ++k) {
			double const fallback_z = (k < 2) ? d.C0Z : d.C1Z;
			bool on_slope = false;
			double const wz = Track_Ground_Z(g.X[k], g.Y[k], d.OnBridge, fallback_z, on_slope);
			TrackMath::Project_World(g.X[k], g.Y[k], wz, d.TacX, d.TacY, vx[k], vy[k]);
			min_x = std::min(min_x, vx[k]);
			max_x = std::max(max_x, vx[k]);
			min_y = std::min(min_y, vy[k]);
			max_y = std::max(max_y, vy[k]);

			double const gy0 = TrackMath::Ground_Row_At_Zero(g.X[k], g.Y[k], d.TacY);
			bool have_tile_depth = false;
			int stored_z = 0;
			if (!d.OnBridge) {
				Cell const cc(
					static_cast<short>(std::floor(g.X[k] / TrackMath::CELL_LEPTON_D)),
					static_cast<short>(std::floor(g.Y[k] / TrackMath::CELL_LEPTON_D)));
				if (Map.In_Radar(cc) && !GpuTerrain_Soft_Cell_Meshed(cc.X, cc.Y)) {
					have_tile_depth = GpuTerrain_Ground_Depth(
						cc.X, cc.Y,
						static_cast<int>(std::floor(vx[k])),
						static_cast<int>(std::floor(vy[k])),
						&stored_z);
				}
			}
			float const margin = on_slope ? TrackMath::DEPTH_MARGIN_SLOPE : TrackMath::DEPTH_MARGIN_FLAT;
			z_direct[k] = TrackMath::Corner_Depth_Direct(gy0, have_tile_depth, stored_z, margin);
			z_cfx[k] = TrackMath::Corner_Depth_Cfx_Offset(z_direct[k], vy[k]);
			if (cache != nullptr) {
				cache->X[k] = g.X[k];
				cache->Y[k] = g.Y[k];
				cache->Wz[k] = wz;
				cache->U[k] = g.U[k];
				cache->OnSlope[k] = on_slope ? 1u : 0u;
				cache->HaveTileDepth[k] = have_tile_depth ? 1u : 0u;
				// Camera-invariant tile depth: GpuTerrain_Ground_Depth shifts +TacPixelY mod 65536.
				cache->TileDepthAbs[k] = have_tile_depth ? static_cast<uint16_t>((stored_z - tac_y_int) & 0xFFFF) : uint16_t(0u);
			}
		}
		if (cache != nullptr) {
			cache->Valid = true;
		}
	}
	float const (&u_coords)[4] = cache_hit ? cache->U : g.U;

	if (max_x < -48.0f || min_x > static_cast<float>(d.ViewW) + 48.0f ||
	    max_y < -48.0f || min_y > static_cast<float>(d.ViewH) + 48.0f) {
		return;
	}

	float const sun0 = TrackMath::Sun_Across(d.Rad0, d.SunX, d.SunY);
	float const sun1 = TrackMath::Sun_Across(d.Rad1, d.SunX, d.SunY);
	float const end_t[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

	if (d.Quality == TrackMath::QUALITY_HIGH && GpuCfx_Recording() && GpuCfx_Can_Record(1)) {
		float const v_dist[4] = { d.StartDist, d.StartDist, d.EndDist, d.EndDist };
		float const sun_ac[4] = { sun0, sun0, sun1, sun1 };
		float const relief_c[4] = { d.StartRelief, d.StartRelief, d.EndRelief, d.EndRelief };
		float const alpha_c[4] = { d.StartAlpha, d.StartAlpha, d.EndAlpha, d.EndAlpha };
		float const aux_t = snow_disp ? TrackMath::Turn_Plow_Bias(d.Rad0, d.Rad1) : d.Wetness;
		int flags = 0;
		if (d.IsTracked) flags |= 1;
		if (d.JoinStart) flags |= 2;
		if (d.JoinEnd)   flags |= 4;
		if (snow_disp)   flags |= 8;
		if (d.IsHard)    flags |= 16;

		GpuCfxCorner corners[4];
		for (int k = 0; k < 4; ++k) {
			corners[k].X = vx[k];
			corners[k].Y = vy[k];
			corners[k].Z = z_cfx[k];
			corners[k].T0[0] = u_coords[k];
			corners[k].T0[1] = v_dist[k];
			corners[k].T0[2] = d.TrackAge;
			corners[k].T0[3] = end_t[k];
			corners[k].T1[0] = d.Seed;
			corners[k].T1[1] = static_cast<float>(flags) + 0.5f;
			corners[k].T1[2] = aux_t;
			corners[k].T2[0] = sun_ac[k];
			corners[k].T2[1] = relief_c[k];
			corners[k].T2[2] = d.NightLuma;
			corners[k].Rgba[0] = d.BaseR;
			corners[k].Rgba[1] = d.BaseG;
			corners[k].Rgba[2] = d.BaseB;
			corners[k].Rgba[3] = alpha_c[k];
		}
		GpuCfx_Corners(GPU_CFX_GROUND, GPU_CFX_ALPHA, GPU_CFX_TRACK, corners);
		return;
	}

	int sflags = 0;
	if (d.JoinStart) sflags |= 1;
	if (d.JoinEnd)   sflags |= 2;
	if (d.IsSnow)    sflags |= 4;
	float const r0 = d.StartRelief * d.NightLuma;
	float const r1 = d.EndRelief * d.NightLuma;
	float const sun_scaled[4] = { sun0 * r0, sun0 * r0, sun1 * r1, sun1 * r1 };
	float const drifted = snow_disp ? TrackMath::PLAIN_SNOW_ALPHA * std::clamp((1.0f - d.TrackAge) / (1.0f - TrackMath::HOLD_SHARE), 0.0f, 1.0f) : 1.0f;
	float const avg_alpha = 0.5f * (d.StartAlpha + d.EndAlpha) * drifted;
	GpuPost_Fx_Ribbon(
		GPU_FX_GROUND, GPU_FX_ALPHA,
		vx, vy, u_coords, end_t,
		static_cast<float>(sflags) + 0.5f,
		sun_scaled, z_direct,
		d.BaseR, d.BaseG, d.BaseB, avg_alpha);
}

/*
 * Finds where a voxel body meets the ground: the lowest voxel of every column (first animation frame applied), the
 * rows of those within half a voxel of the ground counted across the hull, and the outermost well filled runs of rows
 * on either side taken as the wheels or treads. False when the body is empty. One voxel-space unit is one screen pixel
 * across, which is CELL_LEPTON / (ISO_TILE_PIXEL_W / 2 * sqrt 2) leptons on the ground.
 * modernization/docs/_triage/s22-work/tracks/make_proof.py repeats this offline.
 */
static bool Measure_Track_Gauge(VoxelDataStruct const & voxel, TrackGauge & gauge)
{
	VoxelLibrary * voxlib = voxel.VoxLib;
	if (voxlib == NULL || voxlib->Load_Failed()) return false;
	MotionLibrary const * motlib = voxel.MotLib;
	if (motlib != NULL && (motlib->Load_Failed() || motlib->Get_Frame_Count() <= 0)) {
		motlib = NULL;
	}

	struct Bottom {
		float Y;
		float Z;
	};
	std::vector<Bottom> bottoms;
	float size_y = 0.0f;
	float size_z = 0.0f;
	for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
		VoxelLibrary::LayerInfoStruct const & info = voxlib->Get_Layer_Info(layer, 0);
		if (info.XSize == 0 || info.YSize == 0 || info.ZSize == 0 || info.StartOffset == NULL || info.DataOffset == NULL) continue;
		Matrix3D mtx(true);
		if (motlib != NULL && static_cast<int>(layer) < motlib->Get_Layer_Count()) {
			mtx = motlib->Get_Layer_Matrix(layer, 0);
		}
		Vector3 const lo = info.BoxCorner[2];
		Vector3 const hi = info.BoxCorner[4];
		float const vx = (hi.X - lo.X) / info.XSize;
		float const vy = (hi.Y - lo.Y) / info.YSize;
		float const vz = (hi.Z - lo.Z) / info.ZSize;
		size_y = std::max(size_y, vy);
		size_z = std::max(size_z, vz);
		int32_t const * starts = reinterpret_cast<int32_t const *>(info.StartOffset);
		for (int column = 0; column < info.XSize * info.YSize; column++) {
			if (starts[column] < 0) continue;
			// Spans are (skip, count, count colour and normal pairs, count), bottom up.
			unsigned char const * span = info.DataOffset + starts[column];
			int z = 0;
			bool found = false;
			for (int guard = 0; guard <= info.ZSize && z < info.ZSize; guard++) {
				z += span[0];
				if (span[1] != 0) {
					found = true;
					break;
				}
				span += 3;
			}
			if (!found || z >= info.ZSize) continue;
			int const x = column % info.XSize;
			int const y = column / info.XSize;
			Vector3 const p = mtx * Vector3(lo.X + (x + 0.5f) * vx, lo.Y + (y + 0.5f) * vy, lo.Z + (z + 0.5f) * vz);
			bottoms.push_back({ p.Y, p.Z });
		}
	}
	if (bottoms.size() < 8 || size_y < 0.01f) return false;

	std::vector<float> heights;
	heights.reserve(bottoms.size());
	float hull_lo = bottoms[0].Y;
	float hull_hi = bottoms[0].Y;
	for (Bottom const & b : bottoms) {
		heights.push_back(b.Z);
		hull_lo = std::min(hull_lo, b.Y);
		hull_hi = std::max(hull_hi, b.Y);
	}
	// The eighth lowest, so that a stray low voxel does not set the ground.
	std::nth_element(heights.begin(), heights.begin() + 7, heights.end());
	float const ground = heights[7] + 0.5f * size_z;

	float row_base = hull_hi;
	for (Bottom const & b : bottoms) {
		if (b.Z <= ground) row_base = std::min(row_base, b.Y);
	}
	int const MAX_ROWS = 128;
	auto const row_of = [&](Bottom const & b) {
		return static_cast<int>(std::floor((b.Y - row_base) / size_y + 0.5f));
	};
	int rows[MAX_ROWS] = {};
	for (Bottom const & b : bottoms) {
		int const row = row_of(b);
		if (b.Z <= ground && row >= 0 && row < MAX_ROWS) rows[row]++;
	}
	int busiest = 0;
	for (int row = 0; row < MAX_ROWS; row++) {
		busiest = std::max(busiest, rows[row]);
	}
	int const need = std::max(2, (busiest + 2) / 3);
	int first = -1;
	int last = -1;
	for (int row = 0; row < MAX_ROWS; row++) {
		if (rows[row] >= need) {
			if (first < 0) first = row;
			last = row;
		}
	}
	if (first < 0) return false;

	int right_end = first;
	while (right_end < last && rows[right_end + 1] >= need) right_end++;
	int left_begin = last;
	while (left_begin > first && rows[left_begin - 1] >= need) left_begin--;
	if (right_end >= left_begin) {
		int const span = last - first + 1;
		if (span * size_y * 2.0f <= hull_hi - hull_lo + size_y) {
			// One narrow strip on the centre line (a bike): a single track.
			right_end = last;
			left_begin = first;
		} else {
			// One flat run across the hull: its outer quarters.
			int const quarter = std::max(1, span / 4);
			right_end = first + quarter - 1;
			left_begin = last - quarter + 1;
		}
	}

	auto const strip = [&](int from, int to, float & middle, float & width) {
		float lo = hull_hi;
		float hi = hull_lo;
		for (Bottom const & b : bottoms) {
			int const row = row_of(b);
			if (b.Z > ground || row < from || row > to || rows[row] < need) continue;
			lo = std::min(lo, b.Y);
			hi = std::max(hi, b.Y);
		}
		middle = (lo + hi) * 0.5f;
		width = hi - lo + size_y;
	};
	float right_middle = 0.0f;
	float right_width = 0.0f;
	float left_middle = 0.0f;
	float left_width = 0.0f;
	strip(first, right_end, right_middle, right_width);
	strip(left_begin, last, left_middle, left_width);

	float const leptons = static_cast<float>(CELL_LEPTON) / (static_cast<float>(ISO_TILE_PIXEL_W / 2) * std::sqrt(2.0f));
	gauge.Left = static_cast<short>(std::clamp(static_cast<int>(std::lround(left_middle * leptons)), -256, 256));
	gauge.Right = static_cast<short>(std::clamp(static_cast<int>(std::lround(right_middle * leptons)), -256, 256));
	gauge.Contact = static_cast<short>(std::clamp(static_cast<int>(std::lround((left_width + right_width) * 0.5f * leptons)), 8, 96));
	return true;
}

// The widths drive.cpp used before gauges were measured; kept for a vehicle drawn without a voxel.
static TrackGauge Fixed_Track_Gauge(TechnoClass const * vehicle)
{
	int width = 14;
	if (Is_Heavy_Vehicle(vehicle)) {
		width = 18;
		if (vehicle->RTTI == RTTI_UNIT) {
			UnitType const type = static_cast<UnitClass const *>(vehicle)->Class->HeapID;
			if (type == UNIT_4TNK || type == UNIT_HMEC || type == UNIT_MCV || type == UNIT_HARV || type == UNIT_WEED ||
			    type == UNIT_MOBWARG || type == UNIT_MOBWARN) {
				width = 20;
			}
		}
	} else if (vehicle != NULL && vehicle->RTTI == RTTI_UNIT) {
		UnitType const type = static_cast<UnitClass const *>(vehicle)->Class->HeapID;
		if (type == UNIT_BIKE || type == UNIT_BGGY || type == UNIT_JEEP || type == UNIT_CAR || type == UNIT_PICK) {
			width = 10;
		}
	}
	TrackGauge gauge;
	gauge.Left = static_cast<short>(width * 4);
	gauge.Right = static_cast<short>(-width * 4);
	gauge.Contact = static_cast<short>(width >= 16 ? 15 : 8);
	return gauge;
}

} // anonymous namespace


void GroundMarkSystem::Clear(void)
{
	_LastGroundMarkUpdateFrame = -1;
	_SnowfallAge = 0.0f;
	std::memset(Marks, 0, sizeof(Marks));
	std::memset(_TrackCache, 0, sizeof(_TrackCache));
	Head = 0;
	std::memset(_VisualPuffs, 0, sizeof(_VisualPuffs));
	_VisualPuffHead = 0;
	_GpuDrawsVehicleDust = false;
	_TrackGauges.clear();
	_ModelGauges.clear();
	_TrackPrev.clear();
	_PrintStances.clear();
	_NextTrackSerial = 0;
}


TrackGauge GroundMarkSystem::Track_Gauge(TechnoClass const * vehicle)
{
	if (vehicle == NULL) {
		return Fixed_Track_Gauge(vehicle);
	}
	int ml = 0, mr = 0, mc = 0;
	if (Vehicle3D::Track_Gauge(*vehicle, ml, mr, mc)) {
		TrackGauge g;
		g.Left = static_cast<short>(ml);
		g.Right = static_cast<short>(mr);
		g.Contact = static_cast<short>(mc);
		_ModelGauges[vehicle->TClass] = g;
		return g;
	}
	auto const seen = _ModelGauges.find(vehicle->TClass);
	if (seen != _ModelGauges.end()) return seen->second;
	if (vehicle->TClass == NULL || !vehicle->TClass->IsVoxel || vehicle->TClass->Voxel.VoxLib == NULL) {
		return Fixed_Track_Gauge(vehicle);
	}
	VoxelLibrary const * key = vehicle->TClass->Voxel.VoxLib;
	auto const known = _TrackGauges.find(key);
	if (known != _TrackGauges.end()) return known->second;
	TrackGauge gauge;
	if (!Measure_Track_Gauge(vehicle->TClass->Voxel, gauge)) {
		gauge = Fixed_Track_Gauge(vehicle);
	}
	_TrackGauges.emplace(key, gauge);
	return gauge;
}


// A shore piece is beach to the rules in every part, also where its picture is water: nothing is pressed into that.
static bool Is_Mark_Under_Water(Coord const & at, LandType land)
{
	return land == LAND_WATER || GpuTerrain_Water_Share_At(at.X, at.Y) > 0.5f;
}


void GroundMarkSystem::Add_Track(Coord const & coord, Dir256 facing, TrackGauge const & gauge, int lifetime, int vehicle_id, bool is_tracked)
{
	if (lifetime <= 0) return;

	Cell cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) {
		if (vehicle_id >= 0) {
			auto const it = _TrackPrev.find(vehicle_id);
			if (it != _TrackPrev.end()) {
				Commit_Pending_Track_Tail(vehicle_id, it->second);
				_TrackPrev.erase(it);
			}
		}
		return;
	}

	CellClass const * cellptr = &Map[cell];
	int ground_z = Map.Get_Height_GL(coord);
	bool on_bridge = cellptr->IsUnderBridge && (coord.Z >= ground_z + (cellptr->Bridge_Height_Leptons(coord) / 2));

	LandType const land = cellptr->Land_Type();
	if (TrackMath::Cell_Blocks_Tracks(on_bridge, Is_Mark_Under_Water(coord, land), land == LAND_TUNNEL, land == LAND_ROCK, cellptr->Is_Tile_Cliff(), cellptr->Ramp)) {
		if (vehicle_id >= 0) {
			auto const it = _TrackPrev.find(vehicle_id);
			if (it != _TrackPrev.end()) {
				Commit_Pending_Track_Tail(vehicle_id, it->second);
				_TrackPrev.erase(it);
			}
		}
		return;
	}

	bool const snow_theater = (Scen != NULL && Scen->Theater == THEATER_SNOW);
	uint8_t const surf = Track_Surface_Kind(*cellptr, on_bridge, snow_theater);

	Coord stamped = coord;
	if (!on_bridge) {
		bool dummy_slope = false;
		stamped.Z = static_cast<int>(std::lround(Track_Ground_Z(static_cast<double>(coord.X), static_cast<double>(coord.Y), false, static_cast<double>(ground_z), dummy_slope)));
	}

	if (vehicle_id < 0) {
		uint8_t flags = 0;
		if (is_tracked) flags |= TRACK_FLAG_TRACKED;
		if (surf == TrackMath::SURFACE_PAVED || surf == TrackMath::SURFACE_BRIDGE) flags |= TRACK_FLAG_HARD;
		if (on_bridge) flags |= TRACK_FLAG_BRIDGE;

		GroundMarkEntry & entry = Marks[Head];
		entry.Location = stamped;
		entry.StartLocation = stamped;
		entry.Facing = facing;
		entry.StartFacing = facing;
		entry.Serial = ++_NextTrackSerial;
		if (entry.Serial == 0) entry.Serial = ++_NextTrackSerial;
		entry.Type = GROUND_MARK_TRACK;
		entry.InitialLifetime = lifetime;
		entry.RemainingFrames = lifetime;
		entry.Width = gauge.Contact;
		entry.Gauge = gauge;
		entry.StartDist = 0.0f;
		entry.EndDist = 52.0f;
		entry.VehicleID = -1;
		entry.TrackFlags = flags;
		entry.TrackSeed = 0;
		entry.LeftFoot = false;
		entry.HasSegment = false;
		entry.JoinedFrom = false;
		entry.JoinedTo = false;
		entry.Active = true;
		Head = (Head + 1) % MAX_MARKS;
		return;
	}

	auto const make_fresh = [&]() -> TrackPrevState {
		TrackPrevState st{};
		st.Location = stamped;
		st.Facing = facing;
		st.LastFrame = Frame;
		st.Slot = -1;
		st.Serial = 0;
		st.AccumDist = 0.0f;
		st.PrevDx = 0.0f;
		st.PrevDy = 0.0f;
		st.Gauge = gauge;
		st.LatestLocation = stamped;
		st.LatestFacing = facing;
		st.LatestLifetime = lifetime;
		st.LastRamp = cellptr->Ramp;
		st.LastHeight = cellptr->Height;
		st.LastSurface = surf;
		st.Seed = Track_Seed_Byte(vehicle_id);
		st.OnBridge = on_bridge;
		st.HasSlot = false;
		st.IsTracked = is_tracked;
		st.HasPending = false;
		return st;
	};

	auto const found = _TrackPrev.find(vehicle_id);
	if (found == _TrackPrev.end()) {
		_TrackPrev.emplace(vehicle_id, make_fresh());
		return;
	}

	TrackPrevState & prev = found->second;
	int const frame_gap = Frame - prev.LastFrame;
	float const dx = static_cast<float>(stamped.X - prev.Location.X);
	float const dy = static_cast<float>(stamped.Y - prev.Location.Y);
	float const dist_sq = dx * dx + dy * dy;
	int const turn = TrackMath::Abs_Turn_Dir256(static_cast<int>(prev.Facing), static_cast<int>(facing));
	bool const reversed = prev.HasSlot && TrackMath::Is_Reversal(prev.PrevDx, prev.PrevDy, dx, dy);

	if (frame_gap < 0 || frame_gap > TrackMath::MAX_CHAIN_GAP_FRAMES ||
	    prev.OnBridge != on_bridge ||
	    dist_sq > TrackMath::MAX_CHAIN_LEPTONS * TrackMath::MAX_CHAIN_LEPTONS ||
	    turn > TrackMath::MAX_TURN_DIR256 ||
	    reversed) {
		if (frame_gap >= 0 && prev.HasPending) {
			Commit_Pending_Track_Tail(vehicle_id, prev);
		}
		prev = make_fresh();
		return;
	}

	prev.LastFrame = Frame;
	prev.LatestLocation = stamped;
	prev.LatestFacing = facing;
	prev.LatestLifetime = lifetime;
	prev.Gauge = gauge;
	prev.IsTracked = is_tracked;
	prev.HasPending = true;

	bool const slope_or_surface_changed = (prev.LastRamp != cellptr->Ramp || prev.LastHeight != cellptr->Height || prev.LastSurface != surf);
	float const min_dist = TrackMath::Min_Segment_Distance(turn, slope_or_surface_changed);
	bool const pivot_commit = is_tracked && (gauge.Left != gauge.Right) && (turn >= TrackMath::PIVOT_STEP_DIR256);
	if (dist_sq < min_dist * min_dist && !pivot_commit) {
		return;
	}

	Commit_Track_Segment(
		vehicle_id, prev, stamped, facing, gauge, lifetime,
		on_bridge, surf, is_tracked, cellptr->Ramp, cellptr->Height, Frame);
}


bool GroundMarkSystem::Can_Leave_Marks(TechnoClass const * object)
{
	if (object == NULL || !object->IsActive || object->IsInLimbo) return false;
	if (object->TClass == NULL || object->TClass->IsInvisible) return false;

	/* Cloaked, cloaking or uncloaking (own stealth or stealth generator) leave nothing. */
	if (object->Cloak != UNCLOAKED) return false;
	if (object->Visual_Character(false) == VISUAL_HIDDEN) return false;

	/* Burrowed / subterranean / sinking. */
	if (object->HeightAGL < 0 || object->IsSinking) return false;

	Cell cell = object->Center_Coord().As_Cell();
	if (!Map.In_Radar(cell)) return false;

	/* Standing inside stealth generator coverage for its own house. */
	if (object->House != NULL && Map[cell].Is_Cloaked(object->House->HeapID)) return false;

	/* Anything not owned/allied to the local player must be in actively visible (unfogged) terrain. */
	if (!object->IsOwnedByPlayer && !object->Is_Cloak_Visible_To_Local_Player()) {
		if (!Vfx_Is_Cell_Actively_Visible(cell)) return false;
	}
	return true;
}


int GroundMarkSystem::Walker_Footprint_Size(TechnoClass const * walker)
{
	// 10 is the smallest size drawn as a broad mech foot.
	if (walker == NULL || walker->TClass == NULL || walker->TClass->MaxSize <= 0) return 12;
	return std::clamp(walker->TClass->MaxSize / 4, 10, 20);
}


static void Stamp_Walker(UnitClass const & unit, Coord at, int leg, float scale, DirType heading)
{
	if (unit.CurrentTube >= 0 || unit.HeightAGL != 0 || unit.IsOnBridge || !GroundMarkSystem::Can_Leave_Marks(&unit)) return;
	int const slot = GroundMarkSystem::Head;
	int const size = std::clamp(int(GroundMarkSystem::Walker_Footprint_Size(&unit) * scale + 0.5f), 10, 28);
	GroundMarkSystem::Add_Footprint(at, heading.As_Dir256(), (leg & 1) == 0, 800, size);
	if (slot == GroundMarkSystem::Head) return;
	char const * name = unit.Class->IniName;
	_PrintProfiles[slot] = _stricmp(name, "HMEC") == 0 ? MechPrint::Heavy :
		_stricmp(name, "REAPER") == 0 ? MechPrint::Spider :
		_stricmp(name, "DEFENDER") == 0 ? MechPrint::Defender :
		_stricmp(name, "MMCH") == 0 ? MechPrint::Titan :
		_stricmp(name, "JUGG") == 0 ? MechPrint::Juggernaut :
		_stricmp(name, "SMECH") == 0 ? MechPrint::Wolverine : MechPrint::Claws;
}

void MechPrint::Observe(UnitClass const & unit, int leg, bool lifted, float x, float y)
{
	if (_PrintStances.size() > 4096) _PrintStances.clear();
	PrintStance & stance = _PrintStances[unit.ID];
	if (int(Frame) - stance.Seen > 4 || int(Frame) < stance.Seen) stance.Raised = 0;
	stance.Seen = Frame;
	unsigned const bit = 1u << leg;
	if (lifted) {
		stance.Raised |= bit;
	} else if (stance.Raised & bit) {
		stance.Raised &= ~bit;
		float side, scale, stride;
		if (!Vehicle3D::Walker_Foot(unit, side, scale, stride)) scale = 1.0f;
		Coord at = unit.Center_Coord();
		unsigned short heading = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
		RenderInterp::Lerp(&unit, at, &heading);
		constexpr float leptons = 256.0f / 33.9411255f;
		at.X += int(std::lround(x * leptons));
		at.Y -= int(std::lround(y * leptons));
		stance.Last = { stance.Last.Count + 1, at.X, at.Y, at.Z };
		Stamp_Walker(unit, at, leg, scale, DirType(heading));
	}
}

MechPrint::Footfall const * MechPrint::Last_Footfall(int id)
{
	auto const found = _PrintStances.find(id);
	if (found == _PrintStances.end() || int(Frame) < found->second.Seen || int(Frame) - found->second.Seen > 4) return(NULL);
	return(&found->second.Last);
}

void MechPrint::Sprite_Step(UnitClass const & unit, int before, int after)
{
	if (unit.Class == NULL) return;
	auto const shown = _PrintStances.find(unit.ID);
	if (shown != _PrintStances.end() && int(Frame) - shown->second.Seen <= 4) return;
	int const cycle = unit.Class->WalkFrames > 1 ? int(unit.Class->WalkFrames) :
		(_stricmp(unit.Class->IniName, "HMEC") == 0 ? 34 : 16);
	int const legs = (_stricmp(unit.Class->IniName, "HMEC") == 0 || _stricmp(unit.Class->IniName, "REAPER") == 0) ? 4 : 2;
	int const size = GroundMarkSystem::Walker_Footprint_Size(&unit);
	int const facing = int(unit.PrimaryFacing.Current().As_Dir256());
	while (before != after) {
		before += after > before ? 1 : -1;
		int const phase = (before % cycle + cycle) % cycle;
		for (int leg = 0; leg < legs; ++leg) {
			int const strike = legs == 4 && _stricmp(unit.Class->IniName, "HMEC") == 0
				? (leg & 1) * cycle / 2 + (leg >= 2 ? cycle / 10 : 0) : leg * cycle / legs;
			if (phase != strike) continue;
			Coord at = Move_Coord(unit.PositionCoord, DirType(Dir256((facing + ((leg & 1) ? 64 : 192)) & 255)), 3 * size);
			if (legs == 4) at = Move_Coord(at, DirType(Dir256((facing + (leg >= 2 ? 128 : 0)) & 255)), 4 * size);
			Stamp_Walker(unit, at, leg, 1.0f, unit.PrimaryFacing.Current());
		}
	}
}

void GroundMarkSystem::Add_Footprint(Coord const & coord, Dir256 facing, bool left_foot, int lifetime, int size)
{
	if (lifetime <= 0) return;

	Cell cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	CellClass const * cellptr = &Map[cell];
	int ground_z = Map.Get_Height_GL(coord);
	bool on_bridge = cellptr->IsUnderBridge && (coord.Z >= ground_z + (cellptr->Bridge_Height_Leptons(coord) / 2));
	if (on_bridge) return;

	LandType land = cellptr->Land_Type();
	if (Is_Mark_Under_Water(coord, land) || land == LAND_ROCK || land == LAND_WALL ||
	    land == LAND_TUNNEL || land == LAND_RAILROAD || land == LAND_ROAD || cellptr->Is_Tile_Cliff()) {
		return;
	}

	GroundMarkEntry & entry = Marks[Head];
	entry.Location = coord;
	entry.StartLocation = coord;
	entry.Location.Z = ground_z;
	entry.Facing = facing;
	entry.StartFacing = facing;
	entry.Serial = 0;
	entry.Type = GROUND_MARK_FOOTPRINT;
	_PrintProfiles[Head] = MechPrint::Claws;
	entry.InitialLifetime = lifetime;
	entry.RemainingFrames = lifetime;
	entry.Width = std::clamp(size, 3, 28);
	entry.Gauge = TrackGauge{};
	entry.LeftFoot = left_foot;
	entry.HasSegment = false;
	entry.JoinedFrom = false;
	entry.JoinedTo = false;
	entry.Active = true;
	_TrackCache[Head].Serial = 0u;
	_TrackCache[Head].Strip[0].Valid = false;
	_TrackCache[Head].Strip[1].Valid = false;

	Head = (Head + 1) % MAX_MARKS;
}


// Sample the path even at a track end, during a pivot or when the next drive step starts from rest.
// A hidden tick, a change of deck or a jump breaks the chain. No mark is placed for a parked vehicle.
static void Vfx_Sample_Tracks(void)
{
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * const u = Units[i];
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Class == nullptr || u->Class->IsTrain || u->IsFalling
			|| u->CurrentTube >= 0 || !u->Considered_Vehicle() || u->HeightAGL != 0
			|| (u->Class->Locomotor != CLSID_DriveLocomotion && !Is_Wheeled_Locomotion(u->Class->Locomotor))) {
			continue;
		}
		if (!GroundMarkSystem::Can_Leave_Marks(u)) {
			continue;
		}
		int const id = u->Fetch_ID();
		// Where it is drawn, which is beside its place while it rolls round instead of turning on the spot.
		Coord pos = u->PositionCoord;
		unsigned short heading = static_cast<unsigned short>(u->PrimaryFacing.Current().As_Int());
		Dir256 const facing = RenderInterp::Rolled_Aside(u, pos, heading) ? DirType(static_cast<int>(heading)).As_Dir256()
			: u->PrimaryFacing.Current().As_Dir256();
		auto const it = _TrackPrev.find(id);
		if (it != _TrackPrev.end()) {
			TrackPrevState & state = it->second;
			if (state.LastFrame == Frame - 1 && state.LatestLocation.X == pos.X && state.LatestLocation.Y == pos.Y && state.LatestFacing == facing) {
				Commit_Pending_Track_Tail(id, state);
				state.LastFrame = Frame;
				continue;
			}
		}
		bool const is_tracked = u->Class->Speed == SPEED_TRACK || u->Class->Speed == SPEED_AMPHIBIOUS;
		GroundMarkSystem::Add_Track(pos, facing, GroundMarkSystem::Track_Gauge(u), 900, id, is_tracked);
	}
}


void GroundMarkSystem::Update(void)
{
	if (_LastGroundMarkUpdateFrame >= 0 && (Frame < _LastGroundMarkUpdateFrame || Frame == 0)) {
		Clear();
	}
	if (Frame == _LastGroundMarkUpdateFrame) {
		return;
	}
	_LastGroundMarkUpdateFrame = Frame;
	if (TrackMath::Clamp_Quality(Options.TrackQuality) == TrackMath::QUALITY_OFF) {
		_TrackPrev.clear();
	} else {
		Vfx_Sample_Tracks();
	}
	int track_age = 1;
	if (Scen != nullptr && Scen->Theater == THEATER_SNOW) {
		float wet, rain, snow, film;
		IonStormClass::Render_Surface_State(wet, rain, snow, film);
		_SnowfallAge += ShaderFxLook::Prints::SNOWFALL_RATE * std::clamp(snow, 0.0f, 1.0f);
		track_age += int(_SnowfallAge);
		_SnowfallAge -= int(_SnowfallAge);
	}
	float east, north;
	IonStormClass::Render_Wind(east, north);

	for (auto it = _TrackPrev.begin(); it != _TrackPrev.end(); ) {
		int const idle = Frame - it->second.LastFrame;
		if (idle >= 2 && it->second.HasPending) {
			Commit_Pending_Track_Tail(it->first, it->second);
		}
		if (idle > TrackMath::MAX_CHAIN_GAP_FRAMES) {
			it = _TrackPrev.erase(it);
		} else {
			++it;
		}
	}

	for (int i = 0; i < MAX_MARKS; i++) {
		GroundMarkEntry & m = Marks[i];
		if (!m.Active) continue;
		m.RemainingFrames -= (m.Type == GROUND_MARK_TRACK) ? track_age : 1;
		if (m.RemainingFrames <= 0) {
			m.Active = false;
		}
	}

	for (int i = 0; i < MAX_VISUAL_PUFFS; i++) {
		VisualPuffEntry & p = _VisualPuffs[i];
		if (!p.Active) continue;
		p.RemainingFrames--;
		if (p.RemainingFrames <= 0) {
			p.Active = false;
			continue;
		}
		if (p.Kind == VPUFF_EXHAUST) {
			float const age_ramp = std::min(1.0f, (p.InitialLifetime - p.RemainingFrames) / 8.0f);
			float const breeze_e = (std::fabs(east) + std::fabs(north) < 0.15f) ? 0.45f : east;
			float const breeze_n = (std::fabs(east) + std::fabs(north) < 0.15f) ? 0.20f : north;
			p.X += 2.2f * age_ramp * breeze_e + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.25f;
			p.Y += -2.2f * age_ramp * breeze_n + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.25f;
		}
		p.X += p.VelX;
		p.Y += p.VelY;
		p.Z += p.VelZ;
		p.VelX *= 0.94f;
		p.VelY *= 0.94f;
		if (p.Kind == VPUFF_DUST) {
			p.VelZ *= 0.92f;
		} else if (p.Kind == VPUFF_EXHAUST) {
			p.VelZ *= 0.84f;
		} else if (p.Kind == VPUFF_CLOD) {
			p.VelZ -= 2.4f;
		}
	}
}


void GroundMarkSystem::Render_Ground_Marks(Rect const & cliprect)
{
	if (TacticalMap == NULL) return;

	/*
	 * GPU world view: the marks and rotor rings go to the GPU's ground list (into the world
	 * target before the sprites, as here before the objects), once per rendered frame.
	 */
	bool const gpu = GpuPost_Fx_Recording();
	if (gpu && !Vfx_Gpu_First_Call(_GpuMarksSerial)) return;
	Vfx_Gpu_Update_Shade();
	float const gox = static_cast<float>(TacticalRect.X);	// Absolute composite pixels to view pixels.
	float const goy = static_cast<float>(TacticalRect.Y);

	Surface * surf = (LogicalSurface != NULL) ? LogicalSurface : CompositeSurface;
	if (!gpu && (surf == NULL || surf->Bytes_Per_Pixel() != 2)) return;

	Rect clip = gpu ? cliprect : Intersect(cliprect, surf->Get_Rect());
	if (!clip.Is_Valid()) return;

	void * buffer = NULL;
	if (!gpu) {
		{
			CompositeDirtyKnownLockScope known_lock;
			buffer = surf->Lock();
		}
		if (buffer == NULL) return;
	}

	int stride = gpu ? 0 : surf->Stride();
	bool snow_theater = (Scen != NULL && Scen->Theater == THEATER_SNOW);
	int const track_quality = TrackMath::Clamp_Quality(Options.TrackQuality);

	int track_r = snow_theater ? 54 : 40;
	int track_g = snow_theater ? 72 : 34;
	int track_b = snow_theater ? 96 : 26;

	float wet_state = 0.0f, rain_state = 0.0f, snow_state = 0.0f, dust_state = 0.0f;
	IonStormClass::Render_Surface_State(wet_state, rain_state, snow_state, dust_state);
	float const night_luma = NightShade::Luma(_GpuShade);
	GpuSunState sun_state;
	bool const has_sun = GpuSprite_Get_Sun(sun_state);
	float const sun_x = has_sun ? sun_state.Ground[0] : -0.45f;
	float const sun_y = has_sun ? sun_state.Ground[1] : -0.50f;
	float const track_relief = std::clamp(Dev_Look(DEVLOOK_RELIEF) * (has_sun ? 1.0f : 0.65f), 0.0f, 1.5f);
	double const tac_x = static_cast<double>(TacticalMap->TacPixelX);
	double const tac_y = static_cast<double>(TacticalMap->TacPixelY);
	int const view_w = TacticalRect.Width;
	int const view_h = TacticalRect.Height;

	float const gpu_tr_r = (snow_theater ? 0.34f : 0.16f) * _GpuShade[0];
	float const gpu_tr_g = (snow_theater ? 0.42f : 0.135f) * _GpuShade[1];
	float const gpu_tr_b = (snow_theater ? 0.52f : 0.105f) * _GpuShade[2];

	struct LiveTail {
		TrackPrevState const * Prev;
		Coord EndCoord;
		double EndRad;
		float Dist;
		uint8_t Surface;
	};
	static std::vector<LiveTail> live_tails;
	live_tails.clear();
	static unsigned int live_stamp[MAX_MARKS] = {};
	static unsigned int live_serial[MAX_MARKS] = {};		// Of the mark at each place that a live tail goes on from.
	static unsigned int cur_live_stamp = 0u;
	if (++cur_live_stamp == 0u) {
		std::memset(live_stamp, 0, sizeof(live_stamp));
		cur_live_stamp = 1u;
	}
	uint32_t const ground_rev = GpuTerrain_Ground_Change_Revision();
	bool const soft_mesh_active = GpuTerrain_Soft_Mesh_Active();
	if (gpu && track_quality != TrackMath::QUALITY_OFF && !_TrackPrev.empty()) {
		if (live_tails.capacity() < 16u) {
			live_tails.reserve(16u);
		}
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == NULL || !u->IsActive || u->IsInLimbo || u->HeightAGL > 0 || u->CurrentTube >= 0) continue;
			if (!u->Considered_Vehicle() || u->TClass == NULL || u->TClass->IsTrain) continue;
			auto const it = _TrackPrev.find(u->Fetch_ID());
			if (it == _TrackPrev.end()) continue;
			TrackPrevState const & prev = it->second;
			if (Frame < prev.LastFrame || Frame - prev.LastFrame > 2) continue;
			if (!Can_Leave_Marks(u)) continue;

			Coord end_coord = u->Center_Coord();
			unsigned short heading16 = 0;
			double end_rad = u->PrimaryFacing.Current().As_Radian();
			if (RenderInterp::Lerp(u, end_coord, &heading16)) {
				end_rad = DirType(static_cast<int>(heading16)).As_Radian();
			}

			Cell const end_cell = end_coord.As_Cell();
			if (!Map.In_Radar(end_cell) || !Vfx_Is_Cell_Revealed_For_Marks(end_cell)) continue;
			CellClass const & end_cellptr = Map[end_cell];
			int const end_gz = Map.Get_Height_GL(end_coord);
			bool const end_bridge = end_cellptr.IsUnderBridge && (end_coord.Z >= end_gz + (end_cellptr.Bridge_Height_Leptons(end_coord) / 2));
			if (end_bridge != prev.OnBridge || end_bridge) continue;	// The deck is drawn over the ground's marks.
			LandType const end_land = end_cellptr.Land_Type();
			if (TrackMath::Cell_Blocks_Tracks(end_bridge, Is_Mark_Under_Water(end_coord, end_land), end_land == LAND_TUNNEL, end_land == LAND_ROCK, end_cellptr.Is_Tile_Cliff(), end_cellptr.Ramp)) {
				continue;
			}

			float const dx = static_cast<float>(end_coord.X - prev.Location.X);
			float const dy = static_cast<float>(end_coord.Y - prev.Location.Y);
			float const dist = std::hypot(dx, dy);
			float const d_rad = static_cast<float>(std::fabs(std::remainder(end_rad - DirType(prev.Facing).As_Radian(), 6.283185307179586)));
			float const max_off = (prev.Gauge.Left != prev.Gauge.Right)
				? static_cast<float>(std::max(std::abs(prev.Gauge.Left), std::abs(prev.Gauge.Right)))
				: 0.0f;
			float const eff_dist = std::max(dist, (prev.IsTracked && d_rad < 1.05f) ? (max_off * d_rad) : 0.0f);
			if (eff_dist < TrackMath::LIVE_MIN_LEPTONS || dist > TrackMath::MAX_CHAIN_LEPTONS || d_rad >= 1.05f) continue;
			if (prev.HasSlot && TrackMath::Is_Reversal(prev.PrevDx, prev.PrevDy, dx, dy)) continue;

			if (!end_bridge) {
				bool dummy_slope = false;
				end_coord.Z = static_cast<int>(std::lround(Track_Ground_Z(static_cast<double>(end_coord.X), static_cast<double>(end_coord.Y), false, static_cast<double>(end_gz), dummy_slope)));
			}
			live_tails.push_back(LiveTail{ &prev, end_coord, end_rad, eff_dist, Track_Surface_Kind(end_cellptr, end_bridge, snow_theater) });
			if (prev.HasSlot && prev.Slot >= 0 && prev.Slot < MAX_MARKS) {
				live_stamp[prev.Slot] = cur_live_stamp;
				live_serial[prev.Slot] = prev.Serial;
			}
		}
	}

	auto const track_peak_alpha = [snow_theater, track_quality](bool on_bridge, bool is_hard) -> float {
		if (on_bridge || is_hard) {
			return 0.19f;
		}
		if (snow_theater && track_quality == TrackMath::QUALITY_HIGH) {
			return 1.0f;	// Displaced snow composites displaced ground colour; drift fill-in scales via TrackAge.
		}
		return snow_theater ? TrackMath::PLAIN_SNOW_ALPHA : 0.35f;
	};

	// Where its middle line lies decides about a mark far outside the view, before any height of the ground is looked up.
	auto const near_view = [=](Coord const & from, Coord const & to) -> bool {
		constexpr float REACH = 64.0f;
		float ax, ay, bx, by;
		TrackMath::Project_World(from.X, from.Y, from.Z, tac_x, tac_y, ax, ay);
		TrackMath::Project_World(to.X, to.Y, to.Z, tac_x, tac_y, bx, by);
		return std::max(ax, bx) > -REACH && std::min(ax, bx) < static_cast<float>(view_w) + REACH &&
			std::max(ay, by) > -REACH && std::min(ay, by) < static_cast<float>(view_h) + REACH;
	};

	for (int step = 0; step < MAX_MARKS; step++) {
		int idx = (Head + step) % MAX_MARKS;
		GroundMarkEntry const & m = Marks[idx];
		if (!m.Active || m.RemainingFrames <= 0 || m.InitialLifetime <= 0) continue;
		if (m.Type == GROUND_MARK_TRACK) {
			if (track_quality == TrackMath::QUALITY_OFF) continue;
			// A deck is drawn over the ground's marks, and one that fell leaves none in the air.
			if (gpu && ((m.TrackFlags & TRACK_FLAG_BRIDGE) != 0 || !near_view(m.StartLocation, m.Location))) continue;
		}

		Cell cell = m.Location.As_Cell();
		if (!Vfx_Is_Cell_Revealed_For_Marks(cell)) continue;

		CellClass const * cellptr = &Map[cell];
		int ground_z = Map.Get_Height_GL(m.Location);
		bool on_bridge = cellptr->IsUnderBridge && (m.Location.Z >= ground_z + (cellptr->Bridge_Height_Leptons(m.Location) / 2));
		LandType const land = cellptr->Land_Type();
		if (m.Type == GROUND_MARK_TRACK) {
			if (TrackMath::Cell_Blocks_Tracks(on_bridge, land == LAND_WATER, land == LAND_TUNNEL, land == LAND_ROCK, cellptr->Is_Tile_Cliff(), cellptr->Ramp)) continue;
		} else if (!on_bridge) {
			if (land == LAND_WATER || cellptr->Is_Tile_Cliff()) continue;
		}

		if (m.Type == GROUND_MARK_TRACK && gpu) {
			uint8_t const surf = Track_Surface_Kind(*cellptr, on_bridge, snow_theater);
			bool const end_hard = ((m.TrackFlags & TRACK_FLAG_HARD) != 0) || (surf == TrackMath::SURFACE_PAVED || surf == TrackMath::SURFACE_BRIDGE);
			bool const start_hard = m.HasSegment ? ((m.TrackFlags & TRACK_FLAG_START_HARD) != 0) : end_hard;
			bool const both_hard = start_hard && end_hard;
			bool const is_tracked = ((m.TrackFlags & TRACK_FLAG_TRACKED) != 0);
			float const fade = TrackMath::Fade_Factor(m.RemainingFrames, m.InitialLifetime);
			bool const snow_high = snow_theater && track_quality == TrackMath::QUALITY_HIGH && !both_hard;
			float const snow_age = snow_high ? TrackMath::Snow_Drift_Age(m.RemainingFrames, m.InitialLifetime, 0.0f) : 0.0f;	// Update ages it faster while it snows.
			float const start_a = snow_high
				? (start_hard ? 0.24f : 1.0f)
				: (track_peak_alpha(on_bridge, start_hard) * fade);
			float const end_a = snow_high
				? (end_hard ? 0.24f : 1.0f)
				: (track_peak_alpha(on_bridge, end_hard) * fade);
			if ((start_a <= 0.008f && end_a <= 0.008f) || (snow_high && snow_age >= 0.995f)) continue;

			int const strips = (m.Gauge.Left == m.Gauge.Right) ? 1 : 2;
			float const seed = static_cast<float>(m.TrackSeed) / 255.0f;

			TrackStripDraw draw{};
			draw.ContactLeptons = static_cast<float>(m.Gauge.Contact);
			draw.StartAlpha = start_a;
			draw.EndAlpha = end_a;
			draw.StartRelief = start_hard ? 0.0f : track_relief;
			draw.EndRelief = end_hard ? 0.0f : track_relief;
			draw.TrackAge = snow_age;
			draw.Seed = seed;
			draw.Wetness = wet_state;
			draw.SunX = sun_x;
			draw.SunY = sun_y;
			draw.BaseR = gpu_tr_r;
			draw.BaseG = gpu_tr_g;
			draw.BaseB = gpu_tr_b;
			draw.NightLuma = night_luma;
			draw.IsTracked = is_tracked;
			draw.IsHard = both_hard;
			draw.IsSnow = snow_theater;
			draw.OnBridge = on_bridge;
			draw.Quality = track_quality;
			draw.ViewW = view_w;
			draw.ViewH = view_h;
			draw.TacX = tac_x;
			draw.TacY = tac_y;

			if (m.HasSegment) {
				bool const join_end = m.JoinedTo || (m.VehicleID >= 0 && m.Serial != 0 && live_stamp[idx] == cur_live_stamp && live_serial[idx] == m.Serial);
				draw.C0X = static_cast<double>(m.StartLocation.X);
				draw.C0Y = static_cast<double>(m.StartLocation.Y);
				draw.C0Z = static_cast<double>(m.StartLocation.Z);
				draw.Rad0 = DirType(m.StartFacing).As_Radian();
				draw.C1X = static_cast<double>(m.Location.X);
				draw.C1Y = static_cast<double>(m.Location.Y);
				draw.C1Z = static_cast<double>(m.Location.Z);
				draw.Rad1 = DirType(m.Facing).As_Radian();
				draw.StartDist = m.StartDist;
				draw.EndDist = m.EndDist;
				draw.JoinStart = m.JoinedFrom;
				draw.JoinEnd = join_end;
			} else {
				double const rad = DirType(m.Facing).As_Radian();
				double const fx = std::cos(rad) * 26.0;
				double const fy = -std::sin(rad) * 26.0;
				draw.C0X = static_cast<double>(m.Location.X) - fx;
				draw.C0Y = static_cast<double>(m.Location.Y) - fy;
				draw.C0Z = static_cast<double>(m.Location.Z);
				draw.Rad0 = rad;
				draw.C1X = static_cast<double>(m.Location.X) + fx;
				draw.C1Y = static_cast<double>(m.Location.Y) + fy;
				draw.C1Z = static_cast<double>(m.Location.Z);
				draw.Rad1 = rad;
				draw.StartDist = 0.0f;
				draw.EndDist = 52.0f;
				draw.JoinStart = false;
				draw.JoinEnd = false;
			}

			bool const snow_disp = snow_theater && !both_hard && track_quality == TrackMath::QUALITY_HIGH;
			uint8_t const cache_flags = (soft_mesh_active ? 1u : 0u) | (snow_disp ? 2u : 0u) | (on_bridge ? 4u : 0u) | (m.HasSegment ? 8u : 0u);
			TrackMarkCache * mark_cache = nullptr;
			if (m.Serial != 0u) {
				mark_cache = &_TrackCache[idx];
				if (mark_cache->Serial != m.Serial || mark_cache->GroundRev != ground_rev || mark_cache->Flags != cache_flags) {
					mark_cache->Serial = m.Serial;
					mark_cache->GroundRev = ground_rev;
					mark_cache->Flags = cache_flags;
					mark_cache->Strip[0].Valid = false;
					mark_cache->Strip[1].Valid = false;
				}
			}

			for (int side = 0; side < strips; ++side) {
				draw.OffsetLeptons = static_cast<float>(side == 0 ? m.Gauge.Left : m.Gauge.Right);
				Vfx_Gpu_Track_Strip(draw, mark_cache != nullptr ? &mark_cache->Strip[side] : nullptr);
			}
			continue;
		}

		Point2D center_px;
		if (!TacticalMap->Coord_To_Pixel(m.Location, center_px)) continue;
		if (gpu) Vfx_Set_Mark_Depth(m.Location, center_px, on_bridge, 6.0f);

		if (m.Type == GROUND_MARK_TRACK) {
			int max_alpha = on_bridge ? 52 : (snow_theater ? 155 : 84);
			if (!on_bridge && land == LAND_ROAD) {
				max_alpha = 48;
			}
			float const kept = snow_theater ? MechPrint::Fade(m.RemainingFrames, m.InitialLifetime) : TrackMath::Fade_Factor(m.RemainingFrames, m.InitialLifetime);
			int const alpha = static_cast<int>(static_cast<float>(max_alpha) * kept);
			if (alpha <= 2) continue;

			int const strips = (m.Gauge.Left == m.Gauge.Right) ? 1 : 2;
			if (m.HasSegment) {
				Point2D start_px;
				if (!TacticalMap->Coord_To_Pixel(m.StartLocation, start_px)) continue;
				float const dgx = static_cast<float>(m.Location.X - m.StartLocation.X);
				float const dgy = static_cast<float>(m.Location.Y - m.StartLocation.Y);
				float const g_len = std::sqrt(dgx * dgx + dgy * dgy);
				if (g_len < 0.5f) continue;

				double const start_rad = DirType(m.StartFacing).As_Radian();
				float const lx0 = static_cast<float>(-std::sin(start_rad));
				float const ly0 = static_cast<float>(-std::cos(start_rad));
				float left0_x, left0_y;
				Vfx_Ground_To_Screen(lx0, ly0, left0_x, left0_y);

				double const end_rad = DirType(m.Facing).As_Radian();
				float const lx1 = static_cast<float>(-std::sin(end_rad));
				float const ly1 = static_cast<float>(-std::cos(end_rad));
				float left1_x, left1_y;
				Vfx_Ground_To_Screen(lx1, ly1, left1_x, left1_y);

				float seg_sx, seg_sy, norm_sx, norm_sy;
				Vfx_Ground_To_Screen(dgx, dgy, seg_sx, seg_sy);
				Vfx_Ground_To_Screen(dgy / g_len, -dgx / g_len, norm_sx, norm_sy);
				float const seg_len = std::sqrt(seg_sx * seg_sx + seg_sy * seg_sy);
				float const band = (seg_len > 0.0f) ? std::abs(seg_sx * norm_sy - seg_sy * norm_sx) / seg_len * m.Gauge.Contact : 1.0f;

				float const cx0 = static_cast<float>(start_px.X + cliprect.X);
				float const cy0 = static_cast<float>(start_px.Y + cliprect.Y);
				float const cx1 = static_cast<float>(center_px.X + cliprect.X);
				float const cy1 = static_cast<float>(center_px.Y + cliprect.Y);
				int const lines = std::clamp(static_cast<int>(band + 0.5f), 1, 6);
				int minx = INT_MAX;
				int miny = INT_MAX;
				int maxx = INT_MIN;
				int maxy = INT_MIN;
				for (int side = 0; side < strips; side++) {
					float const off = static_cast<float>(side == 0 ? m.Gauge.Left : m.Gauge.Right);
					for (int i = 0; i < lines; i++) {
						float const o = off + m.Gauge.Contact * ((i + 0.5f) / lines - 0.5f);
						int const x0 = static_cast<int>(std::lround(cx0 + left0_x * o));
						int const y0 = static_cast<int>(std::lround(cy0 + left0_y * o));
						int const x1 = static_cast<int>(std::lround(cx1 + left1_x * o));
						int const y1 = static_cast<int>(std::lround(cy1 + left1_y * o));
						Vfx_Draw_Blended_Segment(buffer, stride, clip, x0, y0, x1, y1, track_r, track_g, track_b, alpha, false);
						minx = std::min({minx, x0, x1});
						miny = std::min({miny, y0, y1});
						maxx = std::max({maxx, x0, x1});
						maxy = std::max({maxy, y0, y1});
					}
				}
				CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(minx - 2, miny - 2, maxx - minx + 5, maxy - miny + 5)));
				continue;
			}

			double const radians = DirType(m.Facing).As_Radian();
			float const fwd_x = static_cast<float>(std::cos(radians));
			float const fwd_y = static_cast<float>(-std::sin(radians));
			float half_x, half_y;
			Vfx_Ground_To_Screen(fwd_x * 26.0f, fwd_y * 26.0f, half_x, half_y);
			float left_x, left_y;
			Vfx_Ground_To_Screen(fwd_y, -fwd_x, left_x, left_y);
			float const half_len = std::sqrt(half_x * half_x + half_y * half_y);
			float const band = (half_len > 0.0f) ? std::abs(half_x * left_y - half_y * left_x) / half_len * m.Gauge.Contact : 1.0f;
			float const cx = static_cast<float>(center_px.X + cliprect.X);
			float const cy = static_cast<float>(center_px.Y + cliprect.Y);
			int const lines = std::clamp(static_cast<int>(band + 0.5f), 1, 6);
			int minx = INT_MAX;
			int miny = INT_MAX;
			int maxx = INT_MIN;
			int maxy = INT_MIN;
			for (int side = 0; side < strips; side++) {
				float const off = static_cast<float>(side == 0 ? m.Gauge.Left : m.Gauge.Right);
				for (int i = 0; i < lines; i++) {
					float const o = off + m.Gauge.Contact * ((i + 0.5f) / lines - 0.5f);
					int const x0 = static_cast<int>(std::lround(cx + left_x * o - half_x));
					int const y0 = static_cast<int>(std::lround(cy + left_y * o - half_y));
					int const x1 = static_cast<int>(std::lround(cx + left_x * o + half_x));
					int const y1 = static_cast<int>(std::lround(cy + left_y * o + half_y));
					Vfx_Draw_Blended_Segment(buffer, stride, clip, x0, y0, x1, y1, track_r, track_g, track_b, alpha, false);
					minx = std::min({minx, x0, x1});
					miny = std::min({miny, y0, y1});
					maxx = std::max({maxx, x0, x1});
					maxy = std::max({maxy, y0, y1});
				}
			}
			CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(minx - 2, miny - 2, maxx - minx + 5, maxy - miny + 5)));
		} else {
			int max_alpha = snow_theater ? 135 : 68;
			bool big_foot = (m.Width >= 10);
			if (gpu && big_foot) {
				// A walker's foot: hard-edged pads that keep their shape while they fade (MechPrint).
				int const peak = snow_theater ? max_alpha : max_alpha * 2;
				int const pad_alpha = int(peak * MechPrint::Fade(m.RemainingFrames, m.InitialLifetime));
				if (pad_alpha <= 2) continue;
				Vfx_Gpu_Mech_Print(gox, goy, float(center_px.X + cliprect.X), float(center_px.Y + cliprect.Y),
					static_cast<float>(DirType(m.Facing).As_Radian()), m.Width, track_r, track_g, track_b, pad_alpha, _PrintProfiles[idx], m.LeftFoot);
				continue;
			}
			int alpha = snow_theater ? int(max_alpha * MechPrint::Fade(m.RemainingFrames, m.InitialLifetime)) : (max_alpha * m.RemainingFrames) / m.InitialLifetime;
			if (alpha <= 2) continue;

			if (gpu && Options.HdArtwork && GpuCfx_Recording()) {
				// The distance-based snow prints in ShaderFX already cover clear and rough snow tiles.
				if (snow_theater && (land == LAND_CLEAR || land == LAND_ROUGH)) continue;
				if (GpuCfx_Can_Record()) {
					bool slope;
					double const height = Track_Ground_Z(m.Location.X, m.Location.Y, on_bridge, ground_z, slope);
					float x, y;
					TrackMath::Project_World(m.Location.X, m.Location.Y, height, tac_x, tac_y, x, y);
					float const z = slope ? -float(height * TrackMath::Z_PX_PER_LEPTON) - TrackMath::DEPTH_MARGIN_SLOPE
						: TrackMath::Corner_Depth_Cfx_Offset(Vfx_Mark_Depth(y), y);
					GpuCfx_Boot_Print(x, y, z, float(DirType(m.Facing).As_Radian()), m.LeftFoot, false,
						_GpuShade, float(alpha) / 256.0f, sun_x, sun_y);
					continue;
				}
			}

			DirType side_dir(static_cast<Dir256>((static_cast<int>(m.Facing) + (m.LeftFoot ? 192 : 64)) & 0xFF));
			DirType fwd_dir(m.Facing);
			DirType back_dir(static_cast<Dir256>((static_cast<int>(m.Facing) + 128) & 0xFF));
			int side_off = big_foot ? 0 : 18;
			int half_len = big_foot ? (m.Width * 3) : 12;
			if (big_foot && !snow_theater) alpha = std::min(255, alpha + (alpha >> 1));

			Coord boot_c = Move_Coord(m.Location, side_dir, side_off);
			Coord toe_c = Move_Coord(boot_c, fwd_dir, half_len);
			Coord heel_c = Move_Coord(boot_c, back_dir, half_len);
			Point2D toe_p, heel_p;
			TacticalMap->Coord_To_Pixel(toe_c, toe_p);
			TacticalMap->Coord_To_Pixel(heel_c, heel_p);

			if (gpu) {
				Vfx_Gpu_Segment(gox, goy, heel_p.X + cliprect.X, heel_p.Y + cliprect.Y, toe_p.X + cliprect.X, toe_p.Y + cliprect.Y, track_r, track_g, track_b, alpha, true);
				if (big_foot) {
					Coord o_c = Move_Coord(boot_c, side_dir, m.Width);
					Point2D o_toe, o_heel;
					TacticalMap->Coord_To_Pixel(Move_Coord(o_c, fwd_dir, half_len), o_toe);
					TacticalMap->Coord_To_Pixel(Move_Coord(o_c, back_dir, half_len), o_heel);
					Vfx_Gpu_Segment(gox, goy, o_heel.X + cliprect.X, o_heel.Y + cliprect.Y, o_toe.X + cliprect.X, o_toe.Y + cliprect.Y, track_r, track_g, track_b, (alpha * 3) >> 2, true);
				}
				continue;
			}
			Vfx_Draw_Blended_Segment(
				buffer, stride, clip,
				heel_p.X + cliprect.X, heel_p.Y + cliprect.Y,
				toe_p.X + cliprect.X, toe_p.Y + cliprect.Y,
				track_r, track_g, track_b, alpha, true);
			CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(
				std::min(heel_p.X, toe_p.X) + cliprect.X - 2,
				std::min(heel_p.Y, toe_p.Y) + cliprect.Y - 2,
				std::abs(toe_p.X - heel_p.X) + 5,
				std::abs(toe_p.Y - heel_p.Y) + 5)));
			if (big_foot) {
				/* Broad sole: a second, outward-offset stroke. */
				Coord o_c = Move_Coord(boot_c, side_dir, m.Width);
				Point2D o_toe, o_heel;
				TacticalMap->Coord_To_Pixel(Move_Coord(o_c, fwd_dir, half_len), o_toe);
				TacticalMap->Coord_To_Pixel(Move_Coord(o_c, back_dir, half_len), o_heel);
				Vfx_Draw_Blended_Segment(
					buffer, stride, clip,
					o_heel.X + cliprect.X, o_heel.Y + cliprect.Y,
					o_toe.X + cliprect.X, o_toe.Y + cliprect.Y,
					track_r, track_g, track_b, (alpha * 3) >> 2, true);
				CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(
					std::min(o_heel.X, o_toe.X) + cliprect.X - 2,
					std::min(o_heel.Y, o_toe.Y) + cliprect.Y - 2,
					std::abs(o_toe.X - o_heel.X) + 5,
					std::abs(o_toe.Y - o_heel.Y) + 5)));
			}
		}
	}

	/*
	 * Render continuous live track tails from each moving vehicle's last committed knot
	 * right up to its smoothed current pose, eliminating chunk pop-in behind wheels/treads.
	 */
	for (LiveTail const & lt : live_tails) {
		TrackPrevState const & prev = *lt.Prev;
		bool const start_hard = (prev.LastSurface == TrackMath::SURFACE_PAVED || prev.LastSurface == TrackMath::SURFACE_BRIDGE);
		bool const end_hard = (lt.Surface == TrackMath::SURFACE_PAVED || lt.Surface == TrackMath::SURFACE_BRIDGE);
		bool const both_hard = start_hard && end_hard;
		bool const snow_high = snow_theater && track_quality == TrackMath::QUALITY_HIGH && !both_hard;
		int const strips = (prev.Gauge.Left == prev.Gauge.Right) ? 1 : 2;
		TrackStripDraw draw{};
		draw.C0X = static_cast<double>(prev.Location.X);
		draw.C0Y = static_cast<double>(prev.Location.Y);
		draw.C0Z = static_cast<double>(prev.Location.Z);
		draw.Rad0 = DirType(prev.Facing).As_Radian();
		draw.C1X = static_cast<double>(lt.EndCoord.X);
		draw.C1Y = static_cast<double>(lt.EndCoord.Y);
		draw.C1Z = static_cast<double>(lt.EndCoord.Z);
		draw.Rad1 = lt.EndRad;
		draw.StartDist = prev.AccumDist;
		draw.EndDist = prev.AccumDist + lt.Dist;
		draw.ContactLeptons = static_cast<float>(prev.Gauge.Contact);
		draw.StartAlpha = snow_high ? (start_hard ? 0.24f : 1.0f) : track_peak_alpha(prev.OnBridge, start_hard);
		draw.EndAlpha = snow_high ? (end_hard ? 0.24f : 1.0f) : track_peak_alpha(prev.OnBridge, end_hard);
		draw.StartRelief = start_hard ? 0.0f : track_relief;
		draw.EndRelief = end_hard ? 0.0f : track_relief;
		draw.TrackAge = 0.0f;
		draw.Seed = static_cast<float>(prev.Seed) / 255.0f;
		draw.Wetness = wet_state;
		draw.SunX = sun_x;
		draw.SunY = sun_y;
		draw.BaseR = gpu_tr_r;
		draw.BaseG = gpu_tr_g;
		draw.BaseB = gpu_tr_b;
		draw.NightLuma = night_luma;
		draw.JoinStart = prev.HasSlot;
		draw.JoinEnd = false;
		draw.IsTracked = prev.IsTracked;
		draw.IsHard = both_hard;
		draw.IsSnow = snow_theater;
		draw.OnBridge = prev.OnBridge;
		draw.Quality = track_quality;
		draw.ViewW = view_w;
		draw.ViewH = view_h;
		draw.TacX = tac_x;
		draw.TacY = tac_y;
		for (int side = 0; side < strips; ++side) {
			draw.OffsetLeptons = static_cast<float>(side == 0 ? prev.Gauge.Left : prev.Gauge.Right);
			Vfx_Gpu_Track_Strip(draw);
		}
	}

	/*
	 * Render expanding ground-plane rotor-wash dust rings and water wake ripples
	 * beneath hovering/low-flying rotorcraft before airborne puffs.
	 */
	for (int step = 0; step < MAX_VISUAL_PUFFS; step++) {
		int idx = (_VisualPuffHead + step) % MAX_VISUAL_PUFFS;
		VisualPuffEntry const & p = _VisualPuffs[idx];
		if (!p.Active || p.RemainingFrames <= 0 || p.InitialLifetime <= 0) continue;
		if (p.Kind != VPUFF_ROTOR_RING && p.Kind != VPUFF_WATER_RIPPLE) continue;

		Coord c(static_cast<int>(p.X), static_cast<int>(p.Y), static_cast<int>(p.Z));
		if (!Vfx_Is_Cell_Actively_Visible(c.As_Cell())) continue;

		Point2D px;
		if (!TacticalMap->Coord_To_Pixel(c, px)) continue;

		float t = 1.0f - (static_cast<float>(p.RemainingFrames) / static_cast<float>(p.InitialLifetime));
		int rx = static_cast<int>(std::lround(p.StartRadius + (p.EndRadius - p.StartRadius) * t));
		int ry = std::max(1, rx / 2);
		int alpha = static_cast<int>(static_cast<float>(p.MaxAlpha) * (1.0f - t));

		if (gpu) {
			// The ring has one depth, so its margin covers the half that lies nearer than its middle.
			Vfx_Set_Mark_Depth(c, px, false, static_cast<float>(ry) + 6.0f);
			Vfx_Gpu_Iso_Ring(gox, goy, px.X + cliprect.X, px.Y + cliprect.Y, rx, ry, p.R, p.G, p.B, alpha);
			continue;
		}
		float const night_a = NightShade::Alpha(NightShade::Luma(_GpuShade));
		int const cr = std::clamp(static_cast<int>(p.R * _GpuShade[0]), 0, 255);
		int const cg = std::clamp(static_cast<int>(p.G * _GpuShade[1]), 0, 255);
		int const cb = std::clamp(static_cast<int>(p.B * _GpuShade[2]), 0, 255);
		int const ca = static_cast<int>(static_cast<float>(alpha) * night_a);
		Vfx_Draw_Iso_Ring(
			buffer, stride, clip,
			px.X + cliprect.X, px.Y + cliprect.Y,
			rx, ry, cr, cg, cb, ca);
		CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(px.X + cliprect.X - rx - 2, px.Y + cliprect.Y - ry - 2, rx * 2 + 5, ry * 2 + 5)));
	}

	if (!gpu) {
		surf->Unlock();
	}
}


void GroundMarkSystem::Render_Particles(Rect const & cliprect)
{
	if (TacticalMap == NULL) return;

	// GPU world view: the puffs go to the GPU's world list (over the sprites), once per frame.
	bool const gpu = GpuPost_Fx_Recording();
	if (gpu && !Vfx_Gpu_First_Call(_GpuPuffsSerial)) return;
	bool const gpu_cfx = gpu && GpuCfx_Recording();
	_GpuDrawsVehicleDust = gpu_cfx;
	Vfx_Gpu_Update_Shade();
	float const night_a = NightShade::Alpha(NightShade::Luma(_GpuShade));
	float const gox = static_cast<float>(TacticalRect.X);
	float const goy = static_cast<float>(TacticalRect.Y);

	Surface * surf = (LogicalSurface != NULL) ? LogicalSurface : CompositeSurface;
	if (!gpu && (surf == NULL || surf->Bytes_Per_Pixel() != 2)) return;

	Rect clip = gpu ? cliprect : Intersect(cliprect, surf->Get_Rect());
	if (!clip.Is_Valid()) return;

	void * buffer = NULL;
	if (!gpu) {
		{
			CompositeDirtyKnownLockScope known_lock;
			buffer = surf->Lock();
		}
		if (buffer == NULL) return;
	}

	int stride = gpu ? 0 : surf->Stride();

	for (int step = 0; step < MAX_VISUAL_PUFFS; step++) {
		int idx = (_VisualPuffHead + step) % MAX_VISUAL_PUFFS;
		VisualPuffEntry const & p = _VisualPuffs[idx];
		if (!p.Active || p.RemainingFrames <= 0 || p.InitialLifetime <= 0) continue;
		if (p.Kind != VPUFF_DUST && p.Kind != VPUFF_EXHAUST && p.Kind != VPUFF_MUZZLE && p.Kind != VPUFF_CLOD) continue;
		if (gpu_cfx && p.IsVehicleDust) continue;

		Coord c(static_cast<int>(p.X), static_cast<int>(p.Y), static_cast<int>(p.Z));
		if (!Vfx_Is_Cell_Actively_Visible(c.As_Cell())) continue;

		Point2D px;
		if (!TacticalMap->Coord_To_Pixel(c, px)) continue;

		float life_frac = static_cast<float>(p.RemainingFrames) / static_cast<float>(p.InitialLifetime);
		float age_frac = 1.0f - life_frac;
		int rad = std::clamp(static_cast<int>(std::lround(p.StartRadius + (p.EndRadius - p.StartRadius) * age_frac)), 0, 32);
		float fade = (age_frac < 0.18f) ? (age_frac / 0.18f) : life_frac;
		int alpha = static_cast<int>(static_cast<float>(p.MaxAlpha) * fade);

		// Coord_To_Pixel is relative to the view, as for the ground marks above.
		if (gpu) {
			int const ry = std::max(1, (rad * 4 + 2) / 5);
			float const z = 32768.0f - static_cast<float>(px.Y) - static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - (static_cast<float>(ry) + 6.0f);
			Vfx_Gpu_Soft_Puff(gox, goy, px.X + cliprect.X, px.Y + cliprect.Y, rad, p.R, p.G, p.B, alpha, z);
			continue;
		}
		bool const lit = (p.Kind != VPUFF_MUZZLE);
		int const cr = lit ? std::clamp(static_cast<int>(p.R * _GpuShade[0]), 0, 255) : p.R;
		int const cg = lit ? std::clamp(static_cast<int>(p.G * _GpuShade[1]), 0, 255) : p.G;
		int const cb = lit ? std::clamp(static_cast<int>(p.B * _GpuShade[2]), 0, 255) : p.B;
		int const ca = lit ? static_cast<int>(static_cast<float>(alpha) * night_a) : alpha;
		Vfx_Draw_Soft_Puff(
			buffer, stride, clip,
			px.X + cliprect.X, px.Y + cliprect.Y,
			rad, cr, cg, cb, ca);
		CompositeDirty_Mark_Surface(surf, Intersect(clip, Rect(px.X + cliprect.X - rad - 1, px.Y + cliprect.Y - rad - 1, rad * 2 + 3, rad * 2 + 3)));
	}

	if (!gpu) {
		surf->Unlock();
	}
}


void GroundMarkSystem::Render(Rect const & cliprect)
{
	Render_Ground_Marks(cliprect);
	Render_Particles(cliprect);
}


bool Is_Heavy_Vehicle(TechnoClass const * vehicle)
{
	if (vehicle == NULL || vehicle->RTTI != RTTI_UNIT) return false;
	if (!vehicle->Considered_Vehicle()) return false;

	UnitClass const * unit = static_cast<UnitClass const *>(vehicle);
	UnitTypeClass const * utype = unit->Class;
	if (utype == NULL) return false;
	if (utype->IsNonVehicle || utype->IsSmallVisceroid || utype->IsLargeVisceroid ||
	    utype->IsJellyfish || utype->IsLimpetDrone || utype->IsTrain) {
		return false;
	}

	if (utype->IsTrain) {
		return true;
	}

	switch (utype->HeapID) {
		case UNIT_MCV:
		case UNIT_HARV:
		case UNIT_4TNK:
		case UNIT_MMCH:
		case UNIT_ART2:
		case UNIT_HMEC:
		case UNIT_LOCOMOTIVE:
		case UNIT_SUBTANK:
		case UNIT_ICBM:
		case UNIT_WEED:
		case UNIT_JUGG:
		case UNIT_MOBILEMP:
		case UNIT_CMOBILEMP:
		case UNIT_SGEN:
		case UNIT_MOBWARG:
		case UNIT_MOBWARN:
		case UNIT_FLMTNK:
		case UNIT_REPAIR:
		case UNIT_SONIC:
		case UNIT_TTNK:
		case UNIT_DEFENDER:
		case UNIT_LPST:
		case UNIT_HORV:
			return true;
		default:
			break;
	}

	if (utype->Weight >= 3.0 || utype->IsTooBigToFitUnderBridge) {
		return true;
	}

	char const * name = utype->Graphic_Name();
	if (name != NULL) {
		if (Vfx_Contains_Ignore_Case(name, "TITAN") ||
		    Vfx_Contains_Ignore_Case(name, "MMCH") ||
		    Vfx_Contains_Ignore_Case(name, "MAMM") ||
		    Vfx_Contains_Ignore_Case(name, "HARV") ||
		    Vfx_Contains_Ignore_Case(name, "MCV") ||
		    Vfx_Contains_Ignore_Case(name, "NMCV") ||
		    Vfx_Contains_Ignore_Case(name, "NLPST") ||
		    Vfx_Contains_Ignore_Case(name, "MNTK") ||
		    Vfx_Contains_Ignore_Case(name, "TD4TNK") ||
		    Vfx_Contains_Ignore_Case(name, "TD2TNK") ||
		    Vfx_Contains_Ignore_Case(name, "TDARTY") ||
		    Vfx_Contains_Ignore_Case(name, "TDFTNK") ||
		    Vfx_Contains_Ignore_Case(name, "TDMLRS") ||
		    Vfx_Contains_Ignore_Case(name, "TRUCKA") ||
		    Vfx_Contains_Ignore_Case(name, "TRUCKB") ||
		    Vfx_Contains_Ignore_Case(name, "BUS") ||
		    Vfx_Contains_Ignore_Case(name, "ART") ||
		    Vfx_Contains_Ignore_Case(name, "JUGG") ||
		    Vfx_Contains_Ignore_Case(name, "SUBT") ||
		    Vfx_Contains_Ignore_Case(name, "FLMT") ||
		    Vfx_Contains_Ignore_Case(name, "DEVIL")) {
			return true;
		}
	}

	return false;
}


void Spawn_Vehicle_Dust(TechnoClass * vehicle, Coord const & coord, Dir256 facing, double speed)
{
	if (_GpuDrawsVehicleDust) return;
	if (vehicle == NULL || speed <= 0.02) return;
	if (!vehicle->Considered_Vehicle()) return;
	if (vehicle->TClass != NULL && vehicle->TClass->IsTrain) return;
	if (TacticalMap != NULL) {
		Point2D view_px;
		TacticalMap->Coord_To_Pixel(coord, view_px);
		if (!VehicleDustMath::In_View_Margin(
			static_cast<float>(view_px.X),
			static_cast<float>(view_px.Y),
			static_cast<float>(TacticalRect.Width),
			static_cast<float>(TacticalRect.Height),
			VehicleDustMath::EMIT_MARGIN_PX)) {
			return;
		}
	}

	Cell cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	CellClass const * cellptr = &Map[cell];
	int ground_z = Map.Get_Height_GL(coord);
	bool on_bridge = cellptr->IsUnderBridge && (coord.Z >= ground_z + (cellptr->Bridge_Height_Leptons(coord) / 2));
	if (on_bridge) return;

	LandType land = cellptr->Land_Type();
	if (Is_Mark_Under_Water(coord, land) || land == LAND_ROCK || land == LAND_WALL ||
	    land == LAND_TUNNEL || land == LAND_RAILROAD) {
		return;
	}

	bool heavy = Is_Heavy_Vehicle(vehicle);
	bool snow_theater = (Scen != NULL && Scen->Theater == THEATER_SNOW);

	uint8_t dust_r = 168;
	uint8_t dust_g = 148;
	uint8_t dust_b = 114;
	int base_alpha = heavy ? 92 : 68;

	if (snow_theater || land == LAND_ICE) {
		dust_r = 216;
		dust_g = 228;
		dust_b = 240;
		base_alpha = heavy ? 86 : 62;
	} else if (land == LAND_TIBERIUM) {
		dust_r = 142;
		dust_g = 156;
		dust_b = 104;
	} else if (land == LAND_WEEDS) {
		dust_r = 162;
		dust_g = 136;
		dust_b = 98;
	} else if (land == LAND_ROAD) {
		base_alpha = heavy ? 44 : 28;
	}

	float speed_scale = std::clamp(static_cast<float>(speed), 0.25f, 1.25f);
	DirType rear_dir(static_cast<Dir256>((static_cast<int>(facing) + 128) & 0xFF));
	int m_back = 0, m_side = 0;
	bool m_single = false;
	float m_width = 1.0f;
	bool const is_rev = (vehicle->RTTI == RTTI_UNIT || vehicle->RTTI == RTTI_INFANTRY || vehicle->RTTI == RTTI_AIRCRAFT)
		&& static_cast<FootClass const *>(vehicle)->IsReverseDriving;
	bool const have_3d = Vehicle3D::Dust_Contact(*vehicle, is_rev, m_back, m_side, m_single, m_width);
	Coord rear_base = Move_Coord(coord, rear_dir, have_3d ? m_back : (heavy ? 78 : 56));
	rear_base.Z = ground_z + 6;

	int puff_count = (have_3d && m_single) ? 1 : (heavy ? 2 : 1);
	for (int i = 0; i < puff_count; i++) {
		Coord spawn = rear_base;
		if (!(have_3d && m_single)) {
			int side_sign = ((Frame + vehicle->Fetch_ID() + i) & 1) ? 64 : 192;
			DirType side_dir(static_cast<Dir256>((static_cast<int>(facing) + side_sign) & 0xFF));
			spawn = Move_Coord(rear_base, side_dir, (have_3d ? m_side : (heavy ? 48 : 34)) + Vfx_Visual_Random(12));
		}

		double rear_rad = rear_dir.As_Radian();
		VisualPuffEntry p = {};
		p.X = static_cast<float>(spawn.X + Vfx_Visual_Random(15) - 7);
		p.Y = static_cast<float>(spawn.Y + Vfx_Visual_Random(15) - 7);
		p.Z = static_cast<float>(spawn.Z);
		p.VelX = static_cast<float>(std::cos(rear_rad)) * (1.2f * speed_scale) + static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.15f;
		p.VelY = static_cast<float>(-std::sin(rear_rad)) * (1.2f * speed_scale) + static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.15f;
		p.VelZ = (heavy ? 0.95f : 0.70f) + static_cast<float>(Vfx_Visual_Random(6)) * 0.08f;
		float const w_mul = have_3d ? m_width : 1.0f;
		p.StartRadius = (heavy ? 3.0f : 2.2f) * (0.6f + 0.4f * w_mul);
		p.EndRadius = (heavy ? 8.5f : 6.0f) * (0.8f + 0.3f * speed_scale) * (0.6f + 0.4f * w_mul);
		int tone_jitter = Vfx_Visual_Random(17) - 8;
		p.R = static_cast<uint8_t>(std::clamp(static_cast<int>(dust_r) + tone_jitter, 0, 255));
		p.G = static_cast<uint8_t>(std::clamp(static_cast<int>(dust_g) + tone_jitter, 0, 255));
		p.B = static_cast<uint8_t>(std::clamp(static_cast<int>(dust_b) + tone_jitter, 0, 255));
		p.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(base_alpha * speed_scale), 20, 128));
		int16_t life = static_cast<int16_t>((heavy ? 32 : 24) + Vfx_Visual_Random(10));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_DUST;
		p.IsVehicleDust = true;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}


void Spawn_Dig_Effects(Coord const & coord, bool light)
{
	if (!Map.In_Radar(coord.As_Cell())) return;

	uint8_t earth_r = 122;
	uint8_t earth_g = 98;
	uint8_t earth_b = 70;
	if (Scen != NULL && Scen->Theater == THEATER_SNOW) {
		earth_r = 150;
		earth_g = 140;
		earth_b = 128;
	}
	int const ground_z = Map.Get_Height_GL(coord);

	// A cloud of dust over the worked ground.
	int const puffs = light ? 1 : 3;
	for (int i = 0; i < puffs; i++) {
		VisualPuffEntry p = {};
		p.X = static_cast<float>(coord.X + Vfx_Visual_Random(97) - 48);
		p.Y = static_cast<float>(coord.Y + Vfx_Visual_Random(97) - 48);
		p.Z = static_cast<float>(ground_z + 8);
		p.VelX = static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.25f;
		p.VelY = static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.25f;
		p.VelZ = 0.9f + static_cast<float>(Vfx_Visual_Random(6)) * 0.1f;
		p.StartRadius = light ? 2.0f : 3.0f;
		p.EndRadius = light ? 6.0f : 9.5f;
		p.R = static_cast<uint8_t>(std::min(255, earth_r + 46));
		p.G = static_cast<uint8_t>(std::min(255, earth_g + 46));
		p.B = static_cast<uint8_t>(std::min(255, earth_b + 40));
		p.MaxAlpha = static_cast<uint8_t>(light ? 54 : 90);
		int16_t life = static_cast<int16_t>(28 + Vfx_Visual_Random(12));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_DUST;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
	if (light) return;

	// Clods of earth thrown up and falling back.
	for (int i = 0; i < 6; i++) {
		VisualPuffEntry p = {};
		p.X = static_cast<float>(coord.X + Vfx_Visual_Random(49) - 24);
		p.Y = static_cast<float>(coord.Y + Vfx_Visual_Random(49) - 24);
		p.Z = static_cast<float>(ground_z + 6);
		p.VelX = static_cast<float>(Vfx_Visual_Random(13) - 6);
		p.VelY = static_cast<float>(Vfx_Visual_Random(13) - 6);
		p.VelZ = 18.0f + static_cast<float>(Vfx_Visual_Random(10));
		p.StartRadius = 1.8f;
		p.EndRadius = 1.2f;
		int const tone = Vfx_Visual_Random(21) - 10;
		p.R = static_cast<uint8_t>(std::clamp(static_cast<int>(earth_r) + tone, 0, 255));
		p.G = static_cast<uint8_t>(std::clamp(static_cast<int>(earth_g) + tone, 0, 255));
		p.B = static_cast<uint8_t>(std::clamp(static_cast<int>(earth_b) + tone, 0, 255));
		p.MaxAlpha = 220;
		int16_t life = static_cast<int16_t>(14 + Vfx_Visual_Random(5));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_CLOD;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}


void Spawn_Leap_Dust(Coord const & coord, float heading, float bias, int puffs, int clods, float power)
{
	Cell const cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	LandType const land = Map[cell].Land_Type();
	if (land == LAND_WATER) return;

	bool const snow = (Scen != NULL && Scen->Theater == THEATER_SNOW) || land == LAND_ICE;
	bool const paved = (land == LAND_ROAD || land == LAND_ROCK || land == LAND_RAILROAD || land == LAND_WALL);
	int const dust[3] = { snow ? 216 : 168, snow ? 228 : 148, snow ? 240 : 114 };
	int const earth[3] = { snow ? 190 : 122, snow ? 196 : 98, snow ? 204 : 70 };
	if (paved) {
		puffs = (puffs + 1) / 2;
		clods = 0;
	}
	float const ground_z = static_cast<float>(Map.Get_Height_GL(coord));
	float const ahead_x = std::cos(heading) * bias;
	float const ahead_y = -std::sin(heading) * bias;

	for (int i = 0; i < puffs; i++) {
		float const ang = (static_cast<float>(i) + static_cast<float>(Vfx_Visual_Random(64)) / 64.0f) * 6.2831853f / static_cast<float>(puffs);
		float const pace = (6.5f + static_cast<float>(Vfx_Visual_Random(16)) * 0.3f) * (0.6f + 0.4f * power);
		float const dir_x = std::cos(ang) + ahead_x;
		float const dir_y = std::sin(ang) + ahead_y;
		VisualPuffEntry p = {};
		p.X = static_cast<float>(coord.X) + dir_x * 26.0f;
		p.Y = static_cast<float>(coord.Y) + dir_y * 26.0f;
		p.Z = ground_z + 5.0f;
		p.VelX = dir_x * pace;
		p.VelY = dir_y * pace;
		p.VelZ = 0.6f + static_cast<float>(Vfx_Visual_Random(8)) * 0.1f;
		p.StartRadius = 4.0f;
		p.EndRadius = 8.0f + 5.0f * power + static_cast<float>(Vfx_Visual_Random(4));
		int const tone = Vfx_Visual_Random(19) - 9;
		p.R = static_cast<uint8_t>(std::clamp(dust[0] + tone, 0, 255));
		p.G = static_cast<uint8_t>(std::clamp(dust[1] + tone, 0, 255));
		p.B = static_cast<uint8_t>(std::clamp(dust[2] + tone, 0, 255));
		p.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(165.0f * (0.5f + 0.5f * power)), 60, 190));
		int16_t const life = static_cast<int16_t>(22 + static_cast<int>(8.0f * power) + Vfx_Visual_Random(8));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_DUST;
		p.Active = true;
		Vfx_Push_Puff(p);
	}

	for (int i = 0; i < clods; i++) {
		VisualPuffEntry p = {};
		p.X = static_cast<float>(coord.X + Vfx_Visual_Random(49) - 24);
		p.Y = static_cast<float>(coord.Y + Vfx_Visual_Random(49) - 24);
		p.Z = ground_z + 5.0f;
		p.VelX = static_cast<float>(Vfx_Visual_Random(25) - 12) + ahead_x * 12.0f;
		p.VelY = static_cast<float>(Vfx_Visual_Random(25) - 12) + ahead_y * 12.0f;
		p.VelZ = (15.0f + static_cast<float>(Vfx_Visual_Random(10))) * (0.6f + 0.4f * power);
		p.StartRadius = 2.6f;
		p.EndRadius = 1.8f;
		int const tone = Vfx_Visual_Random(21) - 10;
		p.R = static_cast<uint8_t>(std::clamp(earth[0] + tone, 0, 255));
		p.G = static_cast<uint8_t>(std::clamp(earth[1] + tone, 0, 255));
		p.B = static_cast<uint8_t>(std::clamp(earth[2] + tone, 0, 255));
		p.MaxAlpha = 240;
		int16_t const life = static_cast<int16_t>(14 + Vfx_Visual_Random(5));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_CLOD;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}


void Spawn_Vehicle_Exhaust(TechnoClass * vehicle, Coord const & coord, Dir256 facing, bool accelerating_or_turning)
{
	if (vehicle == NULL || !vehicle->Considered_Vehicle()) return;
	if (vehicle->TClass != NULL && vehicle->TClass->IsTrain) return;

	bool heavy = Is_Heavy_Vehicle(vehicle);
	bool const moving = vehicle->Is_Foot() && static_cast<FootClass const *>(vehicle)->Speed > 0.05;
	if (!heavy && (!accelerating_or_turning || !moving)) return;

	if (vehicle->RTTI == RTTI_UNIT) {
		UnitClass const * u = static_cast<UnitClass const *>(vehicle);
		if (u->Class != NULL &&
		    (u->Class->IsNonVehicle || u->Class->IsSmallVisceroid || u->Class->IsLargeVisceroid ||
		     u->Class->IsJellyfish || u->Class->IsLimpetDrone ||
		     u->Class->Speed == SPEED_HOVER ||
		     u->Class->Locomotor == CLSID_HoverLocomotion ||
		     u->Class->Locomotor == CLSID_LevitateLocomotion)) {
			return;
		}
	}

	Cell cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	float mass_alpha_k = 1.0f;
	if (TacticalMap != NULL) {
		Point2D view_px;
		TacticalMap->Coord_To_Pixel(coord, view_px);
		float const sx = static_cast<float>(view_px.X);
		float const sy = static_cast<float>(view_px.Y);
		if (!VehicleDustMath::In_View_Margin(
			sx, sy,
			static_cast<float>(TacticalRect.Width),
			static_cast<float>(TacticalRect.Height),
			VehicleDustMath::EMIT_MARGIN_PX)) {
			return;
		}
		static int _ExhaustBucketFrame = -1;
		static uint16_t _ExhaustBuckets[VehicleDustMath::MassGrid::ROWS][VehicleDustMath::MassGrid::COLS] = {};
		if (_ExhaustBucketFrame != Frame) {
			_ExhaustBucketFrame = Frame;
			std::memset(_ExhaustBuckets, 0, sizeof(_ExhaustBuckets));
		}
		int bx = 0, by = 0;
		if (VehicleDustMath::MassGrid::To_Bucket(sx, sy, bx, by)) {
			uint16_t const count = ++_ExhaustBuckets[by][bx];
			if (count >= 4) {
				return;
			}
			mass_alpha_k = 1.0f / std::sqrt(static_cast<float>(count));
		}
	}

	Coord ex_pos[2];
	float ex_dx[2] = {}, ex_dy[2] = {};
	GpuMeshPose::ExhaustStyle ex_style = GpuMeshPose::EXHAUST_DEFAULT;
	float ex_scale = 1.0f;
	int const ex_n = Vehicle3D::Exhausts(*vehicle, ex_pos, ex_dx, ex_dy, ex_style, ex_scale);
	if (ex_n == 0) {
		return;		// Suppressed (train, hover, drone, mine).
	}
	if (ex_n > 0) {
		for (int i = 0; i < ex_n; i++) {
			VisualPuffEntry p = {};
			p.X = static_cast<float>(ex_pos[i].X + Vfx_Visual_Random(7) - 3);
			p.Y = static_cast<float>(ex_pos[i].Y + Vfx_Visual_Random(7) - 3);
			p.Z = static_cast<float>(ex_pos[i].Z + Vfx_Visual_Random(4));
			float const push = (ex_style == GpuMeshPose::EXHAUST_STACK) ? (accelerating_or_turning ? 0.55f : 0.25f)
				: (ex_style == GpuMeshPose::EXHAUST_SIDE ? (accelerating_or_turning ? 1.55f : 0.9f) : (accelerating_or_turning ? 1.35f : 0.8f));
			p.VelX = ex_dx[i] * push + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.12f;
			p.VelY = ex_dy[i] * push + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.12f;
			p.VelZ = ((ex_style == GpuMeshPose::EXHAUST_STACK) ? (accelerating_or_turning ? 2.6f : 1.75f) : (accelerating_or_turning ? 1.4f : 0.9f))
				+ static_cast<float>(Vfx_Visual_Random(5)) * 0.10f;
			p.StartRadius = (heavy ? 1.8f : 1.3f) * ex_scale;
			p.EndRadius = (heavy ? (accelerating_or_turning ? 8.2f : 6.4f) : 4.6f) * ex_scale;
			int soot = (heavy ? (accelerating_or_turning ? 36 : 52) : 74) + Vfx_Visual_Random(14);
			p.R = static_cast<uint8_t>(soot);
			p.G = static_cast<uint8_t>(soot + 2);
			p.B = static_cast<uint8_t>(soot + 5);
			p.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>((heavy ? (accelerating_or_turning ? 142 : 102) : 64) * std::min(ex_scale, 1.15f) * mass_alpha_k), 24, 152));
			int16_t life = static_cast<int16_t>((heavy ? 32 : 20) + Vfx_Visual_Random(10));
			p.InitialLifetime = life;
			p.RemainingFrames = life;
			p.Kind = VPUFF_EXHAUST;
			p.Active = true;
			Vfx_Push_Puff(p);
		}
		return;
	}

	DirType rear_dir(static_cast<Dir256>((static_cast<int>(facing) + 128) & 0xFF));
	DirType side_dir(static_cast<Dir256>((static_cast<int>(facing) + 64) & 0xFF));
	Coord stack_coord = Move_Coord(coord, rear_dir, heavy ? 68 : 54);
	stack_coord = Move_Coord(stack_coord, side_dir, heavy ? 22 : 14);
	stack_coord.Z = coord.Z + (heavy ? 40 : 22);

	int puffs = (heavy && accelerating_or_turning) ? 2 : 1;
	double rear_rad = rear_dir.As_Radian();

	for (int i = 0; i < puffs; i++) {
		VisualPuffEntry p = {};
		Coord c = (i == 1)
			? Move_Coord(stack_coord, DirType(static_cast<Dir256>((static_cast<int>(facing) + 192) & 0xFF)), 44)
			: stack_coord;

		p.X = static_cast<float>(c.X + Vfx_Visual_Random(13) - 6);
		p.Y = static_cast<float>(c.Y + Vfx_Visual_Random(13) - 6);
		p.Z = static_cast<float>(c.Z + Vfx_Visual_Random(6));
		float const aft_speed = heavy ? (accelerating_or_turning ? 2.6f : 1.8f) : 2.8f;
		p.VelX = static_cast<float>(std::cos(rear_rad)) * aft_speed + static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.28f;
		p.VelY = static_cast<float>(-std::sin(rear_rad)) * aft_speed + static_cast<float>(Vfx_Visual_Random(9) - 4) * 0.28f;
		p.VelZ = (heavy ? (accelerating_or_turning ? 1.25f : 0.85f) : 0.65f) + static_cast<float>(Vfx_Visual_Random(5)) * 0.08f;
		p.StartRadius = heavy ? 1.8f : 1.3f;
		p.EndRadius = heavy ? (accelerating_or_turning ? 6.8f : 5.4f) : 3.8f;

		int soot = (heavy ? (accelerating_or_turning ? 58 : 74) : 108) + Vfx_Visual_Random(16);
		p.R = static_cast<uint8_t>(soot);
		p.G = static_cast<uint8_t>(soot + 3);
		p.B = static_cast<uint8_t>(soot + 7);
		int const base_alpha = heavy ? (accelerating_or_turning ? 74 : 48) : 28;
		p.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(base_alpha * mass_alpha_k), 10, 96));

		int16_t life = static_cast<int16_t>((heavy ? 20 : 13) + Vfx_Visual_Random(6));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_EXHAUST;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}


void Spawn_Rotor_Wash(Coord const & ground_coord, bool over_water, int strength_pct)
{
	if (strength_pct <= 0) return;

	Cell cell = ground_coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	float scale = std::clamp(static_cast<float>(strength_pct) / 100.0f, 0.25f, 1.25f);
	bool snow_theater = (Scen != NULL && Scen->Theater == THEATER_SNOW);

	if (over_water) {
		VisualPuffEntry ring = {};
		ring.X = static_cast<float>(ground_coord.X + Vfx_Visual_Random(17) - 8);
		ring.Y = static_cast<float>(ground_coord.Y + Vfx_Visual_Random(17) - 8);
		ring.Z = static_cast<float>(ground_coord.Z);
		ring.StartRadius = 5.0f;
		ring.EndRadius = 16.0f + 8.0f * scale;	// Was 26 + 10: rings reached ~1.5 cells.
		ring.R = 190;
		ring.G = 228;
		ring.B = 250;
		ring.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(115.0f * scale), 32, 136));
		ring.InitialLifetime = 24;
		ring.RemainingFrames = 24;
		ring.Kind = VPUFF_WATER_RIPPLE;
		ring.Active = true;
		Vfx_Push_Puff(ring);
		return;
	}

	CellClass const * cellptr = &Map[cell];
	LandType land = cellptr->Land_Type();
	if (land == LAND_ROCK || land == LAND_TUNNEL) return;

	uint8_t wash_r = snow_theater ? 220 : 176;
	uint8_t wash_g = snow_theater ? 232 : 156;
	uint8_t wash_b = snow_theater ? 245 : 122;
	if (!snow_theater && land == LAND_TIBERIUM) {
		wash_r = 148;
		wash_g = 164;
		wash_b = 110;
	}

	VisualPuffEntry ring = {};
	ring.X = static_cast<float>(ground_coord.X);
	ring.Y = static_cast<float>(ground_coord.Y);
	ring.Z = static_cast<float>(ground_coord.Z + 2);
	ring.StartRadius = 7.0f;
	ring.EndRadius = 18.0f + 8.0f * scale;	// Was 30 + 10: about one cell across, not two.
	ring.R = wash_r;
	ring.G = wash_g;
	ring.B = wash_b;
	ring.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(84.0f * scale), 24, 104));
	ring.InitialLifetime = 20;
	ring.RemainingFrames = 20;
	ring.Kind = VPUFF_ROTOR_RING;
	ring.Active = true;
	Vfx_Push_Puff(ring);

	for (int i = 0; i < 3; i++) {
		int ang_idx = Vfx_Visual_Random(256);
		DirType out_dir(static_cast<Dir256>(ang_idx));
		Coord start_c = Move_Coord(ground_coord, out_dir, 24 + Vfx_Visual_Random(24));
		double rad = out_dir.As_Radian();

		VisualPuffEntry p = {};
		p.X = static_cast<float>(start_c.X);
		p.Y = static_cast<float>(start_c.Y);
		p.Z = static_cast<float>(ground_coord.Z + 4);
		p.VelX = static_cast<float>(std::cos(rad)) * (3.2f * scale);
		p.VelY = static_cast<float>(-std::sin(rad)) * (3.2f * scale);
		p.VelZ = 0.45f;
		p.StartRadius = 2.5f;
		p.EndRadius = 7.5f * scale + 2.0f;
		p.R = wash_r;
		p.G = wash_g;
		p.B = wash_b;
		p.MaxAlpha = static_cast<uint8_t>(std::clamp(static_cast<int>(78.0f * scale), 22, 98));
		int16_t life = static_cast<int16_t>(18 + Vfx_Visual_Random(8));
		p.InitialLifetime = life;
		p.RemainingFrames = life;
		p.Kind = VPUFF_DUST;
		p.IsVehicleDust = true;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}


void Spawn_Muzzle_Particulates(Coord const & coord, Dir256 facing, bool heavy)
{
	Cell cell = coord.As_Cell();
	if (!Map.In_Radar(cell)) return;

	double rad = DirType(facing).As_Radian();
	float forward_x = static_cast<float>(std::cos(rad));
	float forward_y = static_cast<float>(-std::sin(rad));

	int count = heavy ? 4 : 2;
	for (int i = 0; i < count; i++) {
		VisualPuffEntry p = {};
		p.X = static_cast<float>(coord.X) + forward_x * (8.0f + static_cast<float>(i * 12));
		p.Y = static_cast<float>(coord.Y) + forward_y * (8.0f + static_cast<float>(i * 12));
		p.Z = static_cast<float>(coord.Z + 4);

		float speed = (heavy ? 4.5f : 3.2f) + static_cast<float>(Vfx_Visual_Random(5)) * 0.3f;
		p.VelX = forward_x * speed + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.2f;
		p.VelY = forward_y * speed + static_cast<float>(Vfx_Visual_Random(7) - 3) * 0.2f;
		p.VelZ = 0.8f + static_cast<float>(Vfx_Visual_Random(6)) * 0.15f;

		p.StartRadius = heavy ? 4.5f : 3.0f;
		p.EndRadius = heavy ? (14.0f + static_cast<float>(i * 4)) : (9.0f + static_cast<float>(i * 3));

		if (i == 0) {
			p.R = 255;
			p.G = 220;
			p.B = 110;
			p.MaxAlpha = 180;
			p.InitialLifetime = 8;
			p.RemainingFrames = 8;
		} else {
			int soot = 180 + Vfx_Visual_Random(40);
			p.R = static_cast<uint8_t>(soot);
			p.G = static_cast<uint8_t>(soot);
			p.B = static_cast<uint8_t>(soot);
			p.MaxAlpha = heavy ? 140 : 100;
			int16_t life = static_cast<int16_t>((heavy ? 28 : 20) + Vfx_Visual_Random(8));
			p.InitialLifetime = life;
			p.RemainingFrames = life;
		}

		p.Kind = VPUFF_MUZZLE;
		p.Active = true;
		Vfx_Push_Puff(p);
	}
}

