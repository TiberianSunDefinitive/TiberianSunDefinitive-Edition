/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Burning trees (treeburn.h): a burn front over the sprite from where the fire started, char and drifting embers, no flames.

#include "treeburn.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A tree-like sprite: a round crown on a thin trunk, w x h.
std::vector<uint8_t> Tree_Mask(int w, int h)
{
	std::vector<uint8_t> mask(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
	float const cx = 0.5f * static_cast<float>(w);
	float const cy = 0.38f * static_cast<float>(h);
	float const r = 0.45f * static_cast<float>(w);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float const dx = static_cast<float>(x) + 0.5f - cx;
			float const dy = static_cast<float>(y) + 0.5f - cy;
			bool const crown = dx * dx + dy * dy <= r * r;
			bool const trunk = std::abs(dx) <= 2.0f && y > static_cast<int>(cy);
			mask[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = (crown || trunk) ? 1 : 0;
		}
	}
	return mask;
}

bool On_Sprite(std::vector<uint8_t> const & mask, int w, float x, float y)
{
	int const ix = static_cast<int>(x);
	int const iy = static_cast<int>(y);
	return ix >= 0 && iy >= 0 && ix < w && mask[static_cast<size_t>(iy) * static_cast<size_t>(w) + static_cast<size_t>(ix)] != 0;
}

}


