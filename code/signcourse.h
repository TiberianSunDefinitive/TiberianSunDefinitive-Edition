/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpose.h"

#include <algorithm>
#include <cmath>
#include <cstring>

/*
 * The course of the crate pickup signs ([Powerups] animations, HD\Vehicles\SIGN_<NAME>.TSM): where every part of a sign stands at a
 * moment of its 1999 animation. Read out of the 1999 pictures frame by frame; at a whole number `at` the sign is as that picture shows it.
 * Pure header: no engine types, compiled by the sheets' tool as it is.
 *
 * A sign's own axes: X to the right, Y up, Z to the viewer; one unit is one pixel at 1x. Place_In_World turns them into the mesh world.
 */
namespace SignCourse {

using GpuMeshPose::Mat34;
using GpuMeshPose::Multiply;

inline constexpr int MAX_PARTS = 16;
inline constexpr int MAX_LAYERS = 3;
inline constexpr float DEG = GpuMeshPose::PI_F / 180.0f;
inline constexpr float GONE = 1.0e-3f;		// A part smaller than this is left out.
inline constexpr double PACE = 7.5;			// Pictures a second at the normal speed: Rate=400, two ticks a picture.

enum SignType {
	SIGN_NONE = -1,
	SIGN_MONEY,
	SIGN_VETERAN,
	SIGN_HEALALL,
	SIGN_HEALONE,
	SIGN_ARMOR,
	SIGN_CLOAK,
	SIGN_SHROUDX,
	SIGN_CHEMISLE,
	SIGN_REVEAL,
	SIGN_FIREPOWR,
	SIGN_COUNT
};

struct SignInfo {
	char const * Anim;		// Name of the animation.
	char const * Model;		// Its model.
	int Pictures;			// Pictures of the 1999 animation; the model stands for no other.
	int Parts;				// Nodes of the model.
};

inline constexpr SignInfo SIGNS[SIGN_COUNT] = {
	{ "MONEY", "SIGN_MONEY", 23, 1 },
	{ "VETERAN", "SIGN_VETERAN", 23, 1 },
	{ "HEALALL", "SIGN_HEALALL", 23, 1 },
	{ "HEALONE", "SIGN_HEALONE", 23, 1 },
	{ "ARMOR", "SIGN_ARMOR", 23, 8 },
	{ "CLOAK", "SIGN_CLOAK", 23, 2 },
	{ "SHROUDX", "SIGN_SHROUDX", 23, 3 },
	{ "CHEMISLE", "SIGN_CHEMISLE", 23, 2 },
	{ "REVEAL", "SIGN_REVEAL", 26, 10 },
	{ "FIREPOWR", "SIGN_FIREPOWR", 25, 8 },
};

// One submission of the sign's model: some of its parts, with one share of dither, one cut and one strength of glow.
struct SignLayer {
	Mat34 Parts[MAX_PARTS];
	unsigned LeftOut = ~0u;			// Bit per part.
	float Shown = 1.0f;				// Below 1 it fades by the screen door.
	float Glow = 1.0f;				// Scale of the model's glow map.
	float Floor[4] = {};			// Cut away where dot(pixels right and down from the draw point, mesh height) + w is below 0.
	float Shadow = 1.0f;			// Strength of its shadow on the ground.
};


struct Key {
	float At;
	float Value;
};


// A smooth line through the keys that never overshoots one of them.
template<int N>
inline float Along(Key const (&keys)[N], float at)
{
	if (at <= keys[0].At) return(keys[0].Value);
	if (at >= keys[N - 1].At) return(keys[N - 1].Value);
	int i = 0;
	while (at >= keys[i + 1].At) ++i;
	auto const slope = [&](int k) { return((keys[k + 1].Value - keys[k].Value) / (keys[k + 1].At - keys[k].At)); };
	auto const tangent = [&](int k) {
		if (k <= 0 || k >= N - 1) return(slope(k <= 0 ? 0 : N - 2));
		float const a = slope(k - 1);
		float const b = slope(k);
		return((a * b <= 0.0f) ? 0.0f : 2.0f * a * b / (a + b));
	};
	float const w = keys[i + 1].At - keys[i].At;
	float const t = (at - keys[i].At) / w;
	float const u = 1.0f - t;
	return((1.0f + 2.0f * t) * u * u * keys[i].Value + t * u * u * w * tangent(i) + t * t * (3.0f - 2.0f * t) * keys[i + 1].Value - t * t * u * w * tangent(i + 1));
}


inline float Ramp(float from, float to, float at) { return(std::clamp((at - from) / (to - from), 0.0f, 1.0f)); }
inline Mat34 Scaled(float x, float y, float z) { Mat34 const r = { { x, 0, 0, 0,  0, y, 0, 0,  0, 0, z, 0 } }; return(r); }
inline Mat34 Scaled(float s) { return(Scaled(s, s, s)); }


// The sign's axes in the world: X right and Y up on the screen, Z towards the eye.
inline Mat34 Place_In_World(void)
{
	float const h = GpuMeshPose::INV_SQRT2;
	Mat34 const r = { {
		h, -0.5f * h, GpuMeshPose::SIN_60 * h, 0,
		h, 0.5f * h, -GpuMeshPose::SIN_60 * h, 0,
		0, GpuMeshPose::SIN_60, 0.5f, 0 } };
	return(r);
}


// Middle of the sign (pixels right and down from the draw point), lean (above 0: seen from above), turn (its right edge comes nearer), size.
inline Mat34 Stand(float right, float down, float lean, float turn, float size)
{
	Mat34 const spin = Multiply(Mat34::RotX(lean * DEG), Mat34::RotY(-turn * DEG));
	return(Multiply(Place_In_World(), Multiply(Mat34::Translation(right, -down, 0.0f), Multiply(spin, Scaled(size)))));
}


inline void Show(SignLayer & layer, int part, Mat34 const & pose)
{
	layer.Parts[part] = pose;
	layer.LeftOut &= ~(1u << part);
}


// Out of the ground and back into it: the sign grows as it rises, seen from below at first.
inline constexpr Key RISE_SIZE[] = { { -0.5f, 0.0f }, { 0, 0.51f }, { 1, 0.69f }, { 2, 0.87f }, { 3, 1.0f } };
inline constexpr Key RISE_DOWN[] = { { -0.5f, 8.2f }, { 0, 7.3f }, { 1, 5.6f }, { 2, 2.9f }, { 3, 0.0f } };
inline constexpr Key RISE_LEAN[] = { { -0.5f, -77.0f }, { 0, -64.0f }, { 1, -39.0f }, { 2, -13.0f }, { 3, 15.0f } };

inline constexpr float TURN = 22.5f;		// Degrees a picture: once round in 16 pictures, from the fourth on.


// Money, veteran star and the two crosses: once round. `swing`: how far the picture leans to the nearer edge, taken by a lens close by.
inline int Turning(float at, int pictures, float size, float right, float down, float swing, SignLayer * out)
{
	float const g = std::min(at, float(pictures - 1) - at);
	float const turn = TURN * std::clamp(at - 3.0f, 0.0f, 16.0f);
	float const grown = Along(RISE_SIZE, g);
	Show(out[0], 0, Stand(right + swing * std::sin(2.0f * turn * DEG), down * grown + Along(RISE_DOWN, g), Along(RISE_LEAN, g), turn, size * grown));
	return(1);
}


// A white ball; three plates of armour, each led by a half hoop, close round it from the right, then a hoop round the middle.
inline int Armor(float at, SignLayer * out)
{
	enum { BALL, PLATE, HOOP, BELT = PLATE + 6 };		// Plate and hoop of each of the three in turn.
	static constexpr Key SIZE[] = { { -0.5f, 0.0f }, { 0, 0.50f }, { 1, 0.645f }, { 2, 0.81f }, { 3, 1.0f }, { 19, 1.0f }, { 20, 0.80f }, { 21, 0.63f }, { 22, 0.47f }, { 22.5f, 0.0f } };
	static constexpr Key DOWN[] = { { -0.5f, 7.8f }, { 0, 7.0f }, { 1, 5.0f }, { 2, 2.5f }, { 3, 0.0f }, { 19, 0.0f }, { 20, 3.0f }, { 21, 5.2f }, { 22, 7.5f }, { 22.5f, 8.2f } };
	static constexpr Key LEAN[] = { { 0, 14.0f }, { 19, 14.0f }, { 20, -10.0f }, { 21, -36.0f }, { 22, -62.0f }, { 22.5f, -75.0f } };
	Mat34 const all = Stand(0.0f, Along(DOWN, at), Along(LEAN, at), 0.0f, Along(SIZE, at));
	Show(out[0], BALL, all);
	for (int i = 0; i < 3; ++i) {
		float const middle = 9.0f + 5.0f * float(i);			// The picture in which its hoop passes the middle.
		if (at < middle - 6.0f) {
			continue;		// It begins behind the ball; the hoop swells out of it on its way to the front.
		}
		Mat34 const turned = Multiply(all, Mat34::RotY(24.0f * (middle - std::min(at, 19.0f)) * DEG));
		Show(out[0], PLATE + 2 * i, turned);
		Show(out[0], HOOP + 2 * i, Multiply(turned, Scaled(0.80f + 0.20f * Ramp(middle - 5.5f, middle - 0.5f, at))));
	}
	float const belt = Ramp(10.6f, 12.6f, at);
	if (belt > 0.0f) {
		Show(out[0], BELT, Multiply(all, Scaled(0.76f + 0.24f * belt)));
	}
	return(1);
}


// A steel ball; a cage of blue light rises round it, the ball fades inside, the cage goes from below.
inline int Cloak(float at, SignLayer * out)
{
	static constexpr Key SIZE[] = { { -0.5f, 0.0f }, { 0, 0.485f }, { 1, 0.64f }, { 2, 0.815f }, { 3, 1.0f } };
	static constexpr Key DOWN[] = { { -0.5f, 6.8f }, { 0, 6.0f }, { 1, 4.0f }, { 2, 1.5f }, { 3, -0.3f } };
	static constexpr Key RISES[] = { { 3.4f, 15.5f }, { 4, 11.5f }, { 5, 7.6f }, { 6, 3.3f }, { 7, -1.4f }, { 8, -6.0f }, { 9, -11.0f }, { 10, -14.0f }, { 10.6f, -17.0f } };
	static constexpr Key GOES[] = { { 16.4f, 16.0f }, { 17, 12.2f }, { 18, 9.0f }, { 19, 3.8f }, { 20, -3.2f }, { 21, -9.2f }, { 22, -12.4f }, { 22.5f, -16.0f } };
	int layers = 0;
	float const ball = 1.0f - Ramp(11.0f, 15.0f, at);
	if (ball > 0.0f) {
		SignLayer & l = out[layers++];
		Show(l, 0, Stand(-1.0f, Along(DOWN, at), Along(RISE_LEAN, std::min(at, 3.0f)), 24.0f * (at - 3.0f), Along(SIZE, at)));
		l.Shown = ball;
		l.Shadow = ball;
	}
	if (at > 3.4f) {
		SignLayer & l = out[layers++];
		Show(l, 1, Stand(-0.5f, -0.5f, 15.0f, 0.0f, 1.0f));
		l.Shadow = 0.0f;
		if (at < 13.0f) {
			l.Floor[1] = 1.0f;
			l.Floor[3] = -Along(RISES, at);
		} else {
			l.Floor[1] = -1.0f;
			l.Floor[3] = Along(GOES, at);
		}
	}
	return(layers);
}


// The Earth; darkness breaks out of it in patches until nothing else is left, then runs away from the top.
inline constexpr float DARK_CUT = 0.5f;		// Share of the mesh height in the cut: the wave of the dark disc's edge is its depth (model builder).
inline constexpr float DARK_NEAR = 22.0f;	// The disc stands before the ball.

inline int Darkness(float at, SignLayer * out)
{
	enum { GLOBE, PATCHES, DISC };
	static constexpr Key SIZE[] = { { -0.5f, 0.0f }, { 0, 0.485f }, { 1, 0.65f }, { 2, 0.83f }, { 3, 1.0f } };
	static constexpr Key DOWN[] = { { -0.5f, 6.8f }, { 0, 6.0f }, { 1, 4.0f }, { 2, 1.5f }, { 3, -0.4f } };
	static constexpr Key SPREAD[] = { { 8.3f, 0.985f }, { 14, 1.105f } };
	static constexpr Key GOES[] = { { 15.4f, -20.0f }, { 16, -14.6f }, { 17, -12.0f }, { 18, -7.6f }, { 19, -3.6f }, { 20, 0.4f }, { 21, 4.6f }, { 22, 9.0f }, { 22.5f, 16.0f } };
	int layers = 0;
	float const turn = 21.5f * (at - 3.0f);
	if (at < 15.0f) {
		SignLayer & l = out[layers++];
		float const size = Along(SIZE, at);
		Show(l, GLOBE, Stand(0.2f, Along(DOWN, at), Along(RISE_LEAN, std::min(at, 3.0f)), turn, size));
		if (at > 8.3f) {
			Show(l, PATCHES, Stand(0.0f, -0.4f, 15.0f, turn, Along(SPREAD, at)));
		}
	}
	float const disc = Ramp(13.0f, 14.0f, at);
	if (disc > 0.0f) {
		SignLayer & l = out[layers++];
		Show(l, DISC, Multiply(Stand(0.0f, -0.4f, 0.0f, 0.0f, 1.0f), Multiply(Mat34::Translation(0.0f, 0.0f, DARK_NEAR), Scaled(0.9f + 0.1f * disc, 0.9f + 0.1f * disc, 1.0f))));
		l.Shown = disc;
		// Height = depth / 2 - 0.866 down, so the cut runs where down x (1 - 0.866 cut) + cut / 2 x depth reaches the edge.
		l.Shadow = (at < 15.0f) ? 0.0f : 1.0f - Ramp(16.0f, 22.0f, at);	// The ball's own until it is gone.
		l.Floor[1] = 1.0f;
		l.Floor[2] = DARK_CUT;
		l.Floor[3] = -Along(GOES, at) * (1.0f - GpuMeshPose::SIN_60 * DARK_CUT) - 0.5f * DARK_CUT * DARK_NEAR;
	}
	return(layers);
}


// A missile that leans half over and turns as on a cone, out of a splash of green that runs dry.
inline int Missile(float at, SignLayer * out)
{
	static constexpr Key DRY[] = { { 2.5f, 8.2f }, { 3.0f, 0.0f }, { 4, 2.0f }, { 5, 4.0f }, { 6, 6.0f }, { 7, 8.2f } };
	float const g = std::min(at, 22.0f - at);
	float const turn = TURN * std::clamp(at - 3.0f, 0.0f, 16.0f);
	// The 1999 lens stood close by: the middle of the missile wanders with the turn.
	float const right = (1.45f + 0.4f * std::cos(turn * DEG) + 1.2f * std::sin(2.0f * turn * DEG)) * Along(RISE_SIZE, g);
	float const down = -2.9f - 2.4f * std::sin(turn * DEG) + 1.2f * Along(RISE_DOWN, g);
	Show(out[0], 0, Multiply(Stand(right, down, Along(RISE_LEAN, g) * ((g > 2.0f) ? 0.65f : 1.0f), turn, 0.95f * Along(RISE_SIZE, g)), Mat34::RotZ(-45.0f * DEG)));
	if (at <= 2.5f || at >= 7.0f) {
		return(1);
	}
	SignLayer & l = out[1];
	l.Glow = 0.0f;	// Green drops, lit by the hour as in the picture.
	Show(l, 1, Stand(0.0f, 0.0f, 0.0f, 0.0f, 0.70f + 0.30f * Ramp(2.4f, 3.0f, at)));
	// 0.866 down + height = depth / 2: only what stands out farther than the level is left.
	l.Floor[1] = GpuMeshPose::SIN_60;
	l.Floor[2] = 1.0f;
	l.Floor[3] = -0.5f * (Along(DRY, at) - 12.0f);
	l.Shadow = 0.0f;
	return(2);
}


// A radar dish opens on its foot, turns to the front and back; what it catches runs down the ribs to the middle and up the mast, twice.
inline int Radar(float at, SignLayer * out)
{
	enum { FOOT, DISH, RIBS, MAST, SPARK, BEAM = SPARK + 5 };
	constexpr float RIM = 12.6f;	// Where the ribs leave the dish's edge and where they meet, along its axis.
	constexpr float HUB = 20.0f;
	float const g = std::min(at, 25.0f - at);
	static constexpr Key DISH_SIZE[] = { { 0.2f, 0.0f }, { 1, 0.62f }, { 2, 1.0f } };
	static constexpr Key TO_FRONT[] = { { 4, 42.0f }, { 11, 0.0f }, { 14, 0.0f }, { 21, 42.0f } };
	float const foot = Ramp(-0.5f, 0.0f, g);
	SignLayer & l = out[0];
	Mat34 const stand = Stand(2.2f, 14.3f, 15.0f, 0.0f, 1.0f);
	Show(l, FOOT, Multiply(stand, Scaled(0.6f + 0.4f * foot, foot, 0.6f + 0.4f * foot)));
	float const open = Along(DISH_SIZE, g);
	if (open <= 0.0f) {
		return(1);
	}
	// The dish's own Z is its axis, its Y points up the bowl; it stands on the top of the foot and sinks round it as it opens.
	Mat34 const dish = Multiply(stand, Multiply(Mat34::Translation(0.0f, 6.6f + 9.0f * (1.0f - open), 0.0f), Multiply(Mat34::RotY(-Along(TO_FRONT, at) * DEG), Multiply(Mat34::RotX(-45.0f * DEG), Scaled(open)))));
	Show(l, DISH, dish);
	float const ribs = Ramp(2.2f, 3.0f, g);
	if (ribs <= 0.0f) {
		return(1);
	}
	Show(l, RIBS, Multiply(dish, Scaled(ribs)));
	float const mast = Ramp(3.2f, 4.0f, g);
	if (mast > 0.0f) {
		Show(l, MAST, Multiply(dish, Multiply(Mat34::Translation(0.0f, 0.0f, HUB), Scaled(1.0f, 1.0f, mast))));
	}
	for (int run = 0; run < 2; ++run) {
		float const t = at - (run == 0 ? 5.0f : 14.0f);
		float const in = Ramp(-0.5f, 2.4f, t);
		if (in > 0.0f && in < 1.0f) {
			for (int i = 0; i < 5; ++i) {
				// Built pointing up the first rib, its outer end at 0; it is as long as the way leaves it.
				float const from = 11.8f - 9.0f * in;
				float const size = std::min(1.0f, std::min(in, 1.0f - in) * 6.0f);
				Show(l, SPARK + i, Multiply(dish, Multiply(Mat34::RotZ(72.0f * float(i) * DEG), Multiply(Multiply(Mat34::Translation(0.0f, from, RIM + 0.6f + (HUB - RIM) * (1.0f - from / 13.2f)), Mat34::RotX(-std::atan((HUB - RIM) / 13.2f))), Scaled(size)))));
			}
		}
		float const up = Ramp(2.2f, 4.6f, t);
		if (up > 0.0f && up < 1.0f) {
			float const length = 0.35f + 0.65f * std::min(1.0f, std::min(up, 1.0f - up) * 3.0f);
			Show(l, BEAM, Multiply(dish, Multiply(Mat34::Translation(0.0f, 0.0f, HUB + 2.0f + 13.0f * up), Scaled(1.0f, 1.0f, length))));
		}
	}
	return(1);
}


// Four gun barrels fan out from one end, one after the other; from the last to the first each turns white hot, fires and is gone.
inline int Firepower(float at, SignLayer * out)
{
	enum { BARREL, FLAME = BARREL + 4 };
	static constexpr Key GROW[] = { { -0.5f, 0.0f }, { 0, 0.52f }, { 1, 0.66f }, { 2, 0.83f }, { 3, 1.0f } };
	static constexpr Key FIRE[] = { { -0.5f, 0.0f }, { 0, 0.62f }, { 1, 1.0f }, { 2, 0.66f }, { 3, 0.45f }, { 4, 0.22f }, { 4.5f, 0.0f } };
	static constexpr Key HEAT[] = { { -1.2f, 0.0f }, { 0, 0.8f }, { 1, 1.0f }, { 2, 1.0f } };
	SignLayer & cold = out[0];
	SignLayer * hot = nullptr;
	SignLayer * fire = nullptr;
	int layers = 1;
	cold.Glow = 0.0f;
	for (int i = 0; i < 4; ++i) {
		float const shot = at - (14.0f + 2.0f * float(3 - i));
		Mat34 const lie = Multiply(Stand(-11.1f, 12.9f, 0.0f, 0.0f, 1.0f), Mat34::RotZ(30.0f * float(i) * DEG));
		float const size = Along(GROW, at - 3.0f * float(i));
		if (size > 0.0f && shot < 1.75f) {
			SignLayer * l = &cold;
			// Only one barrel is hot at a time: the next one takes the heat over when the last has gone.
			if (shot > -0.25f) {
				if (hot == nullptr) hot = &out[layers++];
				l = hot;
				l->Glow = 8.0f * Along(HEAT, shot);
				l->Shown = 1.0f - Ramp(1.35f, 1.75f, shot);
				l->Shadow = l->Shown;
			}
			Show(*l, BARREL + i, Multiply(lie, Scaled(size)));
		}
		float const flame = Along(FIRE, shot);
		if (flame > 0.0f && shot < 4.5f) {
			if (fire == nullptr) {
				fire = &out[layers++];
				fire->Shadow = 0.0f;
			}
			Show(*fire, FLAME + i, Multiply(lie, Multiply(Mat34::Translation(23.4f, 0.0f, 0.0f), Scaled(flame))));
		}
	}
	return(layers);
}


/*
 * The sign's submissions at a moment, in pictures from the first (-0.5 .. Pictures - 0.5); returns how many. The parts stand about the
 * animation's draw point.
 */
inline int Layers(SignType type, float at, SignLayer (&out)[MAX_LAYERS])
{
	if (type <= SIGN_NONE || type >= SIGN_COUNT) {
		return(0);
	}
	for (SignLayer & l : out) {
		l = SignLayer();
		for (Mat34 & m : l.Parts) m = Mat34::Identity();
	}
	at = std::clamp(at, -0.5f, float(SIGNS[type].Pictures) - 0.5f);
	int layers = 0;
	switch (type) {
		case SIGN_MONEY: layers = Turning(at, 23, 0.96f, 0.5f, 1.2f, 0.3f, out); break;
		case SIGN_VETERAN: layers = Turning(at, 23, 1.02f, -0.2f, 1.9f, 0.9f, out); break;
		case SIGN_HEALALL: layers = Turning(at, 23, 0.98f, 0.1f, 1.2f, 1.9f, out); break;
		case SIGN_HEALONE: layers = Turning(at, 23, 0.98f, 0.1f, 1.2f, 1.9f, out); break;
		case SIGN_ARMOR: layers = Armor(at, out); break;
		case SIGN_CLOAK: layers = Cloak(at, out); break;
		case SIGN_SHROUDX: layers = Darkness(at, out); break;
		case SIGN_CHEMISLE: layers = Missile(at, out); break;
		case SIGN_REVEAL: layers = Radar(at, out); break;
		case SIGN_FIREPOWR: layers = Firepower(at, out); break;
		default: break;
	}
	// Nothing that has shrunk to a point is sent.
	int kept = 0;
	for (int i = 0; i < layers; ++i) {
		SignLayer & l = out[i];
		for (int p = 0; p < MAX_PARTS; ++p) {
			float const * m = l.Parts[p].M;
			if (!(l.LeftOut & (1u << p)) && std::abs(m[0]) + std::abs(m[4]) + std::abs(m[8]) < GONE && std::abs(m[1]) + std::abs(m[5]) + std::abs(m[9]) < GONE) {
				l.LeftOut |= 1u << p;
			}
		}
		if (l.LeftOut != ~0u && l.Shown > 0.0f) {
			if (kept != i) out[kept] = l;
			++kept;
		}
	}
	return(kept);
}

}	// namespace SignCourse
