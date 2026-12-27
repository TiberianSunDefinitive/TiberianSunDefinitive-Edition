/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * GPU world view cliff collapse (cliffcollapse.h, docs/gpu_damage_look.md "Cliff collapse"). Render-only: reads the map
 * while a frame is recorded and hands plain values to gputerrain.cpp, gpucfx.h, gpupost.h and gpulight.h. Never changes
 * game state, never draws a simulation random number.
 */

#include "always.h"

#include "cliffcollapse.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "cell.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "gpupost.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "ion.h"
#include "isotype.h"
#include "isotype.hh"
#include "rampcorners.h"
#include "renderinterp.h"
#include "softterrain.h"
#include "rgb.h"
#include "scenario.h"
#include "session.h"
#include "shaderfx.h"
#include "soilmath.h"
#include "tactical.h"

#include <algorithm>
#include <cmath>
#include <vector>


namespace {

namespace CM = CliffMath;
namespace CL = CliffMath::Look;

float const LEPTONS_TO_PX = 33.94f / 256.0f;
float const GROUND_PX_PER_CELL = 34.0f;

struct Piece
{
	int CellX, CellY;
	int ITType, SubTile, Icon, Height;
};

struct Event
{
	bool Used = false;
	int Frame = 0;
	float Start = -1.0f;			// Render clock of the first frame that saw it.
	float Delay = 0.0f;				// A chained section waits this long.
	unsigned Seed = 0;
	int Sections = 1;
	int Cells = 0;
	int FallCX = 0, FallCY = 1;		// Fall direction in cells.
	float FallSX = 0.0f, FallSY = 1.0f;
	float Scale = 1.0f;
	int Kind = CM::COLLAPSE_ROCK;
	Coord Centre;
	Coord Foot;
	CM::Material Mat = {};
	std::vector<Piece> Pieces;
	std::vector<Cell> Neighbours;
};

Event _Events[CL::EVENT_POOL];
int _Head = 0;
int _LastFrame = -1;
int _ChainFrame = -100000;
int _ChainCellX = 0, _ChainCellY = 0;
int _ChainCount = 0;
int _Quads = 0;


float Clock(void)
{
	return static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
}


// What the player may see at a point (as damagefx.cpp): in the local radar, mapped, not fogged.
bool Visible(Coord const & c)
{
	if (TacticalMap == nullptr) {
		return false;
	}
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	if (Debug_Map || Debug_Unshroud) {
		return true;
	}
	if (MainWindow) {
		if (!EdgeScenery::Is_Uncovered(cell)) {
			return false;
		}
	}
	if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return false;
	}
	return true;
}


void Project(Coord const & c, float & x, float & y)
{
	Point2D p(0, 0);
	TacticalMap->Coord_To_Pixel(c, p);
	x = static_cast<float>(p.X);
	y = static_cast<float>(p.Y);
}


float Depth(Coord const & c, float bias)
{
	return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - bias;
}


float Ground_Depth(Coord const & at, float margin)
{
	Cell const cell = at.As_Cell();
	Coord g = at;
	g.Z = Map.Get_Height_GL(at);
	float x, y;
	Project(g, x, y);
	int stored = 0;
	if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
		return static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin;
	}
	return Depth(g, margin);
}


float H(unsigned a, unsigned b)
{
	return CM::Hash01(a, b);
}


Coord Cell_Centre(int x, int y)
{
	Cell const cell(x, y);
	if (!Map.In_Radar(cell)) {
		return Coord(0, 0, 0);
	}
	Coord c = Map[cell].Cell_Coord();
	c.Z = Map.Get_Height_GL(c);
	return c;
}


// A point 'along' leptons down the fall line and 'across' leptons to the side of a start point, on the ground.
Coord Along(Event const & ev, Coord const & from, float along, float across)
{
	Coord c = from;
	float const len = std::sqrt(static_cast<float>(ev.FallCX * ev.FallCX + ev.FallCY * ev.FallCY));
	float const fx = (len > 0.0f) ? static_cast<float>(ev.FallCX) / len : 0.0f;
	float const fy = (len > 0.0f) ? static_cast<float>(ev.FallCY) / len : 1.0f;
	c.X += static_cast<int>(fx * along - fy * across);
	c.Y += static_cast<int>(fy * along + fx * across);
	return c;
}


GpuCfxShape Shape(int list, int blend, int kind, float seed, float now, float r, float g, float b, float a)
{
	GpuCfxShape s;
	s.List = list;
	s.Blend = blend;
	s.Kind = kind;
	s.Seed = seed;
	s.Time = now;
	s.R = r;
	s.G = g;
	s.B = b;
	s.A = std::min(1.0f, std::max(0.0f, a));
	return s;
}


bool Room(void)
{
	return _Quads < CL::MAX_QUADS_PER_EVENT * CL::EVENT_POOL;
}


void Puff(Coord const & at, float rad, float r, float g, float b, float a, float u, float seed, float now, float turbulence, float bias)
{
	if (a <= 0.004f || !Room()) {
		return;
	}
	float x, y;
	Project(at, x, y);
	GpuCfxShape s = Shape(GPU_CFX_WORLD, GPU_CFX_ALPHA, GPU_CFX_PUFF, seed, now, r, g, b, a);
	s.Age = std::clamp(u, 0.0f, 1.0f);
	s.P[0] = rad;
	s.P[2] = turbulence;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rad, rad * 0.75f, Depth(at, bias));
	_Quads++;
}


void Stain(Coord const & at, float rx, float r, float g, float b, float a, float seed, float now, float rag)
{
	if (a <= 0.004f || !Room()) {
		return;
	}
	Coord g0 = at;
	g0.Z = Map.Get_Height_GL(at);
	float x, y;
	Project(g0, x, y);
	GpuCfxShape s = Shape(GPU_CFX_GROUND, GPU_CFX_ALPHA, GPU_CFX_STAIN, seed, now, r, g, b, a);
	s.P[2] = rag;
	GpuCfx_Box(s, x + 0.5f, y + 0.5f, rx, rx * 0.5f, Ground_Depth(at, 3.0f));
	_Quads++;
}


void Touch(Event & ev)
{
	if (ev.Start < 0.0f) {
		ev.Start = Clock();
	}
}


float Age(Event & ev)
{
	Touch(ev);
	float since = Clock() - ev.Start;
	// The clock wraps every 10000 game seconds (under 20 minutes at Fastest): an event running across it carries on.
	if (since < 0.0f) {
		since += 10000.0f;
	}
	return since - ev.Delay;
}


bool Event_Visible(Event const & ev)
{
	return Visible(ev.Centre) || Visible(ev.Foot);
}


// The side of the footprint with the lowest ground, as a direction in cells.
void Pick_Fall(Event & ev, int ox, int oy, int w, int h)
{
	auto side = [](int x0, int y0, int x1, int y1) {
		int sum = 0;
		int n = 0;
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				Cell const c(x, y);
				if (Map.In_Radar(c)) {
					sum += Map[c].Height * 16;
					n++;
				}
			}
		}
		return (n > 0) ? sum / n : 100000;
	};
	int const west = side(ox - 2, oy, ox - 1, oy + h - 1);
	int const east = side(ox + w, oy, ox + w + 1, oy + h - 1);
	int const north = side(ox, oy - 2, ox + w - 1, oy - 1);
	int const south = side(ox, oy + h, ox + w - 1, oy + h + 1);
	int best = south;
	ev.FallCX = 0;
	ev.FallCY = 1;
	if (north < best) {
		best = north;
		ev.FallCX = 0;
		ev.FallCY = -1;
	}
	if (east < best) {
		best = east;
		ev.FallCX = 1;
		ev.FallCY = 0;
	}
	if (west < best) {
		ev.FallCX = -1;
		ev.FallCY = 0;
	}
	CM::Fall_Screen(ev.FallCX, ev.FallCY, ev.FallSX, ev.FallSY);
}


