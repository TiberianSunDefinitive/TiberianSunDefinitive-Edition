/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "hitsparksmath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

/*
 * The numbers behind rollerfx.h, free of engine types so that they can be tested. Presentation only: every random
 * choice is a hash of a seed, never a simulation random number.
 */
namespace RollerFXMath
{
	/*
	 * The drums. A model listed here ships <IMAGE>WH00.VXL .. <IMAGE>WHnn.VXL beside its own VXL (made by
	 * modernization/tools/vxlmotion/rollers.py): the whole model with its drums turned by k / (nn + 1) of a groove
	 * pitch. Rising k is the only direction. Variant 0 is the resting pose WITH grooves, so it stands for the type's
	 * own model, which has none, at rest too.
	 */
	inline bool Has_Drums(char const * image)
	{
		return(image != nullptr && _stricmp(image, "SUBTANK") == 0);
	}

	enum DriveType : int
	{
		DRIVE_REST,
		DRIVE_TRAVEL,
		DRIVE_DIG,
		DRIVE_BITE
	};

	constexpr double TRAVEL_SPEED = 1.0;		// Leptons a tick from which the vehicle counts as under way.

	constexpr DriveType Drive(bool disabled, bool biting, bool digging, double speed)
	{
		if (disabled) {
			return(DRIVE_REST);
		}
		if (biting) {
			return(DRIVE_BITE);
		}
		if (digging) {
			return(DRIVE_DIG);
		}
		return(speed >= TRAVEL_SPEED ? DRIVE_TRAVEL : DRIVE_REST);
	}

	// Variants a second: at 60 pictures a second 0.75, 2 and 3 a picture.
	constexpr double Rate_Of(DriveType drive)
	{
		return(drive == DRIVE_BITE ? 180.0 : drive == DRIVE_DIG ? 120.0 : drive == DRIVE_TRAVEL ? 45.0 : 0.0);
	}

	constexpr double SPIN_UP = 180.0 / 0.30;	// Change of the rate a second: from rest to biting in 0.3 s ...
	constexpr double SPIN_DOWN = 180.0 / 0.45;	// ... and back in 0.45 s.
	constexpr double MAX_STEP = 3.5;			// Variants a picture: past a quarter of the pitch the grooves lose their direction.
	constexpr double MAX_DT = 0.1;				// Seconds; the time a vehicle was not drawn is not caught up.

	struct Drum
	{
		double Phase = 0.0;		// Variants, 0 .. count.
		double Rate = 0.0;		// Variants a second.
	};

	/*
	 * The drums of the 3D model (vehicle3d.h) run on the same clock. They have two rows of teeth where the voxel's have one
	 * groove, so a turn of the same speed brings a row half way to the next one's place twice as early: per picture they are
	 * held back to MODEL_STEP, well under a third of the way between two rows, and never seem to stand or to run backward.
	 */
	constexpr int GROOVE_VARIANTS = 16;			// Variants from one groove to the next, a quarter of a turn.
	constexpr int MODEL_ROWS = 8;				// Rows of teeth round a drum of the model.
	constexpr double MODEL_STEP = 0.29 * GROOVE_VARIANTS * 4 / MODEL_ROWS;

	inline void Advance(Drum & drum, DriveType drive, double dt, int count, double step = MAX_STEP)
	{
		if (count <= 1 || !(dt > 0.0)) {
			return;
		}
		dt = std::min(dt, MAX_DT);
		double const target = Rate_Of(drive);
		double const before = drum.Rate;
		drum.Rate = (target > before) ? std::min(target, before + SPIN_UP * dt) : std::max(target, before - SPIN_DOWN * dt);
		drum.Phase = std::fmod(drum.Phase + std::min(0.5 * (before + drum.Rate) * dt, step), double(count));
	}

	inline int Variant(Drum const & drum, int count)
	{
		return(std::clamp(static_cast<int>(drum.Phase), 0, std::max(count - 1, 0)));
	}

	// How far the model's drums are turned, radians: 0 .. a quarter of a turn, after which they look the same.
	inline float Angle(Drum const & drum)
	{
		return(static_cast<float>(drum.Phase / GROOVE_VARIANTS * 1.5707963267948966));
	}


	// What the drums are working on.
	enum StuffType : uint8_t
	{
		STUFF_FLESH,		// Nothing of its own: the kill's spray and stain are the damage effects'.
		STUFF_METAL,
		STUFF_MASONRY,
		STUFF_WOOD
	};


	// The pinch line between the drums, in the vehicle's frame (leptons).
	constexpr float PINCH_FORWARD = 188.0f;
	constexpr float PINCH_UP = 72.0f;
	constexpr float PINCH_SIDE = 70.0f;			// How far off the middle the bite sits at most ...
	constexpr float PINCH_JITTER = 28.0f;		// ... and how far off that a grain starts, still on the drum (98).


	/*
	 * A bite comes every 6 to 8 frames. What it throws is spread over PERIOD frames and its glow over two of them,
	 * so a run of bites reads as one steady stream and never as shots.
	 */
	constexpr float PERIOD = 7.0f;

	inline float Glow_Level(float age)
	{
		return(std::max(0.0f, 1.0f - std::fabs(age - PERIOD) / PERIOD));
	}


