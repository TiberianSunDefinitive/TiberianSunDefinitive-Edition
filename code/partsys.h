/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "globals.h"
#include "object.h"
#include "vector.h"
#include "face.h"

#include "layer.hh"

template<class T> class DynamicVectorClass;
class ParticleSystemTypeClass;
class ObjectTypeClass;
class AbstractClass;
class ParticleClass;
class ParticleTypeClass;
class TechnoClass;

enum GroundMarkType {
	GROUND_MARK_TRACK,
	GROUND_MARK_FOOTPRINT
};

/*
 * Where a vehicle's wheels or treads meet the ground, in leptons: the middle of each contact strip measured from the
 * vehicle's centre line (positive to its left) and the strips' width. Left equals Right for a single strip.
 */
struct TrackGauge {
	short Left;
	short Right;
	short Contact;
};

struct GroundMarkEntry {
	Coord Location;
	Coord StartLocation;	// GROUND_MARK_TRACK only: start of a linked segment.
	Dir256 Facing;
	Dir256 StartFacing;		// GROUND_MARK_TRACK only: facing at StartLocation.
	unsigned int Serial;	// GROUND_MARK_TRACK only: detects ring-buffer reuse.
	GroundMarkType Type;
	int InitialLifetime;
	int RemainingFrames;
	int Width;
	TrackGauge Gauge;		// GROUND_MARK_TRACK only.
	float StartDist;		// GROUND_MARK_TRACK only: cumulative path distance (leptons) at StartLocation.
	float EndDist;			// GROUND_MARK_TRACK only: cumulative path distance (leptons) at Location.
	int VehicleID;			// GROUND_MARK_TRACK only: emitting unit ID (-1 if unlinked).
	uint8_t TrackFlags;		// GROUND_MARK_TRACK only: bit 0 tracked, bit 1 hard surface, bit 2 on bridge.
	uint8_t TrackSeed;		// GROUND_MARK_TRACK only: per-vehicle hash 0..255.
	bool LeftFoot;
	bool HasSegment;		// GROUND_MARK_TRACK only: connect StartLocation to Location.
	bool JoinedFrom;		// GROUND_MARK_TRACK only: starts where the previous segment ended.
	bool JoinedTo;			// GROUND_MARK_TRACK only: ends where the next segment starts.
	bool Active;
};

class GroundMarkSystem {
	public:
		static const int MAX_MARKS = 8192;
		static GroundMarkEntry Marks[MAX_MARKS];
		static int Head;

		static void Add_Track(Coord const & coord, Dir256 facing, TrackGauge const & gauge, int lifetime = 900, int vehicle_id = -1, bool is_tracked = false);
		/* Render-only: the vehicle's gauge, measured once per voxel body (fixed widths for one without a voxel). */
		static TrackGauge Track_Gauge(TechnoClass const * vehicle);
		/* size: 4 = infantry boot, >= 10 = walker (mech) foot. */
		static void Add_Footprint(Coord const & coord, Dir256 facing, bool left_foot, int lifetime = 500, int size = 4);
		/* Render-only gate: may this object leave ground marks (not hidden, cloaked, burrowed or unseen)? */
		static bool Can_Leave_Marks(TechnoClass const * object);

		// Footprint size for a walker, from its model, so a large walker prints a larger foot.
		static int Walker_Footprint_Size(TechnoClass const * walker);
		static void Update(void);
		static void Render(Rect const & cliprect);
		static void Render_Ground_Marks(Rect const & cliprect);
		static void Render_Particles(Rect const & cliprect);
		static void Clear(void);
};

void Spawn_Vehicle_Dust(TechnoClass * vehicle, Coord const & coord, Dir256 facing, double speed);
// Render only: dust and clods of earth thrown up over levelled ground; light gives a single puff.
void Spawn_Dig_Effects(Coord const & coord, bool light = false);
// Render only: dust and clods kicked up by a cliff leap. heading is the vehicle's, in radians; bias throws the dust
// ahead of it (1), behind it (-1) or all round (0).
void Spawn_Leap_Dust(Coord const & coord, float heading, float bias, int puffs, int clods, float power);
void Spawn_Vehicle_Exhaust(TechnoClass * vehicle, Coord const & coord, Dir256 facing, bool accelerating_or_turning);
void Spawn_Rotor_Wash(Coord const & ground_coord, bool over_water, int strength_pct = 100);
void Spawn_Muzzle_Particulates(Coord const & coord, Dir256 facing, bool heavy);
bool Is_Heavy_Vehicle(TechnoClass const * vehicle);

