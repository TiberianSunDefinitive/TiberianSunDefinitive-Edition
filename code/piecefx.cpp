/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "piecefx.h"

#include "gpupost.h"
#include "meshbuilding.h"

#include <algorithm>
#include <cmath>

namespace {

using MeshPieces::METRE;
using PieceFX::View;

constexpr float GATE_AT[3] = { 0.0f, -9.9f * METRE, 2.6f * METRE };		// In the war factory's gateway.
constexpr float GATE_LIGHT[3] = { 1.0f, 0.62f, 0.26f };
constexpr float RING_HIGH = 0.12f * METRE;								// Over the table's pivot.
constexpr float RING_WIDE = 2.06f * METRE;
constexpr float SCAN_OUT = 1.45f * METRE;								// Where its four signals go round.
constexpr float RING_PERIOD = 8.0f * 900.0f / 300.0f / 15.0f;			// CAMACH_D.
constexpr float RING_LIGHT[3] = { 0.30f, 0.90f, 1.0f };
constexpr float ARC_LIGHT[3] = { 0.62f, 0.85f, 1.0f };


float Hash(unsigned a, unsigned b)
{
	unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	return float(h & 0xFFFFFFu) / float(0x1000000);
}


int Find_Node(View const & view, std::string_view name)
{
	for (int i = 0; i < view.Count; ++i) {
		if (view.Names[i] == name) return i;
	}
	return -1;
}


struct Torch
{
	int Node = -1;
	float At[3] = {};
	float Burns = 0.0f;
};


// The tip of a welding arm and how bright it burns.
Torch Find_Torch(View const & view, int arm)
{
	Torch torch;
	bool const factory = view.Piece == MeshPieces::PIECE_FACTORY;
	char name[] = "arm_0";
	if (factory) {
		name[4] = char('0' + arm);
	} else {
		static constexpr char const * FORE[4] = { "fore_e", "fore_n", "fore_w", "fore_s" };
		torch.Node = Find_Node(view, FORE[arm]);
	}
	if (factory) torch.Node = Find_Node(view, name);

	float const out = (factory ? 2.72f : 1.24f) * METRE;
	float const side = (factory ? 0.0f : 0.24f) * METRE;
	float const heading = MeshPieces::Radians((factory ? MeshPieces::Factory::ARMS[arm] : 90.0f * float(arm)) + 180.0f);
	torch.At[0] = out * std::cos(heading) - side * std::sin(heading);
	torch.At[1] = out * std::sin(heading) + side * std::cos(heading);
	torch.At[2] = (factory ? -0.92f : 0.43f) * METRE;
	torch.Burns = factory ? MeshPieces::Factory::Arc(view.In, arm) : MeshPieces::Shop::Arc(view.In, arm);
	return torch;
}


float Flicker(View const & view, int arm)
{
	return 0.66f + 0.34f * Hash(view.Seed + unsigned(arm) * 31u, unsigned(view.Time * 24.0f));
}


void Project(View const & view, int node, float x, float y, float z, float & sx, float & sy, float & depth)
{
	GpuMeshBuilding::Project_Node_Offset(view.World[node], x, y, z, view.DrawX, view.DrawY, view.ZAdjust, sx, sy, depth);
}


// The arc: a white point in a blue glow, short rays that jump, and sparks that fall.
void Draw_Torch(View const & view, Torch const & torch, int arm)
{
	float x, y, depth;
	Project(view, torch.Node, torch.At[0], torch.At[1], torch.At[2], x, y, depth);
	float const z = depth - 4.0f;
	float const level = torch.Burns * Flicker(view, arm);
	unsigned const seed = view.Seed + unsigned(arm) * 101u;
	GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x, y, 8.0f, 7.0f, 2.4f, ARC_LIGHT[0], ARC_LIGHT[1], ARC_LIGHT[2], 0.45f * level, z);
	GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x, y, 2.2f, 2.0f, 1.2f, 1.0f, 1.0f, 1.0f, 0.95f * level, z);
	unsigned const step = unsigned(view.Time * 20.0f);
	for (unsigned i = 0; i < 4u; ++i) {
		float const a = GpuMeshBuilding::TAU_F * (float(i) * 0.25f + 0.22f * Hash(seed, step * 5u + i));
		float const length = 2.4f + 2.6f * Hash(seed + 7u, step * 5u + i);
		GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, x, y, x + std::cos(a) * length, y + std::sin(a) * length, 0.45f,
			0.86f, 0.95f, 1.0f, 0.85f * level, 0.0f, z, z);
	}
	for (unsigned i = 0; i < 5u; ++i) {
		float const turns = view.Time * 1.9f + float(i) * 0.2f + Hash(seed, i);
		float const age = GpuMeshBuilding::Frac(turns);
		unsigned const born = unsigned(turns);
		float const away = (Hash(seed + i, born) - 0.5f) * 13.0f;
		auto at = [&](float t, float & px, float & py) {
			px = x + away * t;
			py = y - 3.0f * t + 13.0f * t * t;
		};
		float x0, y0, x1, y1;
		at(age, x0, y0);
		at(std::min(age + 0.09f, 1.0f), x1, y1);
		GpuPost_Fx_Line(GPU_FX_WORLD, GPU_FX_ADD, x0, y0, x1, y1, 0.4f, 1.0f, 0.78f, 0.36f, 0.75f * (1.0f - age) * torch.Burns, 0.0f, z, z);
	}
}