CM::GroundKind Ground_Kind_At(int x, int y)
{
	switch (GpuTerrain_Ground_Class_At(x, y)) {
		case GROUND_SAND:
		case GROUND_LAT_SAND:
			return CM::DUSTGROUND_SAND;
		case GROUND_CRYSTAL:
			return CM::DUSTGROUND_CRYSTAL;
		case GROUND_SWAMP:
			return CM::DUSTGROUND_SWAMP;
		case GROUND_MOLD:
			return CM::DUSTGROUND_MOLD;
		case GROUND_ICE:
		case GROUND_ICE_CRACKED:
			return CM::DUSTGROUND_ICE;
		default:
			return CM::DUSTGROUND_ROCK;
	}
}


void Colour_Of(Cell const & cell, float & r, float & g, float & b)
{
	RGBClass low;
	RGBClass high;
	Map[cell].Cell_Color(low, high);
	r = 0.5f * static_cast<float>(low.Get_Red() + high.Get_Red()) / 255.0f;
	g = 0.5f * static_cast<float>(low.Get_Green() + high.Get_Green()) / 255.0f;
	b = 0.5f * static_cast<float>(low.Get_Blue() + high.Get_Blue()) / 255.0f;
}


// Dev page "Damage, blood and repair" scales it, as the other damage effects.
float Strength(void)
{
	return Dev_Look(DEVLOOK_DAMAGE);
}


// The first frames of an event, before its cliff has let go: stones and dust trickle down the face.
void Draw_Trickle(Event & ev, float age, float now, float dev)
{
	CM::CollapseStyle const & style = CM::Style_For(ev.Kind);
	if (age < 0.0f || age > (CL::SHUDDER_S + CL::RELEASE_SPREAD_S) * style.TrickleTimeMult || ev.Pieces.empty()) {
		return;
	}
	float const trickle_life = 0.9f * style.TrickleTimeMult;
	int const n = static_cast<int>(std::min(14.0f, 7.0f * ev.Scale));
	for (int i = 0; i < n; ++i) {
		unsigned const s = CM::Mix(ev.Seed, 40u + static_cast<unsigned>(i));
		Piece const & p = ev.Pieces[s % ev.Pieces.size()];
		float const t0 = H(s, 1u) * (CL::SHUDDER_S * 0.9f * style.TrickleTimeMult);
		float const t = age - t0;
		if (t < 0.0f || t > trickle_life) {
			continue;
		}
		Coord c = Cell_Centre(p.CellX, p.CellY);
		float const ground = static_cast<float>(c.Z);
		float const top = static_cast<float>(p.Height * LEVEL_LEPTON_H) + 60.0f;
		c.X += static_cast<int>((H(s, 2u) - 0.5f) * 180.0f);
		c.Y += static_cast<int>((H(s, 3u) - 0.5f) * 180.0f);
		c.Z = static_cast<int>(std::max(ground, top - 0.5f * CL::CHUNK_GRAVITY * t * t));
		if (!Visible(c)) {
			continue;
		}
		float const u = t / trickle_life;
		Puff(c, CL::CHUNK_PX * style.ChunkSizeMult * (0.8f + H(s, 4u)), ev.Mat.ChunkR, ev.Mat.ChunkG, ev.Mat.ChunkB, CL::CHUNK_A * (1.0f - u * u) * dev, u, H(s, 5u), now, 0.2f, 14.0f);
		Coord d = c;
		d.Z = static_cast<int>(ground + 20.0f + 90.0f * u);
		Puff(d, 5.0f + 7.0f * u, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, CL::TRICKLE_A * ev.Mat.DustA * CM::Puff_Envelope(u) * dev, u, H(s, 6u), now, 0.6f, 16.0f);
	}
}


// The collapse: the rolling dust front, bouncing chunks, the ground ring and its bend, the pressure shimmer.
void Draw_Fall(Event & ev, CM::Timeline const & tl, float now, float dev)
{
	if (tl.FallAge <= 0.0f || ev.Pieces.empty()) {
		return;
	}
	float const since = tl.FallAge;
	float const life = CL::DUST_LIFE_S * ev.Mat.Life;
	float const dir_x = static_cast<float>(ev.FallCX);
	float const dir_y = static_cast<float>(ev.FallCY);

	int const step = std::max(1, static_cast<int>(ev.Pieces.size()) / 24);
	for (size_t pi = 0; pi < ev.Pieces.size(); pi += static_cast<size_t>(step)) {
		Piece const & p = ev.Pieces[pi];
		Coord const base = Cell_Centre(p.CellX, p.CellY);
		float const top = static_cast<float>(p.Height * LEVEL_LEPTON_H);
		for (int j = 0; j < CL::DUST_PER_CELL; ++j) {
			unsigned const s = CM::Mix(ev.Seed, 1000u + static_cast<unsigned>(pi) * 8u + static_cast<unsigned>(j));
			float const t0 = H(s, 1u) * CL::RELEASE_SPREAD_S;
			float const t = since - t0;
			if (t <= 0.0f || t >= life) {
				continue;
			}
			float const u = t / life;
			float const reach = CM::Front_Reach(t, ev.Scale) * (0.45f + 0.75f * H(s, 2u));
			Coord c = base;
			c.X += static_cast<int>(dir_x * reach + (H(s, 3u) - 0.5f) * 200.0f);
			c.Y += static_cast<int>(dir_y * reach + (H(s, 4u) - 0.5f) * 200.0f);
			float const ground = static_cast<float>(Map.Get_Height_GL(c));
			float const drop = CM::Smoothstep(0.0f, 0.6f, t);
			c.Z = static_cast<int>(top + (ground + 70.0f - top) * drop + 170.0f * u);
			if (!Visible(c)) {
				continue;
			}
			float const rad = (CL::DUST_R0_PX + (CL::DUST_R1_PX - CL::DUST_R0_PX) * std::pow(u, 0.7f)) * (0.7f + 0.6f * H(s, 5u)) * std::sqrt(ev.Scale);
			Puff(c, rad, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, CL::DUST_A * ev.Mat.DustA * CM::Puff_Envelope(u) * dev, u, H(s, 6u), now, 0.6f, 16.0f);
		}
	}

	CM::CollapseStyle const & style = CM::Style_For(ev.Kind);
	int const chunks = static_cast<int>(std::min(96.0f, static_cast<float>(CL::CHUNKS_FULL) * ev.Scale * style.ChunkCountMult));
	for (int i = 0; i < chunks; ++i) {
		unsigned const s = CM::Mix(ev.Seed, 2000u + static_cast<unsigned>(i));
		Piece const & p = ev.Pieces[s % ev.Pieces.size()];
		float const t = since - H(s, 1u) * 0.45f;
		if (t <= 0.0f || t > 2.4f) {
			continue;
		}
		Coord c = Along(ev, Cell_Centre(p.CellX, p.CellY), CM::Chunk_Slide(t, CL::CHUNK_SPEED * (0.5f + 0.9f * H(s, 2u)) * ev.Scale), (H(s, 3u) - 0.5f) * 300.0f);
		float const ground = static_cast<float>(Map.Get_Height_GL(c));
		float const top = static_cast<float>(p.Height * LEVEL_LEPTON_H);
		float const h = CM::Bounce_Height(t, CL::CHUNK_UP * (0.5f + 0.8f * H(s, 4u)), CL::CHUNK_GRAVITY, CL::CHUNK_REST, CL::CHUNK_BOUNCES);
		float const fall_in = std::max(0.0f, 1.0f - t / 0.35f) * std::max(0.0f, top - ground);
		c.Z = static_cast<int>(ground + h + fall_in);
		if (!Visible(c)) {
			continue;
		}
		float const fade = (t > 2.0f) ? (2.4f - t) / 0.4f : 1.0f;
		float const rad = CL::CHUNK_PX * style.ChunkSizeMult * (0.8f + 1.4f * H(s, 5u));
		float const shade = 0.75f + 0.5f * H(s, 6u);
		Puff(c, rad, ev.Mat.ChunkR * shade, ev.Mat.ChunkG * shade, ev.Mat.ChunkB * shade, CL::CHUNK_A * fade * dev, 0.0f, H(s, 7u), now, 0.2f, 14.0f);
	}

	if (since < CL::RING_S && Visible(ev.Foot)) {
		float const u = since / CL::RING_S;
		float const ease = 1.0f - (1.0f - u) * (1.0f - u);
		float const radius_l = CL::RING_LEPTONS * ev.Scale * std::max(0.05f, ease);
		float const radius_px = radius_l * LEPTONS_TO_PX;
		float const fade = (1.0f - u) * (1.0f - u);
		Coord g = ev.Foot;
		g.Z = Map.Get_Height_GL(g);
		float gx, gy;
		Project(g, gx, gy);
		if (Room()) {
			GpuCfxShape s = Shape(GPU_CFX_GROUND, GPU_CFX_ALPHA, GPU_CFX_RING, H(ev.Seed, 9u), now, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, CL::RING_A * ev.Mat.DustA * fade * dev);
			s.P[1] = 1.4f;
			s.P[2] = 0.85f;
			s.P[3] = 0.15f;
			GpuCfx_Box(s, gx + 0.5f, gy + 0.5f, radius_px, radius_px * 0.5f, Ground_Depth(g, 2.0f));
			_Quads++;
		}
		if (GpuPost_Fx_Scene_Recording()) {
			float const half_px = 7.0f;
			float const quad = radius_px + half_px + 2.0f;
			float const z = 32768.0f - gy + Ground_Depth(g, 4.0f);
			float const bend = CL::BEND_PX * ev.Scale * fade * dev;
			GpuPost_Fx_Scene_Ring(gx + 0.5f, gy + 0.5f, quad, radius_px / quad, half_px / quad, std::min(6.0f, bend), H(ev.Seed, 10u), z);
		}
	}
	if (since < CL::HEAT_S && Visible(ev.Foot) && GpuPost_Fx_Scene_Recording()) {
		float const u = since / CL::HEAT_S;
		Coord c = ev.Centre;
		c.Z += 120;
		float x, y;
		Project(c, x, y);
		float const px = std::min(3.0f, CL::HEAT_PX * ev.Scale * (1.0f - u) * dev);
		GpuPost_Fx_Scene_Heat(x + 0.5f, y + 0.5f, 60.0f * std::sqrt(ev.Scale), 38.0f * std::sqrt(ev.Scale), px, 6.0f, now, H(ev.Seed, 11u), GPU_FX_NO_DEPTH);
	}
}