class ParticleSystemClass : public ObjectClass
{
		typedef ObjectClass BASECLASS;

	public:
		ParticleSystemClass(ParticleSystemTypeClass const * system, Coord const & coord1, AbstractClass * = NULL, AbstractClass * = NULL, Coord const & coord2 = COORD_NONE);
		ParticleSystemClass(void);
		virtual ~ParticleSystemClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual void Delete_Me(void) override { IsMarkedForDeletion = true; }

		virtual void Compute_CRC(CRCEngine & crc) const override;

		virtual RTTIType Fetch_RTTI(void) const override;

		virtual void Detach(AbstractClass const * target, bool all = true) override;;

		virtual bool Is_Inactive(void) const override;

		void Sparks_To_Use_Random_Direction(void) { IsRandomSparkDirection = true; }

		AbstractClass *Source_Object(void) const { return(Source); }
		AbstractClass *Target_Object(void) const { return(Target); }
		DynamicVectorClass<ParticleClass *> const & Particles(void) const { return(SystemParticles); }

		virtual void Draw_It(Point2D const & point, Rect const & cliprect) const override;
		virtual ObjectTypeClass const * Class_Of(void) const override;
		virtual LayerType In_Which_Layer(void) const override;
		virtual void AI(void) override;

		ParticleClass * Spawn_Held_Particle(Coord const & coord1, Coord const & coord2);
		ParticleClass * Spawn_Held_Particle_Random(Coord const & coord1, Coord const & coord2, int v);
		ParticleClass * Spawn_Particle(ParticleTypeClass *type, Coord const & coord);
		void Clear_System(void);
		bool Delete_Particle(int index);

	private:
		void Gas_AI(void);
		void Railgun_AI(void);
		void Smoke_AI(void);
		void Spark_AI(void);
		void Fire_AI(void);
		void Web_AI(void);

	public:
		/*
		 * This points to the particle system type that this system is an instance of. It
		 * supplies the particle to hold, the behavior to run, and every limit the system
		 * works within.
		 */
		ParticleSystemTypeClass * Class;
	private:
		/*
		 * This is the vector from the source object's center to where this system was
		 * created, expressed in leptons. It is applied every frame so that a system
		 * attached to a moving object trails along with it.
		 */
		Coord CoordOffset;

		/*
		 * These are the particles the system is currently holding. The system tends them
		 * every frame and is not considered spent until the last of them has died off.
		 */
		DynamicVectorClass<ParticleClass *> SystemParticles;

		/*
		 * This is the coordinate the system aims its particles at, taken from the target
		 * object if one was given. It is the far end of a railgun beam and the point that
		 * gas and smoke are thrown toward.
		 */
		Coord SpawnCoord;

		/*
		 * This points to the object the system emanates from, if any. The system rides along
		 * with it and marks itself for deletion should the source ever go away.
		 */
		AbstractClass * Source;

		/*
		 * This points to whatever the system is aimed at. For a system attached to a techno
		 * source this is the source's own TarCom, so the effect follows the shooter's aim.
		 */
		AbstractClass * Target;
	public:
		/*
		 * This is the interval, in game frames, between rounds of particle spawning. It
		 * starts at the type's value and grows by the Slowdown amount each round, so the
		 * system thins out and finally quits once it passes the type's spawn cutoff.
		 */
		float SpawnFrames;

		/*
		 * This is the number of game frames this system has left to live. It counts down
		 * every frame, and the system marks itself for deletion on reaching zero however
		 * much spawning it had left to do.
		 */
		int Lifetime;

		/*
		 * This is the number of frames a spark system has left to throw sparks for. It counts
		 * down every frame and the system is marked for deletion when it runs out.
		 */
		int SparkSpawnFrames;

		/*
		 * This is the radius of the light a spark system casts. It wanders up and down by
		 * three each frame, between 17 and 41, which is what gives the light its flicker.
		 */
		int SparkRadius;

		/*
		 * If this system has stopped spawning and is waiting to die, then this flag will be
		 * true. It lingers until the last of its particles is gone so that they are not cut
		 * off in mid air.
		 */
		bool IsMarkedForDeletion;

		/*
		 * If sparks should fly out along a randomly chosen bias rather than the direction
		 * the type specifies, then this flag will be true. It is what makes two otherwise
		 * identical spark bursts look different.
		 */
		bool IsRandomSparkDirection;

};
