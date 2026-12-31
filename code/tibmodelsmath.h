/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshbuilding.h"
#include "rampcorners.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

/*
 * How the cells of a Tiberium field are chosen, placed and grown (tibmodels.h). No engine or bgfx types, so the unit test includes it alone.
 * Mesh axes: +x is the map's +x, +y the map's -y, z up; a cell is CELL_SIDE units square with the origin in its middle on the ground.
 * vs_tibmodels.sc has Ground, Piece_Out, Turn and the shadow's place in the same words.
 */
namespace TibModelsMath
{
	int const STAGES = 12;				// OverlayData 0 to 11.
	int const VARIANTS_MAX = 4;
	int const BUCKETS = 4;				// The cells of a file are drawn in so many lots by stage, each with its own number of indices.
	int const STAGES_PER_BUCKET = STAGES / BUCKETS;

	float const CELL_SIDE = 33.94112550f;
	float const LEVEL_RISE = 13.85640646f;		// One height level: 12 px of the screen, over the 0.8660254 a unit of height is there.
	float const HEIGHT_KEYS = 1.15470054f;		// Depth keys a unit of height is nearer.
	float const FLOOR_DEEP = 0.3f;				// Nothing deeper in the ground than this is drawn.
	float const GROW_SECONDS = 0.6f;
	float const NOTHING = -1.0f;				// The stage of a cell that shows nothing.

	// The levels of detail and where one goes over into the next (camera zoom).
	enum { LEVEL_FAR, LEVEL_LOW, LEVEL_NEAR, LEVELS };
	float const LOW_FROM = 1.35f;
	float const LOW_WHOLE = 1.65f;
	float const NEAR_FROM = 2.55f;
	float const NEAR_WHOLE = 2.95f;


	inline uint32_t Mix(uint32_t h)
	{
		h ^= h >> 16;
		h *= 0x7feb352du;
		h ^= h >> 15;
		h *= 0x846ca68bu;
		h ^= h >> 16;
		return(h);
	}


	inline uint32_t Place_Hash(int x, int y)
	{
		return(Mix(uint32_t(x) * 0x9e3779b9u + uint32_t(y) * 0x85ebca6bu));
	}


	/// The model of a cell and its quarter turns. Every two by two cells hold all four models in an order of their own, so a model never
	/// stands beside itself inside them and seldom across their edge; the turn is drawn for each cell.
	struct Look
	{
		int Variant = 0;
		int Turn = 0;
	};

	inline Look Look_Of(int x, int y, int variants)
	{
		uint32_t h = Place_Hash(x >> 1, y >> 1);
		int order[VARIANTS_MAX] = { 0, 1, 2, 3 };
		for (int i = VARIANTS_MAX - 1; i > 0; --i) {
			std::swap(order[i], order[int((h & 0xffffu) * uint32_t(i + 1) >> 16)]);
			h = Mix(h + 0x9e3779b9u);
		}
		Look look;
		look.Variant = order[(x & 1) | ((y & 1) << 1)] % std::max(variants, 1);
		look.Turn = int(Place_Hash(x, y) >> 30);
		return(look);
	}


	/// What a cell shows: the way from one stage to another. From and To are equal once it is there.
	struct Growth
	{
		float From = NOTHING;
		float To = NOTHING;
		double Start = 0.0;		// Game seconds.

		void Set(float stage)
		{
			From = To = stage;
		}

		/// The stage shown now. A clock that has gone back belongs to another game and ends the way.
		float At(double now)
		{
			if (From == To) {
				return(To);
			}
			double const t = (now - Start) / GROW_SECONDS;
			if (!(t >= 0.0 && t < 1.0)) {
				From = To;
				return(To);
			}
			return(From + (To - From) * GpuMeshBuilding::Smoothstep(0.0f, 1.0f, float(t)));
		}

		/// Aims at another stage. The way begins at what is shown now.
		void Aim(float stage, double now)
		{
			if (stage == To) {
				return;
			}
			From = At(now);
			To = stage;
			Start = now;
		}
	};


	/// How far a piece of a stage stands out of the ground when the cell shows this stage: 0 it is under it, 1 it is up.
	inline float Piece_Out(float shown, float stage)
	{
		return(std::clamp(shown - stage + 1.0f, 0.0f, 1.0f));
	}


	/// The last stage of which anything stands out of the ground; -1 when nothing does.
	inline int Last_Stage(float shown)
	{
		return(shown <= NOTHING ? -1 : std::clamp(int(std::ceil(shown)), 0, STAGES - 1));
	}


