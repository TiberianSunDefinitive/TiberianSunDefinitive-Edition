/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where the jets of a jump jet soldier's pack come out (jumpjetpack.h).

#include "jumpjetpack.h"

#include <cstdio>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Vertex
{
	int Node;
	float At[3];
};

int const PACK = 18;
float const REST[3] = { -2.0f, 0.0f, 18.0f };
float const CHEST[3] = { 0.0f, 0.0f, 18.0f };

// A ring of eight about a nozzle's mouth, and its other end.
void Nozzle(std::vector<Vertex> & into, float x, float y, float z, float radius)
{
	for (int i = 0; i < 8; i++) {
		float const turn = 0.785398f * i;
		into.push_back({ PACK, { x + radius * std::cos(turn), y + radius * std::sin(turn), z } });
		into.push_back({ PACK, { x + 0.3f * radius * std::cos(turn), y + 0.3f * radius * std::sin(turn), z + 3.0f } });
	}
}

JumpjetPack::Nozzles Find(std::vector<Vertex> const & all, float const (&rest)[3] = REST)
{
	return JumpjetPack::Measure(all.size(), PACK, rest, CHEST, [&](std::size_t i, int & node, float (&at)[3]) {
		node = all[i].Node;
		for (int c = 0; c < 3; c++) {
			at[c] = all[i].At[c];
		}
	});
}

bool Near(float value, float want) { return std::fabs(value - want) < 0.05f; }

}	// namespace


int main(void)
{
	std::vector<Vertex> soldier;
	Nozzle(soldier, -4.9f, 1.9f, 11.6f, 1.4f);
	Nozzle(soldier, -4.6f, -1.8f, 11.7f, 1.3f);
	soldier.push_back({ PACK, { -3.0f, 0.0f, 9.0f } });		// A strap down the middle belongs to neither.
	soldier.push_back({ 3, { -1.0f, 2.0f, 0.0f } });		// His foot.
	JumpjetPack::Nozzles const found = Find(soldier);
	Check(found.Valid, "a pack with two nozzles is found");
	Check(Near(found.At[0][0], -4.9f) && Near(found.At[0][1], 1.9f) && Near(found.At[0][2], 11.6f) && Near(found.Radius[0], 1.4f), "the left mouth, and how wide it is");
	Check(Near(found.At[1][0], -4.6f) && Near(found.At[1][1], -1.8f) && Near(found.At[1][2], 11.7f) && Near(found.Radius[1], 1.3f), "the right one, a little higher and nearer");

	std::vector<Vertex> single;
	Nozzle(single, -4.9f, 1.9f, 11.6f, 1.4f);
	Check(!Find(single).Valid, "with something on one side only it is no such pack");
	float const hand[3] = { 2.0f, 5.0f, 14.0f };
	Check(!Find(soldier, hand).Valid, "nor is a second weapon, in the hand");
	Check(!Find({}).Valid, "nor a soldier without either");

	std::printf(Failures ? "%d FAILED\n" : "all passed\n", Failures);
	return Failures ? 1 : 0;
}