	inline float Hash(uint32_t seed, uint32_t n)
	{
		return(HitSparksMath::Hash(seed, n));
	}

	// An offset from the pinch: Back is away from the target, over the hull.
	struct Offset
	{
		float Back = 0.0f, Side = 0.0f, Up = 0.0f;
	};

	struct Grain
	{
		bool Live = false;
		Offset Head;
		Offset Tail;
		float Left = 0.0f;		// 1 at birth .. 0 at the end of its life.
	};

	struct Throw
	{
		float LifeMin, LifeMax;		// Frames.
		float BackMin, BackMax;		// Leptons a frame.
		float Side;					// To either side.
		float UpMin, UpMax;
		float Gravity;
		float Tail;					// Frames of flight a streak shows.
	};

	constexpr Throw SPARK = { 8.0f, 15.0f, 5.0f, 12.0f, 4.0f, 8.0f, 14.0f, 1.2f, 1.6f };
	constexpr Throw EMBER = { 20.0f, 34.0f, 2.5f, 5.5f, 2.5f, 8.0f, 12.0f, 0.65f, 0.8f };
	constexpr Throw CLOD = { 16.0f, 26.0f, 1.5f, 6.0f, 5.0f, 6.0f, 11.0f, 1.0f, 0.0f };

	constexpr float RISE_FRAMES = 2.0f;			// A grain climbs the drum's face this long before it goes back over it.
	constexpr float GRAIN_LIFE_MAX = PERIOD + 34.0f;

	// Grain i of count thrown by the bite seeded 'seed', 'age' frames after it.
	inline Grain Grain_At(Throw const & t, uint32_t seed, int i, int count, float age)
	{
		Grain g;
		uint32_t const s = HitSparksMath::Mix(seed, 700u + static_cast<uint32_t>(i));
		float const a = age - PERIOD * (static_cast<float>(i) + Hash(s, 1u)) / static_cast<float>(std::max(count, 1));
		float const life = t.LifeMin + (t.LifeMax - t.LifeMin) * Hash(s, 2u);
		if (a < 0.0f || a >= life) {
			return(g);
		}
		float const back = t.BackMin + (t.BackMax - t.BackMin) * Hash(s, 3u);
		float const side = (Hash(s, 4u) * 2.0f - 1.0f) * t.Side;
		float const up = t.UpMin + (t.UpMax - t.UpMin) * Hash(s, 5u);
		float const start = (Hash(s, 6u) * 2.0f - 1.0f) * PINCH_JITTER;
		auto at = [&](float f) {
			Offset o;
			o.Back = back * std::max(0.0f, f - RISE_FRAMES);
			o.Side = start + side * f;
			o.Up = up * f - 0.5f * t.Gravity * f * f;
			return(o);
		};
		g.Live = true;
		g.Head = at(a);
		g.Tail = at(std::max(0.0f, a - t.Tail));
		g.Left = 1.0f - a / life;
		return(g);
	}


	// How many of each a bite throws. level is the Impact sparks option: 0 off, 1 normal, 2 strong.
	struct Load
	{
		int Sparks = 0;
		int Embers = 0;
		int Clods = 0;
		int Dust = 0;
		bool Glow = false;
	};

	inline Load Load_Of(StuffType stuff, uint32_t seed, int level)
	{
		Load l;
		float const h = Hash(seed, 11u);
		if (stuff == STUFF_METAL) {
			l.Sparks = (level <= 0) ? 0 : (level == 1) ? 5 : 9;
			l.Embers = (level > 0 && h < 0.35f) ? 1 : 0;
			l.Glow = level > 0;
		} else if (stuff == STUFF_MASONRY) {
			l.Sparks = (level > 0 && h < 0.30f) ? level : 0;
			l.Clods = 2;
			l.Dust = 1;
		} else if (stuff == STUFF_WOOD) {
			l.Clods = 2;
			l.Dust = 1;
		}
		return(l);
	}


	// The shudder of the nose, radians: the pinch is about 200 leptons from the pivot, so 0.02 is half a pixel.
	constexpr float Shudder_Pitch(StuffType stuff)
	{
		return(stuff == STUFF_METAL ? 0.020f : stuff == STUFF_MASONRY ? 0.018f : 0.0f);
	}

	constexpr float SHUDDER_HOLD = 9.0f;		// Frames after a bite it keeps its strength: longer than the gap between two.
	constexpr float SHUDDER_FADE = 6.0f;

	// Strength 0..1 from the frames since the first and the last bite of a run.
	inline float Shudder_Level(float since_first, float since_last)
	{
		float const in = std::clamp(since_first / 6.0f, 0.0f, 1.0f);
		float const out = std::clamp(1.0f - (since_last - SHUDDER_HOLD) / SHUDDER_FADE, 0.0f, 1.0f);
		return(in * out);
	}

	// -1 .. 1, two unrelated beats so that it does not look like a wave.
	inline float Shudder_Wave(double seconds, float offset)
	{
		double const t = std::fmod(seconds, 1000.0);
		return(static_cast<float>(0.6 * std::sin(t * 6.2831853 * 13.0 + offset) + 0.4 * std::sin(t * 6.2831853 * 21.7 + 1.3 + offset)));
	}
}