// After: the haze, the scree fan and its scorch, the settled stones, the neighbours' fresh edges.
void Draw_Aftermath(Event & ev, CM::Timeline const & tl, float now, float dev)
{
	if (tl.FallAge <= 0.0f || ev.Pieces.empty()) {
		return;
	}
	float const since = tl.FallAge;
	float const haze = CM::Smoothstep(0.3f, 1.2f, since) * CM::Haze_Strength(tl.Aftermath, ev.Mat.Life);
	if (haze > 0.0f) {
		float const drift = std::min(since, CL::HAZE_S);
		for (int i = 0; i < CL::HAZE_PUFFS; ++i) {
			unsigned const s = CM::Mix(ev.Seed, 3000u + static_cast<unsigned>(i));
			Coord c = Along(ev, ev.Centre, 150.0f + 90.0f * drift * H(s, 1u) + H(s, 2u) * 350.0f * ev.Scale, (H(s, 3u) - 0.5f) * 900.0f * ev.Scale);
			c.Z = Map.Get_Height_GL(c) + static_cast<int>(60.0f + 40.0f * H(s, 4u) + 28.0f * drift);
			if (!Visible(c)) {
				continue;
			}
			float const rad = CL::HAZE_R_PX * (0.7f + 0.6f * H(s, 5u)) * std::sqrt(ev.Scale);
			Puff(c, rad, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, CL::HAZE_A * ev.Mat.DustA * haze * dev, 0.3f, H(s, 6u), now, 0.7f, 18.0f);
		}
	}

	float const scree_fade = CM::Smoothstep(0.0f, 0.8f, since) * (1.0f - CM::Smoothstep(CL::FALL_S, CL::SCREE_S, since));
	if (scree_fade > 0.0f) {
		float const dark = 0.55f;
		Coord const scorch = Along(ev, ev.Centre, 200.0f * ev.Scale, 0.0f);
		if (Visible(scorch)) {
			Stain(scorch, 46.0f * std::sqrt(ev.Scale), ev.Mat.ChunkR * dark, ev.Mat.ChunkG * dark, ev.Mat.ChunkB * dark, CL::SCORCH_A * scree_fade * dev, H(ev.Seed, 20u), now, 0.8f);
		}
		for (int i = 0; i < 6; ++i) {
			float const f = static_cast<float>(i) / 5.0f;
			Coord const c = Along(ev, ev.Centre, 250.0f + CL::SCREE_LEPTONS * ev.Scale * f, (H(ev.Seed, 30u + static_cast<unsigned>(i)) - 0.5f) * 220.0f);
			if (!Visible(c)) {
				continue;
			}
			float const k = 1.15f + 0.2f * H(ev.Seed, 40u + static_cast<unsigned>(i));
			Stain(c, (52.0f - 22.0f * f) * std::sqrt(ev.Scale), std::min(1.0f, ev.Mat.ChunkR * k), std::min(1.0f, ev.Mat.ChunkG * k), std::min(1.0f, ev.Mat.ChunkB * k),
				CL::SCREE_A * (1.0f - 0.55f * f) * scree_fade * dev, H(ev.Seed, 50u + static_cast<unsigned>(i)), now, 0.9f);
		}
	}

	int const stones = static_cast<int>(std::min(80.0f, static_cast<float>(CL::RUBBLE_FULL) * ev.Scale));
	float const rubble_fade = 1.0f - CM::Smoothstep(CL::RUBBLE_S * 0.75f, CL::RUBBLE_S, since);
	for (int i = 0; i < stones && rubble_fade > 0.0f; ++i) {
		float along, across;
		CM::Rubble_Place(ev.Seed, i, along, across);
		if (since < CL::SHUDDER_S * 0.0f + 0.35f + along * CL::FALL_S * 0.8f) {
			continue;
		}
		Coord const c = Along(ev, ev.Centre, 250.0f + CL::SCREE_LEPTONS * ev.Scale * along, across * 520.0f * ev.Scale);
		if (!Visible(c)) {
			continue;
		}
		float const shade = 0.7f + 0.7f * H(ev.Seed, 700u + static_cast<unsigned>(i));
		Stain(c, CL::RUBBLE_PX * (0.7f + 1.2f * H(ev.Seed, 800u + static_cast<unsigned>(i))), std::min(1.0f, ev.Mat.ChunkR * shade), std::min(1.0f, ev.Mat.ChunkG * shade), std::min(1.0f, ev.Mat.ChunkB * shade),
			CL::RUBBLE_A * rubble_fade * dev, H(ev.Seed, 900u + static_cast<unsigned>(i)), now, 0.3f);
	}

	float const edge_fade = CM::Smoothstep(0.0f, 0.5f, since) * (1.0f - CM::Smoothstep(CL::FALL_S, CL::FRESH_EDGE_S, since));
	if (edge_fade > 0.0f) {
		for (size_t ni = 0; ni < ev.Neighbours.size(); ++ni) {
			Cell const n = ev.Neighbours[ni];
			if (!Map.In_Radar(n) || !Map[n].Is_Tile_Destroyable_Cliff()) {
				continue;
			}
			for (int k = 0; k < 3; ++k) {
				unsigned const s = CM::Mix(ev.Seed, 4000u + static_cast<unsigned>(ni) * 4u + static_cast<unsigned>(k));
				Coord c = Cell_Centre(n.X, n.Y);
				c.X += static_cast<int>((H(s, 1u) - 0.5f) * 220.0f);
				c.Y += static_cast<int>((H(s, 2u) - 0.5f) * 220.0f);
				if (!Visible(c)) {
					continue;
				}
				float const pale = 1.25f;
				Stain(c, 7.0f + 6.0f * H(s, 3u), std::min(1.0f, ev.Mat.DustR * pale), std::min(1.0f, ev.Mat.DustG * pale), std::min(1.0f, ev.Mat.DustB * pale), CL::EDGE_A * edge_fade * dev, H(s, 4u), now, 0.9f);
			}
		}
	}
}