// The ring round the table pulses, and four signals go round on it.
void Draw_Table(View const & view)
{
	int const table = Find_Node(view, "table");
	if (table < 0 || view.In.Work <= 0.01f) return;
	float const strength = view.In.Work * (view.In.Broken ? 0.35f : 1.0f);
	float const phase = GpuMeshBuilding::Frac(view.Time / RING_PERIOD);
	float const pulse = 0.5f + 0.5f * std::sin(GpuMeshBuilding::TAU_F * phase);
	float x, y, depth;
	Project(view, table, 0.0f, 0.0f, RING_HIGH, x, y, depth);
	// A flat effect has one depth, so it is taken at its near edge.
	GpuPost_Fx_Ring(GPU_FX_WORLD, GPU_FX_ADD, x, y, RING_WIDE * 1.06f, RING_WIDE * 0.53f, 0.94f, 0.13f, true,
		RING_LIGHT[0], RING_LIGHT[1], RING_LIGHT[2], (0.22f + 0.40f * pulse) * strength, depth - RING_WIDE * 0.5f);
	for (int i = 0; i < 4; ++i) {
		float const a = GpuMeshBuilding::TAU_F * (phase + 0.25f * float(i));
		Project(view, 0, view.World[table].M[3] + SCAN_OUT * std::cos(a), view.World[table].M[7] + SCAN_OUT * std::sin(a),
			view.World[table].M[11] + RING_HIGH, x, y, depth);
		GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x, y, 2.4f, 1.3f, 1.4f, RING_LIGHT[0], RING_LIGHT[1], RING_LIGHT[2], 0.80f * strength, depth - 2.0f);
	}
}


bool Welds(View const & view)
{
	return view.Piece == MeshPieces::PIECE_FACTORY || view.Piece == MeshPieces::PIECE_SHOP;
}

}	// namespace


void PieceFX::Draw(View const & view)
{
	if (!Welds(view) || view.Count <= 0) return;
	for (int arm = 0; arm < 4; ++arm) {
		Torch const torch = Find_Torch(view, arm);
		if (torch.Node >= 0 && torch.Burns > 0.02f) Draw_Torch(view, torch, arm);
	}
	if (view.Piece == MeshPieces::PIECE_SHOP) {
		Draw_Table(view);
	} else if (view.In.Door > 0.05f) {
		float x, y, depth;
		Project(view, 0, GATE_AT[0], GATE_AT[1], GATE_AT[2], x, y, depth);
		GpuPost_Fx_Ellipse(GPU_FX_WORLD, GPU_FX_ADD, x, y, 24.0f * view.In.Door, 14.0f, 2.0f,
			GATE_LIGHT[0], GATE_LIGHT[1], GATE_LIGHT[2], 0.16f * view.In.Door, depth - 6.0f);
	}
}


int PieceFX::Lights(View const & view, Light (&out)[LIGHTS_MAX])
{
	if (!Welds(view) || view.Count <= 0) return 0;
	int count = 0;
	float const night = 0.55f + 0.45f * view.Night;
	for (int arm = 0; arm < 4; ++arm) {
		Torch const torch = Find_Torch(view, arm);
		if (torch.Node < 0 || torch.Burns <= 0.02f) continue;
		Light & light = out[count++];
		light.Node = torch.Node;
		std::copy_n(torch.At, 3, light.At);
		std::copy_n(ARC_LIGHT, 3, light.Colour);
		light.Reach = 230.0f;
		light.Strength = 0.42f * torch.Burns * Flicker(view, arm) * night;
	}
	if (view.Piece == MeshPieces::PIECE_FACTORY && view.In.Door > 0.02f) {
		Light & light = out[count++];
		light.Node = 0;
		std::copy_n(GATE_AT, 3, light.At);
		std::copy_n(GATE_LIGHT, 3, light.Colour);
		light.Reach = 300.0f;
		light.Strength = 0.42f * view.In.Door * night;
	} else if (view.Piece == MeshPieces::PIECE_SHOP && view.In.Work > 0.05f) {
		int const table = Find_Node(view, "table");
		if (table >= 0) {
			Light & light = out[count++];
			light.Node = table;
			light.At[2] = 1.5f * METRE;
			std::copy_n(RING_LIGHT, 3, light.Colour);
			light.Reach = 260.0f;
			light.Strength = 0.22f * view.In.Work * night;
		}
	}
	return count;
}
