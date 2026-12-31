/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a machine on legs comes down (walkerwreck.h), on stick figures with a box for every node.

#include "walkerwreck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


using GpuMeshPose::Mat34;

struct Figure
{
	int Count = 0;
	Mat34 Nodes[16];
	float Box[16][3] = {};		// Half its size; a foot's box ends at its sole.
	float Middle[16][3] = {};
};

void Part(Figure & f, int n, float x, float y, float z, float hx, float hy, float hz, float mz = 0.0f)
{
	f.Nodes[n] = Mat34::Translation(x, y, z);
	f.Box[n][0] = hx;
	f.Box[n][1] = hy;
	f.Box[n][2] = hz;
	f.Middle[n][2] = mz;
	f.Count = (n + 1 > f.Count) ? n + 1 : f.Count;
}

// The Titan's measures (MMCH.TSM). In the middle of a step one foot is this far ahead and the other as far behind, the first lifted.
Figure Biped(float step = 0.0f, float lift = 0.0f)
{
	Figure f;
	Part(f, 0, -4.5f, 0, 19, 7, 6, 7, 3);
	for (int leg = 0; leg < 2; ++leg) {
		float const y = leg ? -6.9f : 6.9f;
		float const x = 3.5f + (leg ? -step : step);
		float const drop = 16.1f - (leg ? 0.0f : lift);
		float const thigh = 5.2f;
		float const shin = 11.8f;
		float const apart = std::hypot(x, drop);
		float const along = (thigh * thigh - shin * shin + apart * apart) / (2.0f * apart);
		float const out = std::sqrt(std::max(thigh * thigh - along * along, 0.0f));
		Part(f, 1 + 3 * leg, -4.5f, y, 19, 5, 3, 5.4f, -2.3f);
		Part(f, 2 + 3 * leg, -4.5f + (x * along + drop * out) / apart, y, 19.0f - (drop * along - x * out) / apart, 6.8f, 2.8f, 5.7f, -6.8f);
		Part(f, 3 + 3 * leg, -4.5f + x, y, 19.0f - drop, 9.8f, 4, 1.8f, -1.0f);
	}
	Part(f, 7, -2.8f, 0, 23.6f, 21, 12, 18, 18);
	Part(f, 8, 6.6f, -10.9f, 23.6f, 11, 2, 2.7f);
	Part(f, 9, 20.3f, -10.9f, 23.6f, 16, 1, 1);
	return f;
}

struct Extent
{
	Figure const & F;
	void operator()(Mat34 const * nodes, unsigned which, float const * up, float & low, float & high) const
	{
		low = 1.0e9f;
		high = -1.0e9f;
		for (int n = 0; n < F.Count; ++n) {
			for (int c = 0; ((which >> n) & 1u) != 0u && c < 8; ++c) {
				float x, y, z;
				nodes[n].Transform_Point(((c & 1) ? 1.0f : -1.0f) * F.Box[n][0], ((c & 2) ? 1.0f : -1.0f) * F.Box[n][1], F.Middle[n][2] + ((c & 4) ? 1.0f : -1.0f) * F.Box[n][2], x, y, z);
				float const over = (up[0] * x + up[1] * y + up[2] * z) / up[2];
				low = std::min(low, over);
				high = std::max(high, over);
			}
		}
	}
};

// The farthest any corner of a node's box is from where it was.
float Farthest(Figure const & f, int n, Mat34 const & a, Mat34 const & b)
{
	float most = 0.0f;
	for (int c = 0; c < 8; ++c) {
		float const x = ((c & 1) ? 1.0f : -1.0f) * f.Box[n][0];
		float const y = ((c & 2) ? 1.0f : -1.0f) * f.Box[n][1];
		float const z = f.Middle[n][2] + ((c & 4) ? 1.0f : -1.0f) * f.Box[n][2];
		float p[3];
		float q[3];
		a.Transform_Point(x, y, z, p[0], p[1], p[2]);
		b.Transform_Point(x, y, z, q[0], q[1], q[2]);
		most = std::max(most, std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]));
	}
	return most;
}