bool Wanted(void)
{
	return Options.DamageDetail && TacticalMap != nullptr;
}


void Check_Frame(void)
{
	if (_LastFrame >= 0 && Frame < _LastFrame) {
		CliffFX::Clear();
	}
	_LastFrame = Frame;
}


//---- Soil collapse and raise ---------------------------------------------------------------------------------------

namespace SM = SoilMath;
namespace SL = SoilMath::Look;

struct SoilTile
{
	int ITType = 0, SubTile = 0, Icon = 0, Height = 0, Ramp = 0;
};

struct SoilCell
{
	int CellX = 0, CellY = 0;
	float Delay = 0.0f;				// Seconds after the event's first cell.
	SoilTile Old;
	float OldMean = 0.0f, NewMean = 0.0f;
	bool SoftHandled = false;
	int CornerMask = 15;
};

struct SoilEvent
{
	bool Used = false;
	int FirstFrame = 0;
	int LastFrame = 0;
	float Start = -1.0f;
	unsigned Seed = 0;
	int Cause = SM::CAUSE_EXPLOSION;
	SM::LookKind Look = SM::LOOK_COLLAPSE;
	int AnchorX = 0, AnchorY = 0;
	float Scale = 1.0f;
	int Kind = CM::COLLAPSE_ROCK;
	Coord Centre;
	CM::Material Mat = {};
	std::vector<SoilCell> Cells;
};