	/// The heights of a cell's corners over its draw point, mesh units, in the order of RampCorners.
	inline void Corners(int ramp, float (&out)[4])
	{
		for (int i = 0; i < 4; ++i) {
			out[i] = (ramp > 0 && ramp < RampCorners::COUNT) ? float(RampCorners::Levels[ramp][i]) * LEVEL_RISE : 0.0f;
		}
	}


	/// The ground's height under a place of the cell; past the cell's edge that of the edge.
	inline float Ground(float const (&corners)[4], float x, float y)
	{
		float const u = std::clamp(0.5f + x / CELL_SIDE, 0.0f, 1.0f);
		float const v = std::clamp(0.5f - y / CELL_SIDE, 0.0f, 1.0f);
		float const above = corners[0] + (corners[1] - corners[0]) * u;
		float const below = corners[3] + (corners[2] - corners[3]) * u;
		return(above + (below - above) * v);
	}


	inline void Turn(int turn, float & x, float & y)
	{
		float const c[4] = { 1.0f, 0.0f, -1.0f, 0.0f };
		float const cosine = c[turn & 3];
		float const sine = c[(turn + 3) & 3];
		float const tx = cosine * x - sine * y;
		y = sine * x + cosine * y;
		x = tx;
	}


	/// Where a place lies on the screen, px from the draw point, right and down.
	inline void To_Screen(float x, float y, float z, float & sx, float & sy)
	{
		sx = 0.70710678f * (x + y);
		sy = 0.35355339f * (x - y) - 0.86602540f * z;
	}


	/// How far a unit of height throws its shadow over level ground, mesh axes. stretch, right, down: the painted shadow's length and
	/// direction on the screen (projshadowmath.h).
	inline void Shadow_Way(float stretch, float right, float down, float (&way)[2])
	{
		float const px = 0.86602540f * stretch * right;
		float const py = 0.86602540f * stretch * down;
		way[0] = 0.70710678f * (px + 2.0f * py);
		way[1] = 0.70710678f * (px - 2.0f * py);
	}


	/// The depth key of a place of a cell (smaller is nearer), as fs_gpumesh.sc has it. row: whole tactical row; z_adjust: that of the cell's draw.
	inline float Depth_Key(int z_adjust, float row, float height)
	{
		return(float(0x8000 + z_adjust) - std::floor(row) - HEIGHT_KEYS * height);
	}


	struct LevelShare
	{
		int Level = LEVEL_FAR;
		float Dither = 0.0f;		// As GpuMeshInstance::LodDither: 0 whole, else the two halves' signed shares.
	};

	/// The levels a camera zoom shows, one or two that go over into each other. have: a bit for each level that is loaded; the nearest takes a missing one's place.
	inline int Levels_At(float zoom, unsigned have, LevelShare (&out)[2])
	{
		if ((have & ((1u << LEVELS) - 1u)) == 0u) {
			return(0);
		}
		auto const nearest = [have](int level) {
			for (int off = 0; off < LEVELS; ++off) {
				if (level + off < LEVELS && ((have >> (level + off)) & 1u)) return(level + off);
				if (level - off >= 0 && ((have >> (level - off)) & 1u)) return(level - off);
			}
			return(level);
		};
		bool const close = zoom > 0.5f * (LOW_WHOLE + NEAR_FROM);
		float const t = close ? GpuMeshBuilding::Lod_Transition_Share(zoom, NEAR_FROM, NEAR_WHOLE) : GpuMeshBuilding::Lod_Transition_Share(zoom, LOW_FROM, LOW_WHOLE);
		int const from = nearest(close ? LEVEL_LOW : LEVEL_FAR);
		int const to = nearest(close ? LEVEL_NEAR : LEVEL_LOW);
		if (from != to && GpuMeshBuilding::Lod_Transition_Active(t)) {
			out[0].Level = from;
			out[0].Dither = -t;
			out[1].Level = to;
			out[1].Dither = t;
			return(2);
		}
		out[0].Level = (t >= 1.0f) ? to : from;
		out[0].Dither = 0.0f;
		return(1);
	}


	/// Counts how many indices show each stage and all before it. False when the pieces do not come in the order of their stages, or
	/// when no piece has one: that is not the model of a field.
	template<class StageOf>
	bool Count_Stages(uint32_t index_count, StageOf stage_of, uint32_t (&count)[STAGES])
	{
		int last = 0;
		std::fill(count, count + STAGES, 0u);
		for (uint32_t i = 0; i + 2 < index_count; i += 3) {
			int const stage = stage_of(i);
			if (stage < last || stage >= STAGES || stage_of(i + 1) != stage || stage_of(i + 2) != stage) {
				return(false);
			}
			last = stage;
			count[stage] = i + 3;
		}
		for (int s = 1; s < STAGES; ++s) {
			count[s] = std::max(count[s], count[s - 1]);
		}
		return(last > 0);
	}
}