int main()
{
	int const w = 64;
	int const h = 90;
	std::vector<uint8_t> const mask = Tree_Mask(w, h);

	// Lit at its foot: the reach is the crown's top.
	TreeBurn::Shape const foot = TreeBurn::Read_Shape(mask.data(), w, h, 0.5f * w, static_cast<float>(h));
	Check(foot.Top < 6.0f && foot.Bottom == static_cast<float>(h) && foot.Left < 6.0f && foot.Right > w - 6.0f, "the silhouette's bounds are the sprite's");
	float const far = TreeBurn::Reach(0.0f, foot.Top - static_cast<float>(h));
	Check(std::abs(foot.Reach - far) < 4.0f, "lit at the foot: the farthest point is the top of the crown");
	Check(TreeBurn::Reach(0.0f, -20.0f) < TreeBurn::Reach(20.0f, 0.0f) && TreeBurn::Reach(0.0f, 20.0f) == TreeBurn::Reach(20.0f, 0.0f), "the fire climbs faster than it spreads sideways or down");

	// Lit from a neighbour on the right: the same bounds, the farthest point now on the left.
	TreeBurn::Shape const side = TreeBurn::Read_Shape(mask.data(), w, h, static_cast<float>(w) + 40.0f, 0.4f * h);
	Check(side.Left == foot.Left && side.Right == foot.Right && side.Top == foot.Top, "the same bounds whatever the starting point");
	Check(side.Reach > foot.Reach, "lit from beside the tree: the far side is farther");

	// A bare trunk still burns; an empty frame does not.
	std::vector<uint8_t> thin(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
	for (int y = 10; y < 80; y++) {
		thin[static_cast<size_t>(y) * w + 30] = 1;
	}
	TreeBurn::Shape const trunk = TreeBurn::Read_Shape(thin.data(), w, h, 32.0f, 90.0f);
	Check(trunk.Reach > 40.0f && trunk.Right - trunk.Left == 1.0f, "a bare trunk burns");
	std::vector<uint8_t> empty(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
	Check(TreeBurn::Read_Shape(empty.data(), w, h, 32.0f, 90.0f).Reach == 0.0f, "an empty frame does not burn");

	// The front: small at first, at the far side after ENGULF_FRAMES, never going back.
	float const reach = foot.Reach;
	Check(TreeBurn::Front(0.0f, reach) > 0.0f && TreeBurn::Front(0.0f, reach) < 0.2f * reach, "lit: a small patch burns");
	Check(std::abs(TreeBurn::Front(static_cast<float>(TreeBurn::ENGULF_FRAMES), reach) - reach) < 1e-3f, "after the engulfing time the whole tree burns");
	bool rising = true;
	for (int age = 0; age < TreeBurn::ENGULF_FRAMES + 60; age += 10) {
		rising = rising && TreeBurn::Front(static_cast<float>(age + 10), reach) >= TreeBurn::Front(static_cast<float>(age), reach);
	}
	Check(rising, "the front only moves on");
	float const mid = 0.6f * reach;
	float const at = TreeBurn::Reached_At(mid, reach);
	Check(std::abs(TreeBurn::Front(at, reach) - mid) < 0.01f, "Reached_At is when the front gets there");

	// A point's fire grows once the front passed it.
	Check(TreeBurn::Level_At(mid, reach, at - 1.0f, 1.0f) == 0.0f, "a part not reached yet does not burn");
	Check(TreeBurn::Level_At(mid, reach, at + TreeBurn::GROW_FRAMES, 1.0f) > 0.99f, "and burns fully a little after");
	Check(TreeBurn::Level_At(0.0f, reach, 0.0f, 1.0f) > 0.3f, "the point it was lit burns at once");

	// The burning share only grows while the fire burns, to 1.
	float prev = -1.0f;
	rising = true;
	int const full = TreeBurn::ENGULF_FRAMES + TreeBurn::GROW_FRAMES;
	for (int age = 0; age <= full; age += 15) {
		float const share = TreeBurn::Burning_Share(reach, static_cast<float>(age), 1.0f);
		rising = rising && share >= prev - 1e-5f;
		prev = share;
	}
	Check(rising && prev > 0.99f, "the burning share only grows, to 1");

	// Dying down: the parts lit first go out first, the far side last.
	float const f = static_cast<float>(full);
	Check(TreeBurn::Level_At(0.1f * reach, reach, f, 0.5f) == 0.0f && TreeBurn::Level_At(0.95f * reach, reach, f, 0.5f) > 0.9f, "half faded: the near side is out, the far side still burns");
	float const half = TreeBurn::Burning_Share(reach, f, 0.5f);
	Check(half > 0.05f && half < 0.95f, "and part of the tree still burns");
	Check(TreeBurn::Burning_Share(reach, f, 0.0f) == 0.0f, "out: nothing burns");

	// The heat (it drives the smoke) is the hottest part: at least the share, 1 once a part burns fully, 0 once out.
	Check(TreeBurn::Heat(reach, 0.0f, 1.0f) > 0.3f, "lit: the smoke starts at once");
	Check(TreeBurn::Heat(reach, f, 1.0f) > 0.99f && TreeBurn::Heat(reach, f, 0.5f) >= half, "the heat is the hottest part, never below the share");
	Check(TreeBurn::Heat(reach, f, 0.0f) == 0.0f && TreeBurn::Heat(0.0f, f, 1.0f) == 0.0f, "out, or no tree: no heat");

	// Embers: lofted up, then floating downwind; they brighten quickly, cool and dim to nothing, never move fast.
	TreeBurn::Ember const e0 = TreeBurn::Ember_At(0.0f, 0.5f, 0.3f, 1.0f);
	TreeBurn::Ember const e1 = TreeBurn::Ember_At(1.0f, 0.5f, 0.3f, 1.0f);
	Check(e0.Dx == 0.0f && e0.Dy == 0.0f && e0.Glow == 0.0f, "an ember starts at the crown, dark");
	Check(e1.Glow == 0.0f && e1.Cool == 1.0f && e1.Dy < -0.5f * TreeBurn::EMBER_RISE_PX, "and ends high, cooled and out");
	Check(TreeBurn::Ember_At(0.2f, 0.5f, 0.3f, 1.0f).Glow > 0.6f, "it glows soon after it leaves");
	bool up = true;
	bool slows = true;
	float last_dy = 0.0f;
	float last_step = 1e9f;
	for (int i = 1; i <= 20; i++) {
		TreeBurn::Ember const e = TreeBurn::Ember_At(static_cast<float>(i) / 20.0f, 0.5f, 0.3f, 0.0f);
		float const step = last_dy - e.Dy;
		up = up && step > 0.0f;
		slows = slows && step <= last_step + 1e-4f;
		last_step = step;
		last_dy = e.Dy;
	}
	Check(up && slows, "it only rises, quickly at first, then floats");
	Check(TreeBurn::Ember_At(1.0f, 0.5f, 0.0f, 1.0f).Dx > TreeBurn::Ember_At(1.0f, 0.5f, 0.0f, -1.0f).Dx + TreeBurn::EMBER_DRIFT_PX, "the wind carries it downwind");
	Check(std::abs(TreeBurn::Ember_At(0.5f, 0.5f, 0.3f, 0.0f).Dx) <= TreeBurn::EMBER_SWIRL_PX, "with no wind it only sways");
	Check(TreeBurn::Ember_At(0.0f, 1.0f, 0.0f, 0.0f).Size > TreeBurn::Ember_At(1.0f, 1.0f, 0.0f, 0.0f).Size, "it shrinks as it cools");

	// The char glows a while after the fire, then cools.
	Check(TreeBurn::Ember_Glow(0) == 1.0f && TreeBurn::Ember_Glow(TreeBurn::EMBER_FRAMES / 2) < 0.5f && TreeBurn::Ember_Glow(TreeBurn::EMBER_FRAMES) == 0.0f, "embers cool after the fire");

	return (Failures == 0) ? 0 : 1;
}