struct SoilPending
{
	bool Valid = false;
	int CellX = 0, CellY = 0;
	SoilTile Old;
	float Mean = 0.0f;
	float OldCorner[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

SoilEvent _Soil[SL::EVENT_POOL];
std::vector<SoftTerrain::SlumpEntry> _SoftSlumps;

void Fill_Cell_Corners(CellClass const & cc, float out_c[4])
{
	int const h = static_cast<int>(cc.Height);
	int const r = static_cast<int>(cc.Ramp);
	if (r >= 0 && r < RampCorners::COUNT) {
		for (int k = 0; k < 4; ++k) {
			out_c[k] = static_cast<float>(h + RampCorners::Levels[r][k]);
		}
	} else {
		for (int k = 0; k < 4; ++k) {
			out_c[k] = static_cast<float>(h);
		}
	}
}

bool Has_Active_Soft_Slump(int cx, int cy, float now_s)
{
	for (SoftTerrain::SlumpEntry const & e : _SoftSlumps) {
		if (e.CellX == cx && e.CellY == cy && !SoftTerrain::Slump_Expired(e, now_s, 0.0f)) {
			return true;
		}
	}
	return false;
}
int _SoilHead = 0;
int _SoilCause = -1;					// The cause of the scope alive now, -1 outside every scope.
int _LastCause = SM::CAUSE_EXPLOSION;	// A crater's deferred half (MapClass::Terrain_Deformation_AI) keeps its first half's cause.
int _LastCauseFrame = -100000;
int _LastCauseX = 0, _LastCauseY = 0;
SoilPending _SoilPending;


SoilTile Soil_Tile_Of(CellClass const & cc)
{
	SoilTile t;
	IsometricTileTypeClass * ft = nullptr;
	int subtile = 0;
	int icon = 0;
	cc.Fetch_Icon(ft, subtile, &icon, true);
	t.ITType = (cc.ITType != ISOTILE_NONE) ? static_cast<int>(cc.ITType) : static_cast<int>(TILE_CLEAR);
	t.SubTile = subtile;
	t.Icon = icon;
	t.Height = static_cast<int>(cc.Height);
	t.Ramp = static_cast<int>(cc.Ramp);
	return t;
}


float Soil_Age(SoilEvent & ev)
{
	if (ev.Start < 0.0f) {
		ev.Start = Clock();
	}
	float since = Clock() - ev.Start;
	if (since < 0.0f) {
		since += 10000.0f;
	}
	return since;
}


bool Soil_Visible(SoilEvent const & ev)
{
	if (Visible(ev.Centre)) {
		return true;
	}
	for (SoilCell const & c : ev.Cells) {
		Cell const cell(c.CellX, c.CellY);
		if (Map.In_Radar(cell) && Visible(Map[cell].Cell_Coord())) {
			return true;
		}
	}
	return false;
}


unsigned Soil_Cell_Seed(SoilEvent const & ev, SoilCell const & c)
{
	return CM::Mix(ev.Seed, static_cast<unsigned>(c.CellX) * 31u + static_cast<unsigned>(c.CellY) * 977u);
}


void Soil_Recentre(SoilEvent & ev)
{
	long long sx = 0;
	long long sy = 0;
	int used = 0;
	for (SoilCell const & c : ev.Cells) {
		Cell const cell(c.CellX, c.CellY);
		if (!Map.In_Radar(cell)) {
			continue;
		}
		Coord const at = Map[cell].Cell_Coord();
		sx += at.X;
		sy += at.Y;
		used++;
	}
	int const n = std::max(1, used);
	ev.Centre = Coord(static_cast<int>(sx / n), static_cast<int>(sy / n), 0);
	ev.Centre.Z = Map.Get_Height_GL(ev.Centre);
	ev.Scale = SM::Event_Scale(static_cast<int>(ev.Cells.size()));
}


// Lowered ground: the dust ring round the hole and the low dust bank that gathers over it and drifts off on the wind.
void Draw_Soil_Collapse(SoilEvent & ev, float age, float now, float dev)
{
	float const since = SM::Drop_Age(age);
	if (since <= 0.0f || ev.Cells.empty()) {
		return;
	}
	if (since < SL::RING_S && Visible(ev.Centre) && Room()) {
		float const u = since / SL::RING_S;
		float const ease = 1.0f - (1.0f - u) * (1.0f - u);
		float const radius_px = SL::RING_LEPTONS * std::sqrt(ev.Scale) * std::max(0.05f, ease) * LEPTONS_TO_PX;
		float const fade = (1.0f - u) * (1.0f - u);
		float gx, gy;
		Project(ev.Centre, gx, gy);
		GpuCfxShape s = Shape(GPU_CFX_GROUND, GPU_CFX_ALPHA, GPU_CFX_RING, H(ev.Seed, 9u), now, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, SL::RING_A * ev.Mat.DustA * fade * dev);
		s.P[1] = 1.4f;
		s.P[2] = 0.85f;
		s.P[3] = 0.15f;
		GpuCfx_Box(s, gx + 0.5f, gy + 0.5f, radius_px, radius_px * 0.5f, Ground_Depth(ev.Centre, 2.0f));
		_Quads++;
	}
	float const bank = SM::Bank_Level(since, ev.Mat.Life);
	if (bank <= 0.0f) {
		return;
	}
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float const drift = SM::Bank_Drift(since, IonStormClass::Render_Wind_Storm());
	int const puffs = SM::Bank_Puffs(static_cast<int>(ev.Cells.size()));
	for (int i = 0; i < puffs; ++i) {
		unsigned const s = CM::Mix(ev.Seed, 6000u + static_cast<unsigned>(i));
		SoilCell const & c = ev.Cells[s % ev.Cells.size()];
		Coord at = Map[Cell(c.CellX, c.CellY)].Cell_Coord();
		float const spread = 110.0f + SL::BANK_SPREAD_LEPTONS_S * since;
		float const carry = drift * (0.6f + 0.8f * H(s, 3u));
		at.X += static_cast<int>((H(s, 1u) - 0.5f) * 2.0f * spread + east * carry);
		at.Y += static_cast<int>((H(s, 2u) - 0.5f) * 2.0f * spread - north * carry);
		Cell const where = at.As_Cell();
		if (!Map.In_Radar(where)) {
			continue;
		}
		at.Z = Map.Get_Height_GL(at) + static_cast<int>(SL::BANK_LOW_LEPTONS + (SL::BANK_HIGH_LEPTONS - SL::BANK_LOW_LEPTONS) * H(s, 4u));
		if (!Visible(at)) {
			continue;
		}
		float const rad = SL::BANK_R_PX * (0.7f + 0.7f * H(s, 5u)) * std::sqrt(ev.Scale) * (1.0f + 0.05f * since);
		Puff(at, rad, ev.Mat.DustR, ev.Mat.DustG, ev.Mat.DustB, SL::BANK_A * ev.Mat.DustA * bank * dev, 0.35f, H(s, 6u), now, 0.7f, 18.0f);
	}
}


// Raised or levelled ground: low earth and dust puffs rolling out from each cell and clods tumbling off its edges.
void Draw_Soil_Raise(SoilEvent & ev, float age, float now, float dev)
{
	if (age <= 0.0f || ev.Cells.empty()) {
		return;
	}
	float const er = 0.55f * ev.Mat.DustR + 0.45f * ev.Mat.ChunkR;
	float const eg = 0.55f * ev.Mat.DustG + 0.45f * ev.Mat.ChunkG;
	float const eb = 0.55f * ev.Mat.DustB + 0.45f * ev.Mat.ChunkB;
	float const life = SL::SKIRT_LIFE_S * ev.Mat.Life;
	int const per_cell_puffs = std::max(1, std::min(SL::SKIRT_PER_CELL, SL::SKIRT_MAX / static_cast<int>(ev.Cells.size())));
	int const per_cell_clods = std::min(SL::CLODS_PER_CELL, SL::CLODS_MAX / static_cast<int>(ev.Cells.size()));
	for (size_t ci = 0; ci < ev.Cells.size(); ++ci) {
		SoilCell const & c = ev.Cells[ci];
		float const a = age - c.Delay;
		if (a <= 0.0f) {
			continue;
		}
		Coord const base = Cell_Centre(c.CellX, c.CellY);
		for (int j = 0; j < per_cell_puffs; ++j) {
			unsigned const s = CM::Mix(ev.Seed, 7000u + static_cast<unsigned>(ci) * 8u + static_cast<unsigned>(j));
			float const t = a - 0.25f * H(s, 1u);
			if (t <= 0.0f || t >= life) {
				continue;
			}
			float const u = t / life;
			float const ang = 6.2831853f * H(s, 2u);
			float const out = SL::SKIRT_OUT_LEPTONS * (0.6f + 0.6f * H(s, 3u)) * (1.0f - std::exp(-3.0f * t));
			Coord at = base;
			at.X += static_cast<int>(std::cos(ang) * out);
			at.Y += static_cast<int>(std::sin(ang) * out);
			at.Z = Map.Get_Height_GL(at) + static_cast<int>(14.0f + 36.0f * u);
			if (!Visible(at)) {
				continue;
			}
			float const rad = (SL::SKIRT_R0_PX + (SL::SKIRT_R1_PX - SL::SKIRT_R0_PX) * std::pow(u, 0.6f)) * (0.7f + 0.6f * H(s, 4u)) * std::sqrt(ev.Scale);
			Puff(at, rad, er, eg, eb, SL::SKIRT_A * ev.Mat.DustA * SM::Skirt_Envelope(u) * dev, u, H(s, 5u), now, 0.6f, 16.0f);
		}
		for (int j = 0; j < per_cell_clods; ++j) {
			unsigned const s = CM::Mix(ev.Seed, 8000u + static_cast<unsigned>(ci) * 8u + static_cast<unsigned>(j));
			float const t = a - 0.08f * H(s, 1u);
			if (t <= 0.0f || t >= SL::CLOD_LIFE_S) {
				continue;
			}
			float const ang = 6.2831853f * H(s, 2u);
			float const out = 100.0f + CM::Chunk_Slide(t, SL::CLOD_SPEED * (0.5f + 0.8f * H(s, 3u)));
			Coord at = base;
			at.X += static_cast<int>(std::cos(ang) * out);
			at.Y += static_cast<int>(std::sin(ang) * out);
			at.Z = Map.Get_Height_GL(at) + static_cast<int>(CM::Bounce_Height(t, SL::CLOD_UP * (0.5f + 0.8f * H(s, 4u)), CL::CHUNK_GRAVITY, CL::CHUNK_REST, 3));
			if (!Visible(at)) {
				continue;
			}
			float const fade = (t > SL::CLOD_LIFE_S - 0.3f) ? (SL::CLOD_LIFE_S - t) / 0.3f : 1.0f;
			float const shade = 0.75f + 0.5f * H(s, 5u);
			Puff(at, CL::CHUNK_PX * (0.8f + 1.2f * H(s, 6u)), ev.Mat.ChunkR * shade, ev.Mat.ChunkG * shade, ev.Mat.ChunkB * shade, CL::CHUNK_A * fade * dev, 0.0f, H(s, 7u), now, 0.2f, 14.0f);
		}
	}
}


// The old surface of lowered ground, or the raised surface heaving, as ghost pieces for the terrain pass.
int Soil_Ghosts(CliffFX::GhostPiece * out, int count, int max)
{
	bool const soft_mesh = GpuTerrain_Soft_Mesh_Active();
	float const now_s = Clock();
	for (SoilEvent & ev : _Soil) {
		if (!ev.Used) {
			continue;
		}
		if (soft_mesh) {
			for (SoilCell & c : ev.Cells) {
				if (!c.SoftHandled && GpuTerrain_Soft_Cell_Meshed(c.CellX, c.CellY) && Has_Active_Soft_Slump(c.CellX, c.CellY, now_s)) {
					c.SoftHandled = true;
				}
			}
		}
		if (!Soil_Visible(ev)) {
			continue;
		}
		float const age = Soil_Age(ev);
		for (SoilCell const & c : ev.Cells) {
			// Once the soft terrain mesh animates this cell's slump, suppress the old slab ghost for the event's lifetime.
			if (soft_mesh && c.SoftHandled) {
				continue;
			}
			float const a = age - c.Delay;
			bool const raise = ev.Look == SM::LOOK_RAISE;
			if (raise ? !SM::Heave_Shown(a) : !SM::Old_Surface_Shown(a)) {
				continue;
			}
			Cell const cell(c.CellX, c.CellY);
			if (!Map.In_Radar(cell) || !Visible(Map[cell].Cell_Coord())) {
				continue;
			}
			unsigned const seed = raise ? Soil_Cell_Seed(ev, c) : ev.Seed;
			SoilTile const tile = raise ? Soil_Tile_Of(Map[cell]) : c.Old;
			CliffFX::GhostPiece g {};
			g.CellX = c.CellX;
			g.CellY = c.CellY;
			g.ITType = tile.ITType;
			g.SubTile = tile.SubTile;
			g.Icon = tile.Icon;
			g.Height = tile.Height;
			g.Soil = true;
			g.CornerMask = raise ? 15 : c.CornerMask;
			bool moving = !raise;
			float const amp = SM::Heave_Amplitude(c.NewMean - c.OldMean);
			float const drop_px = (c.OldMean - c.NewMean) * static_cast<float>(LEVEL_PIXEL_H_1);
			for (int k = 0; k < CL::SLABS; ++k) {
				int dx = 0;
				int dy = 0;
				int q = 0;
				if (raise) {
					SM::Heave_Offset(a, seed, k, amp, dx, dy, q);
					moving = moving || dy != 0;
				} else {
					SM::Drop_Offset(a, seed, k, drop_px, dx, dy);
					q = SM::Drop_Q(a, seed, k);
				}
				g.Dx[k] = dx;
				g.Dy[k] = dy;
				g.Q[k] = q;
			}
			if (!moving) {
				continue;
			}
			if (count >= max) {
				return count;
			}
			out[count++] = g;
		}
	}
	return count;
}

}


void CliffFX::Clear(void)
{
	for (Event & ev : _Events) {
		ev.Used = false;
		ev.Pieces.clear();
		ev.Neighbours.clear();
	}
	_Head = 0;
	_ChainCount = 0;
	_ChainFrame = -100000;
	for (SoilEvent & ev : _Soil) {
		ev.Used = false;
		ev.Cells.clear();
	}
	_SoilHead = 0;
	_SoilPending.Valid = false;
	_SoftSlumps.clear();
	_LastCauseFrame = -100000;
}


void CliffFX::Collapse_Begin(CellClass const * cptr)
{
	if (cptr == nullptr || !Wanted()) {
		return;
	}
	Check_Frame();
	if (cptr->ITType < 0 || cptr->ITType >= IsometricTileTypes.Count() || IsometricTileTypes[cptr->ITType] == NULL) {
		return;
	}
	IsometricTileTypeClass * ittype = IsometricTileTypes[cptr->ITType];
	IsoTileSet const * image = static_cast<IsoTileSet const *>(ittype->Get_Image_Data());
	if (ittype->Width <= 0 || image == nullptr) {
		return;
	}
	Cell const point = Cell(-(cptr->SubTile % ittype->Width), -(cptr->SubTile / ittype->Width)) + cptr->CellID;

	Event & ev = _Events[_Head];
	_Head = (_Head + 1) % CL::EVENT_POOL;
	ev = Event();
	ev.Used = true;
	ev.Frame = Frame;

	int const w = ittype->Width;
	int const h = ittype->Height;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			Cell const cell = point + Cell(x, y);
			if (image->Fetch_Record_Pointer_Unsafe(x + y * w) == nullptr || !Map.In_Radar(cell)) {
				continue;
			}
			CellClass const & cc = Map[cell];
			if (cc.ITType != cptr->ITType || static_cast<int>(ev.Pieces.size()) >= CL::MAX_GHOST_PIECES) {
				continue;
			}
			IsometricTileTypeClass * ft = nullptr;
			int subtile = 0;
			int icon = 0;
			cc.Fetch_Icon(ft, subtile, &icon, true);
			Piece p;
			p.CellX = cell.X;
			p.CellY = cell.Y;
			p.ITType = static_cast<int>(cc.ITType);
			p.SubTile = static_cast<int>(cc.SubTile);
			p.Icon = icon;
			p.Height = static_cast<int>(cc.Height);
			ev.Pieces.push_back(p);
		}
	}
	if (ev.Pieces.empty()) {
		ev.Used = false;
		return;
	}
	ev.Cells = static_cast<int>(ev.Pieces.size());
	Pick_Fall(ev, point.X, point.Y, w, h);

	int const cx = point.X + w / 2;
	int const cy = point.Y + h / 2;
	GpuTerrain_Note_Ground_Change(point.Y - 1, point.Y + h + 1);
	ev.Centre = Cell_Centre(cx, cy);
	ev.Centre.Z = ev.Pieces[0].Height * LEVEL_LEPTON_H;
	float const reach = 0.5f * static_cast<float>(std::max(w, h)) + 1.5f;
	ev.Foot = Coord(ev.Centre.X + static_cast<int>(static_cast<float>(ev.FallCX) * reach * 256.0f), ev.Centre.Y + static_cast<int>(static_cast<float>(ev.FallCY) * reach * 256.0f), 0);
	ev.Foot.Z = Map.Get_Height_GL(ev.Foot);
	ev.Seed = CM::Mix(static_cast<unsigned>(point.X) * 73856093u ^ static_cast<unsigned>(point.Y) * 19349663u, static_cast<unsigned>(Frame));

	// Chain: sections falling near each other soon after the first are one event, staggered by distance from it.
	if (_ChainCount > 0 && CM::Joins_Chain(cx - _ChainCellX, cy - _ChainCellY, Frame - _ChainFrame)) {
		_ChainCount++;
		float const gap = static_cast<float>(Frame - _ChainFrame) / static_cast<float>(TICKS_PER_SECOND);
		ev.Delay = std::max(0.0f, CM::Chain_Delay(cx - _ChainCellX, cy - _ChainCellY) - gap);
	} else {
		_ChainCount = 1;
		_ChainFrame = Frame;
		_ChainCellX = cx;
		_ChainCellY = cy;
	}
	ev.Sections = _ChainCount;
	ev.Scale = CM::Event_Scale(ev.Sections, ev.Cells);

	float cr, cg, cb, gr, gg, gb;
	Colour_Of(Cell(ev.Pieces[0].CellX, ev.Pieces[0].CellY), cr, cg, cb);
	Cell const foot = ev.Foot.As_Cell();
	if (Map.In_Radar(foot)) {
		Colour_Of(foot, gr, gg, gb);
	} else {
		gr = cr;
		gg = cg;
		gb = cb;
	}
	int const further = IsometricTileTypeClass::Further_Set(cptr->ITType);
	if (further == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		int const bpiece = int(cptr->ITType) - HalfCliff::FURTHER_SETS[further].FirstTile;
		switch (HalfCliff::Breakable_Kind(bpiece)) {
		case HalfCliff::SlopeKind::GRAVEL: ev.Kind = CM::COLLAPSE_GRAVEL; break;
		case HalfCliff::SlopeKind::PALE_GRAVEL: ev.Kind = CM::COLLAPSE_PALE_GRAVEL; break;
		case HalfCliff::SlopeKind::FOREST: ev.Kind = CM::COLLAPSE_FOREST; break;
		default: ev.Kind = CM::COLLAPSE_ROCK; break;
		}
	}
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	ev.Mat = CM::Material_For_Style(snow, Map.In_Radar(foot) ? Ground_Kind_At(foot.X, foot.Y) : CM::DUSTGROUND_ROCK, ev.Kind, cr, cg, cb, gr, gg, gb);

	// Neighbouring sections still standing: a one cell ring round the footprint.
	for (int y = -1; y <= h; ++y) {
		for (int x = -1; x <= w; ++x) {
			if (x >= 0 && x < w && y >= 0 && y < h) {
				continue;
			}
			Cell const n = point + Cell(x, y);
			if (Map.In_Radar(n) && Map[n].Is_Tile_Destroyable_Cliff() && ev.Neighbours.size() < 24) {
				ev.Neighbours.push_back(n);
			}
		}
	}
}


