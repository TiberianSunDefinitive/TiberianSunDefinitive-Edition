/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A building's model breaking into pieces (meshwreck.h): the cut, and the four ways it falls.

#include "meshwreck.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using GpuMeshPose::Mat34;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Vertex
{
	float Pos[3];
	float Normal[3];
	float UvNode[3];
	float Way[4];
};

struct Model
{
	std::vector<Vertex> Verts;
	std::vector<uint32_t> Index;

	void Quad(float const (&a)[3], float const (&b)[3], float const (&c)[3], float const (&d)[3], float const (&n)[3], int node)
	{
		uint32_t const at = uint32_t(Verts.size());
		for (float const * p : { a, b, c, d }) {
			Verts.push_back(Vertex{ { p[0], p[1], p[2] }, { n[0], n[1], n[2] }, { p[0] * 0.01f, p[1] * 0.01f, float(node) }, {} });
		}
		for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) {
			Index.push_back(at + k);
		}
	}

	// Walls and a roof about a middle, on the ground.
	void House(float x, float y, float half, float base, float top, int node)
	{
		float const l = x - half, r = x + half, f = y - half, b = y + half;
		Quad({ l, f, base }, { r, f, base }, { r, f, top }, { l, f, top }, { 0, -1, 0 }, node);
		Quad({ r, f, base }, { r, b, base }, { r, b, top }, { r, f, top }, { 1, 0, 0 }, node);
		Quad({ r, b, base }, { l, b, base }, { l, b, top }, { r, b, top }, { 0, 1, 0 }, node);
		Quad({ l, b, base }, { l, f, base }, { l, f, top }, { l, b, top }, { -1, 0, 0 }, node);
		Quad({ l, f, top }, { r, f, top }, { r, b, top }, { l, b, top }, { 0, 0, 1 }, node);
	}

	float Area(void) const
	{
		float sum = 0.0f;
		for (size_t i = 0; i < Index.size(); i += 3) {
			float const * a = Verts[Index[i]].Pos, * b = Verts[Index[i + 1]].Pos, * c = Verts[Index[i + 2]].Pos;
			float const u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			float const n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
			sum += 0.5f * std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		}
		return sum;
	}
};

}

int main()
{
	using namespace CollapseMath;

	Model model;
	model.House(0.0f, 0.0f, 30.0f, 0.0f, 60.0f, 0);
	model.House(0.0f, 0.0f, 3.0f, 0.0f, 6.0f, 1);		// A fitting on a node of its own, on the roof.
	float const rest[2][3] = { {}, { 10.0f, 10.0f, 60.0f } };
	float const whole = model.Area();
	GpuMeshWreck::Pieces pieces;
	GpuMeshWreck::Cut(model.Verts, model.Index, rest, pieces);

	Check(pieces.Count >= 8 && pieces.Count <= GpuMeshWreck::PIECES_MAX, "a house breaks into 8 to 24 pieces");
	Check(std::fabs(model.Area() - whole) < 0.001f * whole, "and nothing of its surface is lost");
	bool one_piece = true, on_node = true;
	std::vector<int> fitting;
	for (size_t i = 0; i < model.Index.size(); i += 3) {
		one_piece = one_piece && model.Verts[model.Index[i]].UvNode[2] == model.Verts[model.Index[i + 1]].UvNode[2]
			&& model.Verts[model.Index[i]].UvNode[2] == model.Verts[model.Index[i + 2]].UvNode[2];
	}
	float share = 0.0f;
	int on_roof = 0;
	for (int i = 0; i < pieces.Count; ++i) {
		share += pieces.List[i].Share;
		on_roof += pieces.List[i].Node == 1 ? 1 : 0;
		on_node = on_node && pieces.List[i].Node >= 0 && pieces.List[i].Node < 2;
	}
	Check(one_piece, "every face belongs to one piece");
	Check(on_node && on_roof == 1, "a small fitting stays in one piece, on its own node");
	Check(std::fabs(share - 1.0f) < 0.001f, "the shares of the surface make one");

	Mat34 const nodes[2] = { Mat34::Identity(), Mat34::Translation(rest[1][0], rest[1][1], rest[1][2]) };
	char const * const names[4] = { "sink", "blowout", "topple", "implode" };
	for (int style = 0; style < 3; ++style) {
		for (int mode = 0; mode < 4; ++mode) {
			for (uint32_t seed = 1; seed < 40; ++seed) {
				GpuMeshWreck::Times const when = GpuMeshWreck::Times_Of(Mode(mode), KIND_LARGE, style, true, false);
				GpuMeshWreck::Fall fall;
				fall.Make(pieces, nodes, 0u, Mode(mode), when, seed);
				bool stands = true, over = true, steady = true, down = true, finite = true;
				float last[GpuMeshWreck::PIECES_MAX][3] = {};
				float const step = 1.0f / 240.0f;
				for (float t = 0.0f; t < when.Gone + 0.1f; t += step) {
					Mat34 moves[GpuMeshWreck::PIECES_MAX];
					if (!fall.Pose(t, moves)) {
						over = over && t >= when.Gone;
						continue;
					}
					over = over && t < when.Gone;
					float top = -1.0e9f;
					for (int i = 0; i < fall.Size(); ++i) {
						Mat34 const m = GpuMeshPose::Multiply(moves[i], fall.Stood(i));
						float at[3];
						m.Transform_Point(pieces.List[i].Centre[0], pieces.List[i].Centre[1], pieces.List[i].Centre[2], at[0], at[1], at[2]);
						finite = finite && std::isfinite(at[0] + at[1] + at[2]);
						if (t < fall.Breaks_At()) {
							stands = stands && std::fabs(moves[i].M[11]) < 0.001f && std::fabs(moves[i].M[3]) < 1.0f && std::fabs(moves[i].M[7]) < 1.0f;
						}
						if (t > 0.0f) {
							float const way = std::sqrt((at[0] - last[i][0]) * (at[0] - last[i][0]) + (at[1] - last[i][1]) * (at[1] - last[i][1]) + (at[2] - last[i][2]) * (at[2] - last[i][2]));
							steady = steady && way < 2.5f;
						}
						std::copy(at, at + 3, last[i]);
						for (float const (&p)[3] : pieces.List[i].Points) {
							float x, y, z;
							m.Transform_Point(p[0], p[1], p[2], x, y, z);
							top = std::max(top, z);
						}
					}
					down = down && (t < when.Gone - 0.002f || top < 1.0f);
				}
				if (!stands || !over || !steady || !down || !finite) {
					std::printf("style %d %s seed %u: stands %d, over %d, steady %d, down %d, finite %d\n", style, names[mode], seed, stands, over, steady, down, finite);
					Failures++;
				}
			}
		}
	}
	Check(Failures == 0, "in every style and way: stands until it breaks, moves without a jump, ends under the ground");

	GpuMeshWreck::Fall part;
	part.Make(pieces, nodes, 1u, COLLAPSE_SINK, GpuMeshWreck::Times_Of(COLLAPSE_SINK, KIND_SMALL, 1, false, false), 7u);
	Mat34 moves[GpuMeshWreck::PIECES_MAX];
	Check(part.Pose(0.5f, moves) && moves[0].M[0] == 0.0f && (part.Left_Out() & 1u) != 0u, "a part that was not shown does not fall");
	Check(part.Nearest(10.0f, 10.0f, 60.0f) > 0, "what stood on it has a piece to ride on");

	std::printf("%d failures\n", Failures);
	return Failures != 0 ? 1 : 0;
}
