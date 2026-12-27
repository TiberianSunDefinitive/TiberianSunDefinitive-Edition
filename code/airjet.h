/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshvehicle.h"

#include <algorithm>
#include <cmath>

/*
 * Where the jets of a flier leave it (shaderfx.cpp; tests/gpumesh). A lift duct is a ring round a fan; its jet comes out of the
 * mouth on its underside. Seen from above at 30 degrees the near wall of the ring hides the mouth, so a jet comes into sight at the
 * lower edge of the ring and nowhere higher. All in the axes of the model and of the voxel, which are the same: x ahead, y to
 * the left, z up, one unit a pixel, from the point the body is drawn at. Render-only.
 */
namespace AirJet {

using GpuMeshPose::Mat34;

// The middle of a duct's mouth and its radius.
struct Mouth
{
	float X, Y, Z, R;
};

// The body as it was drawn: its matrix, the point it stands about (tactical px) and its depth adjust.
struct Body
{
	Mat34 Hull = Mat34::Identity();
	float X = 0.0f, Y = 0.0f;
	float ZAdjust = 0.0f;
	GpuMeshPose::Stacked Stack;
};

// A jet as the effect layer draws it.
struct Jet
{
	float X, Y;				// Where it comes into sight, tactical px: the ring's lower edge toward the viewer.
	float DirX, DirY;		// Its way over the screen, unit length.
	float Z, Slope;			// Its depth offset there (vs_cfx.sc) and what each pixel along it adds.
	float Tilt;				// From the short axis of the mouth, as it is seen, to that way, radians.
	float Half;				// The mouth's short half axis, pixels; below 0 when the mouth is turned to the viewer and nothing hides it.
	float Side;				// Above 0 on the viewer's side of the body's middle.
};

// Toward the viewer, who stands 30 degrees over the ground.
inline float Toward(float const p[3])
{
	return GpuMeshPose::SIN_60 * GpuMeshPose::INV_SQRT2 * (p[0] - p[1]) + 0.5f * p[2];
}

// Right of and below the draw point.
inline void On_Screen(float const p[3], float & x, float & y)
{
	x = GpuMeshPose::INV_SQRT2 * (p[0] + p[1]);
	y = 0.5f * GpuMeshPose::INV_SQRT2 * (p[0] - p[1]) - GpuMeshPose::SIN_60 * p[2];
}

/*
 * The depth offset (vs_cfx.sc: from the ground of its own pixel row) that puts a point where the body's own pixels have it: a
 * voxel's and a model's stand at their true depth, a Carryall's over its load as GpuMeshPose::Stacked says.
 */
inline float Offset(Body const & body, float const p[3])
{
	float x = 0.0f;
	float y = 0.0f;
	On_Screen(p, x, y);
	float const toward = Toward(p);
	return body.ZAdjust + y - 0.57735027f * toward - GpuMeshPose::Stacked_Nearer(body.Stack, y, toward) - GpuMeshPose::Stacked_Clear(body.Stack, y);
}

// frame: what the mouth is fixed to, a model's fan or the hull. lean: how far the jet is blown aft, 0 .. 1 of its own way down.
inline Jet Find(Body const & body, Mat34 const & frame, Mouth const & mouth, float lean)
{
	Jet jet = {};
	float c[3];
	frame.Transform_Point(mouth.X, mouth.Y, mouth.Z, c[0], c[1], c[2]);
	float const up[3] = { frame.M[2], frame.M[6], frame.M[10] };
	float cx = 0.0f;
	float cy = 0.0f;
	On_Screen(c, cx, cy);

	// Straight out of the mouth, and aft by the lean: both as long on the screen for a level body at every heading.
	float aft[3] = { -body.Hull.M[0], -body.Hull.M[4], -body.Hull.M[8] };
	float ax = 0.0f;
	float ay = 0.0f;
	On_Screen(aft, ax, ay);
	float const blown = lean / std::max(std::hypot(ax, ay), 0.3f);
	float way[3];
	for (int k = 0; k < 3; ++k) {
		way[k] = -up[k] / GpuMeshPose::SIN_60 + aft[k] * blown;
	}
	float wx = 0.0f;
	float wy = 0.0f;
	On_Screen(way, wx, wy);
	float const seen = std::hypot(wx, wy);
	float const length = std::max(seen, 0.05f);		// A jet that points at the viewer has no way over the screen.
	jet.DirX = (seen > 0.05f) ? wx / seen : 0.0f;
	jet.DirY = (seen > 0.05f) ? wy / seen : 1.0f;

	// The mouth is an ellipse whose short axis is the way its upward normal goes over the screen.
	float const facing = Toward(up);				// Above 0: seen from its closed upper side.
	float nx = 0.0f;
	float ny = 0.0f;
	On_Screen(up, nx, ny);
	float const n = std::hypot(nx, ny);
	bool const hidden = facing > 0.0f && n > 0.05f;
	jet.Half = hidden ? mouth.R * facing : -1.0f;
	float const down = hidden ? jet.Half : 0.0f;
	if (hidden) {
		nx /= -n;
		ny /= -n;
		jet.Tilt = std::atan2(nx * -jet.DirY + ny * jet.DirX, nx * jet.DirX + ny * jet.DirY);
	}
	jet.X = body.X + cx + nx * down;
	jet.Y = body.Y + cy + ny * down;

	// The jet itself runs down the duct's axis, behind the near wall: its depth is the axis' where it comes into sight.
	float at[3];
	float on[3];
	for (int k = 0; k < 3; ++k) {
		at[k] = c[k] + way[k] / length * down;
		on[k] = at[k] + way[k] / length;
	}
	jet.Z = Offset(body, at);
	jet.Slope = Offset(body, on) - jet.Z;
	float const middle[3] = { c[0] - body.Hull.M[3], c[1] - body.Hull.M[7], 0.0f };
	jet.Side = Toward(middle);
	return jet;
}

// How much is seen of what lies in the rear face of a body, 0 .. 1: side of it from the side, up to behind more from behind.
inline float Seen_Aft(Body const & body, float side, float behind)
{
	float const aft[3] = { -body.Hull.M[0], -body.Hull.M[4], -body.Hull.M[8] };
	return std::clamp(side + behind * Toward(aft), 0.0f, 1.0f);
}

// Behind a mouth, at the edge of its ring farthest aft: where a trail begins. In the body's axes about its draw point.
inline void Behind(Body const & body, Mat34 const & frame, Mouth const & mouth, float out[3])
{
	frame.Transform_Point(mouth.X, mouth.Y, mouth.Z, out[0], out[1], out[2]);
	for (int k = 0; k < 3; ++k) {
		out[k] -= body.Hull.M[k * 4] * mouth.R;
	}
}

/*
 * Where the port (0) and the starboard (1) trail of a machine begin: behind the last of the mouths on each side. One in the middle
 * serves both, which leave its ring a little to either side. Answers one bit for each side that has a mouth and leaves the start of
 * the other as it is.
 */
inline int Trail_Starts(Body const & body, int count, Mat34 const * frames, Mouth const * mouths, float (&start)[2][3])
{
	float last[2] = { 1.0e6f, 1.0e6f };
	int found = 0;
	for (int k = 0; k < count; ++k) {
		float const r = mouths[k].R;
		float p[3];
		Behind(body, frames[k], mouths[k], p);
		float ahead = 0.0f;
		float left = 0.0f;
		for (int n = 0; n < 3; ++n) {
			ahead += body.Hull.M[n * 4] * (p[n] - body.Hull.M[n * 4 + 3]);
			left += body.Hull.M[n * 4 + 1] * (p[n] - body.Hull.M[n * 4 + 3]);
		}
		bool const middle = std::fabs(left) <= 0.5f * r;
		for (int side = 0; side < 2; ++side) {
			float const out = (side == 0) ? 1.0f : -1.0f;
			if ((!middle && left * out <= 0.0f) || ahead >= last[side]) {
				continue;
			}
			last[side] = ahead;
			found |= 1 << side;
			// Six tenths of the radius aside the ring's edge is eight tenths of it aft.
			float const aside = middle ? 0.6f * r * out - left : 0.0f;
			float const less = middle ? 0.2f * r : 0.0f;
			for (int n = 0; n < 3; ++n) {
				start[side][n] = p[n] + body.Hull.M[n * 4 + 1] * aside + body.Hull.M[n * 4] * less;
			}
		}
	}
	return found;
}

}	// namespace AirJet