int CliffFX::Ghost_Pieces(GhostPiece * out, int max)
{
	if (!Wanted()) {
		return 0;
	}
	Check_Frame();
	int count = 0;
	for (Event & ev : _Events) {
		if (!ev.Used || !Event_Visible(ev)) {
			continue;
		}
		float const age = Age(ev);
		CM::Timeline const tl = CM::Timeline_At(age);
		if (tl.Started && tl.FallAge > CL::FALL_S) {
			continue;
		}
		int jx = 0;
		int jy = 0;
		if (tl.Started) {
			CM::Shudder_Offset(age, ev.Seed, ev.Scale, jx, jy);
		}
		for (Piece const & p : ev.Pieces) {
			if (count >= max) {
				return count;
			}
			if (!Visible(Map[Cell(p.CellX, p.CellY)].Cell_Coord())) {
				continue;
			}
			GhostPiece & g = out[count++];
			g.CellX = p.CellX;
			g.CellY = p.CellY;
			g.ITType = p.ITType;
			g.SubTile = p.SubTile;
			g.Icon = p.Icon;
			g.Height = p.Height;
			g.Soil = false;
			g.CornerMask = 15;
			CM::CollapseStyle const & style = CM::Style_For(ev.Kind);
			for (int k = 0; k < CL::SLABS; ++k) {
				int const slab_idx = style.SlabCracks ? k : 0;
				int dx = 0;
				int dy = 0;
				if (tl.Started) {
					CM::Slab_Offset(tl.FallAge, ev.Seed, slab_idx, ev.FallSX, ev.FallSY, ev.Scale, dx, dy);
				}
				g.Dx[k] = dx + jx;
				g.Dy[k] = dy + jy;
				g.Q[k] = tl.Started ? CM::Slab_Q_Styled(tl, ev.Seed, slab_idx, ev.Kind) : 0;
			}
		}
	}
	return Soil_Ghosts(out, count, max);
}