float Between(Mat34 const & a, Mat34 const & b)
{
	return std::sqrt((a.M[3] - b.M[3]) * (a.M[3] - b.M[3]) + (a.M[7] - b.M[7]) * (a.M[7] - b.M[7]) + (a.M[11] - b.M[11]) * (a.M[11] - b.M[11]));
}

}


int main()
{
	Figure const stands = Biped();
	WalkerWreck::Plan const plan = WalkerWreck::Plan_Of(GpuMeshPose::RIG_TITAN, stands.Count, nullptr);
	Check(plan.Legs == 2 && (plan.Hull | plan.Upper) == 0x381u, "it knows the Titan's legs from its body");
	Check(WalkerWreck::Plan_Of(GpuMeshPose::RIG_VEHICLE, 10, nullptr).Legs == 0, "a tank has no legs to fall off");

	Mat34 out[16];
	bool same = true;
	bool whole = true;
	bool lies = true;
	bool sound = true;
	bool feet = true;
	float jump = 0.0f;
	float const poses[][2] = { { 0.0f, 0.0f }, { 3.0f, 2.0f }, { 5.0f, 0.0f }, { -4.0f, 3.0f }, { -6.0f, 0.5f } };
	for (auto const & walks : poses) {
		Figure const f = Biped(walks[0], walks[1]);
		Extent const extent{ f };
		for (int fall_of = 0; fall_of < 2 * 3 * 3; ++fall_of) {
			WalkerWreck::Fall fall;
			fall.Heading = WalkerWreck::Heading_Of(plan, f.Nodes, (fall_of & 1) ? 1.0f : -1.0f, 0.5f * float(fall_of / 2 % 3));
			float const slope = 0.2f * float(fall_of / 6);
			float const length = std::sqrt(1.0f + slope * slope);
			fall.Up[0] = slope / length;
			fall.Up[2] = 1.0f / length;
			Mat34 was[16];
			std::copy(f.Nodes, f.Nodes + f.Count, was);
			for (float t = 0.0f; t < 2.0f; t += 0.0005f) {
				WalkerWreck::Pose(plan, f.Nodes, f.Count, fall, t, extent, out);
				for (int n = 0; n < f.Count; ++n) {
					for (float const v : out[n].M) {
						sound = sound && std::isfinite(v);
					}
					if (t == 0.0f) {
						same = same && Farthest(f, n, out[n], f.Nodes[n]) == 0.0f;
					}
					jump = std::max(jump, Farthest(f, n, out[n], was[n]));
				}
				std::copy(out, out + f.Count, was);
				for (int leg = 0; leg < 2; ++leg) {
					int const hip = 1 + 3 * leg;
					whole = whole && std::fabs(Between(out[hip], out[hip + 1]) - Between(f.Nodes[hip], f.Nodes[hip + 1])) < 0.01f
						&& std::fabs(Between(out[hip + 1], out[hip + 2]) - Between(f.Nodes[hip + 1], f.Nodes[hip + 2])) < 0.01f
						&& std::fabs(Between(out[0], out[hip]) - Between(f.Nodes[0], f.Nodes[hip])) < 0.01f;
				}
				whole = whole && std::fabs(Between(out[0], out[7]) - Between(f.Nodes[0], f.Nodes[7])) < 0.01f;
			}
			float low = 0.0f;
			float high = 0.0f;
			extent(out, plan.Hull | plan.Upper, fall.Up, low, high);
			lies = lies && std::fabs(low + plan.Dent) < 0.05f && high < 42.0f;
			for (int leg = 0; leg < 2; ++leg) {
				extent(out, 1u << (3 + 3 * leg), fall.Up, low, high);
				// Uphill of where the body lies the ground can be a little out of a leg's reach.
				feet = feet && low > -0.1f && low < ((slope > 0.0f) ? 1.5f : 0.1f);
			}
		}
	}
	Check(sound, "no number is lost on the way");
	Check(same, "it starts in exactly the pose it was drawn in");
	Check(whole, "every joint stays closed and every bone as long as it is");
	std::printf("the most any corner moves in half a thousandth of a second: %.2f\n", jump);
	Check(jump < 1.0f, "nothing jumps from half a thousandth of a second to the next");
	Check(lies, "in the end its body lies on the ground, on a slope too");
	Check(feet, "and its feet are on the ground");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