void CliffFX::Render(void)
{
	if (TacticalMap == nullptr) {
		return;
	}
	Check_Frame();
	if (!Wanted() || !GpuCfx_Recording()) {
		return;
	}
	float const dev = Strength();
	if (dev <= 0.0f) {
		return;
	}
	float const now = Clock();
	_Quads = 0;
	for (Event & ev : _Events) {
		if (!ev.Used) {
			continue;
		}
		float const age = Age(ev);
		CM::Timeline const tl = CM::Timeline_At(age);
		if (tl.Done) {
			ev.Used = false;
			ev.Pieces.clear();
			ev.Neighbours.clear();
			continue;
		}
		if (!tl.Started || !Event_Visible(ev)) {
			continue;
		}
		Draw_Trickle(ev, age, now, dev);
		Draw_Fall(ev, tl, now, dev);
		Draw_Aftermath(ev, tl, now, dev);
	}
	for (SoilEvent & ev : _Soil) {
		if (!ev.Used) {
			continue;
		}
		float const age = Soil_Age(ev);
		if (age >= SM::End_S(ev.Look)) {
			ev.Used = false;
			ev.Cells.clear();
			continue;
		}
		if (!Soil_Visible(ev)) {
			continue;
		}
		if (ev.Look == SM::LOOK_RAISE) {
			Draw_Soil_Raise(ev, age, now, dev);
		} else {
			Draw_Soil_Collapse(ev, age, now, dev);
		}
	}
}


void CliffFX::Add_Lights(void)
{
	if (!Wanted() || !GpuCfx_Recording()) {
		return;
	}
	Check_Frame();
	float const dev = Strength();
	if (dev <= 0.0f) {
		return;
	}
	float const reduce = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? ShaderFxLook::Blast::REDUCED_FLASH : 1.0f;
	for (Event & ev : _Events) {
		if (!ev.Used) {
			continue;
		}
		CM::Timeline const tl = CM::Timeline_At(Age(ev));
		if (!tl.Started || tl.FallAge <= 0.0f || !Event_Visible(ev)) {
			continue;
		}
		float const k = CM::Flash_Strength(tl.FallAge) * ev.Scale * dev * reduce;
		if (k <= 0.004f) {
			continue;
		}
		Coord at = ev.Centre;
		at.Z = std::max(Map.Get_Height_GL(at), at.Z - 256);
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.X = static_cast<float>(at.X);
		l.Y = static_cast<float>(at.Y);
		l.Z = static_cast<float>(at.Z);
		l.Reach = CL::LIGHT_REACH_LEPTONS * std::sqrt(ev.Scale);
		l.R = std::min(0.92f, 1.00f * k);
		l.G = std::min(0.92f, 0.80f * k);
		l.B = std::min(0.92f, 0.55f * k);
		l.KZ = 1.0f;
		float sx = 0.0f;
		float sy = 0.0f;
		Project(at, sx, sy);
		l.ScreenX = sx;
		l.ScreenY = sy;
		l.ScreenR = l.Reach * LEPTONS_TO_PX;
		GpuLight_Add(GPU_LIGHT_FLASH, l);
	}
}


void CliffFX::Shake(int & dx, int & dy)
{
	dx = 0;
	dy = 0;
	if (!Wanted() || !AccessOptions.ScreenShake) {
		return;
	}
	Check_Frame();
	Point2D const view(TacticalMap->TacPixelX + TacticalRect.Width / 2, TacticalMap->TacPixelY + TacticalRect.Height / 2);
	float best = 0.0f;
	unsigned seed = 0;
	float since = 0.0f;
	for (Event & ev : _Events) {
		if (!ev.Used || ev.Start < 0.0f || !Event_Visible(ev)) {
			continue;
		}
		CM::Timeline const tl = CM::Timeline_At(Age(ev));
		if (!tl.Started || tl.FallAge <= 0.0f) {
			continue;
		}
		Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(ev.Centre);
		float const ddx = static_cast<float>(p.X - view.X);
		float const ddy = static_cast<float>(p.Y - view.Y) * 2.0f;
		float const cells = std::sqrt(ddx * ddx + ddy * ddy) / GROUND_PX_PER_CELL;
		float const amp = CM::Shake_Amplitude(tl.FallAge, ev.Scale, cells);
		if (amp > best) {
			best = amp;
			seed = ev.Seed;
			since = tl.FallAge;
		}
	}
	if (best > 0.0f) {
		CM::Shake_Offset(since, seed, best * Strength(), dx, dy);
	}
}


CliffFX::SoilCause::SoilCause(int cause) :
	Previous(_SoilCause)
{
	_SoilCause = cause;
}


CliffFX::SoilCause::~SoilCause(void)
{
	_SoilCause = Previous;
}


void CliffFX::Soil_Begin(CellClass const & cell)
{
	_SoilPending.Valid = false;
	if (!Wanted()) {
		return;
	}
	Check_Frame();
	Cell const id = cell.Fetch_CellID();
	_SoilPending.Valid = true;
	_SoilPending.CellX = id.X;
	_SoilPending.CellY = id.Y;
	_SoilPending.Old = Soil_Tile_Of(cell);
	_SoilPending.Mean = SM::Mean_Level(static_cast<int>(cell.Height), static_cast<int>(cell.Ramp));
	Fill_Cell_Corners(cell, _SoilPending.OldCorner);
}


void CliffFX::Soil_End(CellClass const & cell)
{
	Cell const id = cell.Fetch_CellID();
	if (!_SoilPending.Valid || _SoilPending.CellX != id.X || _SoilPending.CellY != id.Y || !Wanted()) {
		_SoilPending.Valid = false;
		return;
	}
	_SoilPending.Valid = false;
	float new_corner[4];
	Fill_Cell_Corners(cell, new_corner);
	bool corner_changed = false;
	for (int k = 0; k < 4; ++k) {
		if (new_corner[k] != _SoilPending.OldCorner[k]) {
			corner_changed = true;
			break;
		}
	}
	if (corner_changed) {
		float const now_s = Clock();
		// Prune expired entries first.
		for (size_t i = 0; i < _SoftSlumps.size(); ) {
			if (SoftTerrain::Slump_Expired(_SoftSlumps[i], now_s)) {
				_SoftSlumps[i] = _SoftSlumps.back();
				_SoftSlumps.pop_back();
			} else {
				++i;
			}
		}
		bool updated = false;
		for (SoftTerrain::SlumpEntry & e : _SoftSlumps) {
			if (e.CellX == id.X && e.CellY == id.Y) {
				SoftTerrain::Retarget_Slump(e, now_s, new_corner, SoftTerrain::SLUMP_DURATION_S);
				updated = true;
				break;
			}
		}
		if (!updated && _SoftSlumps.size() < 256u) {
			SoftTerrain::SlumpEntry e;
			e.CellX = id.X;
			e.CellY = id.Y;
			e.StartS = now_s;
			e.DurationS = SoftTerrain::SLUMP_DURATION_S;
			for (int k = 0; k < 4; ++k) {
				e.OldCorner[k] = _SoilPending.OldCorner[k];
				e.NewCorner[k] = new_corner[k];
			}
			_SoftSlumps.push_back(e);
		}
	}
	float const mean = SM::Mean_Level(static_cast<int>(cell.Height), static_cast<int>(cell.Ramp));
	if (mean == _SoilPending.Mean) {
		return;
	}

	int cause = SM::CAUSE_EXPLOSION;
	if (_SoilCause >= 0) {
		cause = _SoilCause;
		_LastCause = cause;
		_LastCauseFrame = Frame;
		_LastCauseX = id.X;
		_LastCauseY = id.Y;
	} else if (SM::Joins(id.X - _LastCauseX, id.Y - _LastCauseY, Frame - _LastCauseFrame)) {
		cause = _LastCause;
	}
	SM::LookKind const look = SM::Look_Of(cause, _SoilPending.Mean, mean);

	SoilEvent * event = nullptr;
	SoilCell * entry = nullptr;
	for (SoilEvent & ev : _Soil) {
		if (!ev.Used || ev.Look != look) {
			continue;
		}
		float const ev_age = (ev.Start >= 0.0f)
			? Soil_Age(ev)
			: (static_cast<float>(Frame - ev.FirstFrame) / static_cast<float>(TICKS_PER_SECOND));
		for (SoilCell & c : ev.Cells) {
			if (c.CellX == id.X && c.CellY == id.Y) {
				float const ca = ev_age - c.Delay;
				bool const live = (look == SM::LOOK_RAISE) ? SM::Heave_Shown(ca) : SM::Old_Surface_Shown(ca);
				if (live) {
					event = &ev;
					entry = &c;
					break;
				}
			}
		}
		if (event != nullptr) {
			break;
		}
	}
	if (event == nullptr) {
		for (SoilEvent & ev : _Soil) {
			if (!ev.Used || ev.Look != look) {
				continue;
			}
			int const gap = Frame - ev.LastFrame;
			Cell const ccell = ev.Centre.As_Cell();
			if (SM::Joins(id.X - ev.AnchorX, id.Y - ev.AnchorY, gap) || SM::Joins(id.X - ccell.X, id.Y - ccell.Y, gap)) {
				event = &ev;
				break;
			}
		}
	}
	bool const fresh = event == nullptr;
	if (fresh) {
		event = &_Soil[_SoilHead];
		_SoilHead = (_SoilHead + 1) % SL::EVENT_POOL;
		*event = SoilEvent();
		event->Used = true;
		event->FirstFrame = Frame;
		event->Cause = cause;
		event->Look = look;
		event->AnchorX = id.X;
		event->AnchorY = id.Y;
		event->Seed = CM::Mix(static_cast<unsigned>(id.X) * 73856093u ^ static_cast<unsigned>(id.Y) * 19349663u, static_cast<unsigned>(Frame) + 77u);
		float r, g, b;
		Colour_Of(id, r, g, b);
		bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
		event->Mat = CM::Material_For(snow, Ground_Kind_At(id.X, id.Y), r, g, b, r, g, b);
	}
	event->LastFrame = Frame;

	if (entry == nullptr) {
		for (SoilCell & c : event->Cells) {
			if (c.CellX == id.X && c.CellY == id.Y) {
				entry = &c;
				break;
			}
		}
	}
	if (entry == nullptr) {
		if (static_cast<int>(event->Cells.size()) >= SL::MAX_CELLS) {
			return;
		}
		SoilCell c;
		c.CellX = id.X;
		c.CellY = id.Y;
		c.Delay = static_cast<float>(Frame - event->FirstFrame) / static_cast<float>(TICKS_PER_SECOND);
		c.Old = _SoilPending.Old;
		c.OldMean = _SoilPending.Mean;
		event->Cells.push_back(c);
		entry = &event->Cells.back();
	} else {
		entry->SoftHandled = false;
	}
	entry->NewMean = mean;
	entry->CornerMask = SM::Corner_Mask(entry->Old.Height, entry->Old.Ramp, static_cast<int>(cell.Height), static_cast<int>(cell.Ramp));
	GpuTerrain_Note_Ground_Change(id.Y - 1, id.Y + 1);
	Soil_Recentre(*event);
	if (fresh) {
		DebugString("[SOILFX] %s %s at %d,%d: mean level %.2f -> %.2f\n", SM::Cause_Name(cause), (look == SM::LOOK_RAISE) ? "raise" : "collapse", id.X, id.Y, _SoilPending.Mean, mean);
	}
}


int CliffFX::Active_Soil_Slumps(SoftTerrain::SlumpEntry * out, int max, float & out_now_s)
{
	out_now_s = Clock();
	// Prune expired entries lazily on read.
	for (size_t i = 0; i < _SoftSlumps.size(); ) {
		if (SoftTerrain::Slump_Expired(_SoftSlumps[i], out_now_s)) {
			_SoftSlumps[i] = _SoftSlumps.back();
			_SoftSlumps.pop_back();
		} else {
			++i;
		}
	}
	if (out == nullptr || max <= 0) {
		return 0;
	}
	int n = 0;
	for (SoftTerrain::SlumpEntry const & e : _SoftSlumps) {
		if (n >= max) {
			break;
		}
		out[n++] = e;
	}
	return n;
}
