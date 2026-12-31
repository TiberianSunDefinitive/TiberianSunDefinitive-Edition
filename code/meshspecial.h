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
#include "walkfeet.h"

#include <algorithm>
#include <cmath>
#include <cstring>

/*
 * Pure kinematics for the articulated and special 3D vehicle models:
 *   - Repair Vehicle crane arm (tools/vehicle_3d/repair/repair.py)
 *   - Dropship tilting engines & pod doors (tools/vehicle_3d/dropship/pose.py)
 *   - Montauk hood & rear ramp (tools/vehicle_3d/montauk/pose.py)
 *   - Hunter-Seeker hover pendulum, fans, eye (tools/vehicle_3d/hunterseeker/pose.py)
 *   - Drop Pod falling & opening (tools/vehicle_3d/droppod/pose.py)
 *   - Core Defender rig, walk, fire & fold (tools/vehicle_3d/coredefender/{rig,walk,deploy}.py)
 * Presentation-only, no engine or bgfx types, unit-tested.
 */
namespace GpuMeshPose {

inline float Special_CosD(float deg) { return std::cos(deg * (PI_F / 180.0f)); }
inline float Special_SinD(float deg) { return std::sin(deg * (PI_F / 180.0f)); }
inline float Special_WrapD(float deg)
{
	float r = std::fmod(deg + 180.0f, 360.0f);
	if (r < 0.0f) {
		r += 360.0f;
	}
	return r - 180.0f;
}

inline Mat34 Special_Rot_Axis_Deg(float ax, float ay, float az, float deg)
{
	float const c = Special_CosD(deg);
	float const s = Special_SinD(deg);
	float const k = 1.0f - c;
	Mat34 r = { {
		c + ax * ax * k, ax * ay * k - az * s, ax * az * k + ay * s, 0.0f,
		ay * ax * k + az * s, c + ay * ay * k, ay * az * k - ax * s, 0.0f,
		az * ax * k - ay * s, az * ay * k + ax * s, c + az * az * k, 0.0f
	} };
	return r;
}

inline Mat34 Special_Scale3(Mat34 const & m, float k)
{
	Mat34 r = m;
	for (int i = 0; i < 3; ++i) {
		r.M[i * 4 + 0] *= k;
		r.M[i * 4 + 1] *= k;
		r.M[i * 4 + 2] *= k;
	}
	return r;
}

// ============================================================================
// Mobile Repair Vehicle crane arm (tools/vehicle_3d/repair/repair.py)
// ============================================================================
namespace RepairArm {

enum JointId : int
{
	J_LIFT = 0,
	J_TURN,
	J_BOOM,
	J_HEAD,
	J_ELBOW,
	J_FOREARM,
	J_RAM,
	J_ROLL,
	J_OPEN,
	J_OUT,
	J_COUNT
};

enum NodeId : int
{
	N_HULL = 0,
	N_TURNTABLE,
	N_HOSE,
	N_BOOM,
	N_HEAD,
	N_RAM,
	N_ELBOW,
	N_FOREARM,
	N_HAND,
	N_CLAW_U,
	N_CLAW_L,
	N_LAMP_BAR,
	N_LAMP,
	N_COUNT
};

inline constexpr char const * NODE_NAMES[N_COUNT] = {
	"hull", "turntable", "hose", "boom", "head", "ram", "elbow",
	"forearm", "hand", "claw_u", "claw_l", "lamp_bar", "lamp"
};

inline constexpr float FOOT[2] = { -9.0f, 14.5f };
inline constexpr float HEAD[2] = { -4.9f, 23.35f };
inline constexpr float ELBOW[2] = { 2.8f, 23.85f };
inline constexpr float PIN[2] = { 5.5f, 21.6f };
inline constexpr float HAND[2] = { 8.8f, 20.45f };
inline constexpr float SOCKET[2] = { -5.7f, 14.1f };
inline constexpr float KF = 1.5f;
inline constexpr float BAR[3] = { 0.21f, 1.23f, 0.55f };
inline constexpr float BAR_DIR[2] = { 0.9883f, 0.1527f };
inline constexpr float BALL_R = 0.54f;
inline constexpr float BAR_RUN = 1.45f;
inline constexpr float LAMP_RUN = 1.55f;
inline constexpr float LAMP_TOOL[2] = { 5.95f, 1.98f };
inline constexpr float CLAW_TOOL[2] = { 6.55f, -0.10f };
inline constexpr float RAM_MAX = 4.0f;
inline constexpr float LIFT = 1.2f;
inline constexpr float NEAR_REACH = 16.0f;
inline constexpr float POINT_Z = 14.5f;
inline constexpr float POINT_R = 29.5f;
inline constexpr float POINT_SLOPE = 0.25f;
inline constexpr float OVER_HULL[4] = { -14.6f, 18.6f, 12.6f, 15.0f };
inline constexpr float BESIDE = 9.0f;
inline constexpr float COVERS[2] = { 14.2f, 11.9f };
inline constexpr float BEAD[2] = { 0.35f, 0.8f };
inline constexpr float UP_CLEAR = 2.0f;
inline constexpr float FAR_KEYS[8][2] = {
	{ 4.0f, 23.0f }, { 6.0f, 25.0f }, { 8.0f, 26.9f }, { 10.0f, 28.1f },
	{ 12.0f, 29.0f }, { 14.0f, 29.8f }, { 16.0f, 30.3f }, { 20.0f, 30.5f }
};

inline constexpr float WINDOW[J_COUNT][2] = {
	{ 0.00f, 0.14f }, { 0.04f, 0.45f }, { 0.12f, 0.72f }, { 0.14f, 0.78f },
	{ 0.20f, 0.84f }, { 0.24f, 0.88f }, { 0.22f, 0.84f }, { 0.42f, 0.86f },
	{ 0.46f, 0.90f }, { 0.48f, 0.95f }
};

inline constexpr float SPEED[J_COUNT] = {
	6.5f, 220.0f, 150.0f, 185.0f, 185.0f, 215.0f, 15.0f, 300.0f, 300.0f, 5.2f
};

inline constexpr float CYCLE = 11.10f;
inline constexpr float PULL = 11.0f;

inline constexpr float WELDS[3][2] = { { 0.05f, 1.85f }, { 3.10f, 4.70f }, { 8.75f, 10.15f } };

struct ScriptKey
{
	float Time;
	float Out, Left;
	float Creep, Lifted, Claw, Roll, Open, LampOut;
};

inline constexpr float W0[2] = { -0.6f, 0.3f };
inline constexpr float W1[2] = { 0.9f, 3.5f };
inline constexpr float W2[2] = { 0.2f, -3.6f };
inline constexpr float GRIP[2] = { -1.4f, -1.2f };

// Starts lowered on W0 so the welding arc strikes immediately on arrival; claw grip runs mid-cycle at ~5.6 s.
inline constexpr ScriptKey KEYS[21] = {
	{  0.00f, W0[0],   W0[1],   0.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  1.90f, W0[0],   W0[1],   1.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  2.20f, W0[0],   W0[1],   1.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  2.75f, W1[0],   W1[1],   0.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  3.05f, W1[0],   W1[1],   0.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  4.75f, W1[0],   W1[1],   1.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  5.05f, W1[0],   W1[1],   1.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  5.65f, GRIP[0], GRIP[1], 0.0f, 1.3f, 1.0f,  0.0f, 46.0f, 0.0f },
	{  6.00f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f,  0.0f, 46.0f, 0.0f },
	{  6.30f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f,  0.0f, -4.0f, 0.0f },
	{  6.45f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f,  0.0f, -4.0f, 0.0f },
	{  7.10f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f, 90.0f, -4.0f, 0.0f },
	{  7.25f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f, 90.0f, -4.0f, 0.0f },
	{  7.55f, GRIP[0], GRIP[1], 0.0f, 0.0f, 1.0f, 90.0f, 46.0f, 0.0f },
	{  7.85f, GRIP[0], GRIP[1], 0.0f, 1.3f, 1.0f, 90.0f, 46.0f, 0.0f },
	{  8.40f, W2[0],   W2[1],   0.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{  8.70f, W2[0],   W2[1],   0.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{ 10.20f, W2[0],   W2[1],   1.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{ 10.45f, W2[0],   W2[1],   1.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{ 10.85f, W0[0],   W0[1],   0.0f, 1.0f, 0.0f, 90.0f, 56.0f, 1.0f },
	{ 11.10f, W0[0],   W0[1],   0.0f, 0.0f, 0.0f, 90.0f, 56.0f, 1.0f }
};

struct SurfaceGrid
{
	static constexpr int DIM = 24;
	bool Valid = false;
	float Lo[2] = {};
	float Hi[2] = {};
	float Z[DIM * DIM] = {};
};

struct ContactTarget
{
	float X = 25.0f;
	float Y = 0.0f;
	float Z = 10.0f;
	float ShortGap = 0.0f;
	bool Touching = false;
};

struct State
{
	float Joints[J_COUNT] = {};
	float Speed[J_COUNT] = {};
	float Work = 0.0f;
	float Time = 0.0f;
	float Bearing = 0.0f;
	float Reach = 34.0f;
	float Height = 10.0f;
	float TargetX = 25.0f;
	float TargetY = 0.0f;
	float TargetZ = 10.0f;
	float ShortGap = 0.0f;
	int PatientId = -1;
	bool Active = false;
	bool Approaching = false;
	bool Touching = false;
	bool HasTargetPoint = false;
};

struct Geometry
{
	float FLen, FX, FZ;
	float LBoom, LHead, LElbow;
	float ABoom, AHead, AElbow, AFore;
	float Pivots[N_COUNT][3];
	int Parents[N_COUNT];
	float Tip[3];

	static Geometry Build(void)
	{
		Geometry g = {};
		g.FLen = std::hypot(HAND[0] - PIN[0], HAND[1] - PIN[1]);
		g.FX = (HAND[0] - PIN[0]) / g.FLen;
		g.FZ = (HAND[1] - PIN[1]) / g.FLen;
		g.LBoom = std::hypot(HEAD[0] - FOOT[0], HEAD[1] - FOOT[1]);
		g.LHead = std::hypot(ELBOW[0] - HEAD[0], ELBOW[1] - HEAD[1]);
		g.LElbow = std::hypot(PIN[0] - ELBOW[0], PIN[1] - ELBOW[1]);
		auto const dir = [](float const a[2], float const b[2]) {
			return std::atan2(b[1] - a[1], b[0] - a[0]) * (180.0f / PI_F);
		};
		g.ABoom = dir(FOOT, HEAD);
		g.AHead = dir(HEAD, ELBOW);
		g.AElbow = dir(ELBOW, PIN);
		g.AFore = dir(PIN, HAND);
		auto const fore = [&g](float l, float h, float y, float out[3]) {
			out[0] = PIN[0] + g.FX * l - g.FZ * h;
			out[1] = y;
			out[2] = PIN[1] + g.FZ * l + g.FX * h;
		};
		float const wrist = 0.80f * g.FLen;
		float const cup = 0.86f * g.FLen;
		float const ball_l = 0.55f * g.FLen + 0.22f + 0.6f * BALL_R;
		int const parents[N_COUNT] = { -1, 0, 1, 1, 3, 4, 5, 6, 7, 8, 8, 7, 11 };
		std::copy(parents, parents + N_COUNT, g.Parents);
		auto set_xz = [&](int n, float x, float y, float z) { g.Pivots[n][0] = x; g.Pivots[n][1] = y; g.Pivots[n][2] = z; };
		set_xz(N_HULL, 0.0f, 0.0f, 0.0f);
		set_xz(N_TURNTABLE, FOOT[0], 0.0f, 14.2f);
		set_xz(N_HOSE, SOCKET[0], 0.0f, SOCKET[1]);
		set_xz(N_BOOM, FOOT[0], 0.0f, FOOT[1]);
		set_xz(N_HEAD, HEAD[0], 0.0f, HEAD[1]);
		set_xz(N_RAM, ELBOW[0], 0.0f, ELBOW[1]);
		set_xz(N_ELBOW, ELBOW[0], 0.0f, ELBOW[1]);
		set_xz(N_FOREARM, PIN[0], 0.0f, PIN[1]);
		fore(wrist, 0.0f, 0.0f, g.Pivots[N_HAND]);
		fore(cup + 0.40f * KF, 0.66f * KF, 0.0f, g.Pivots[N_CLAW_U]);
		fore(cup + 0.42f * KF, -0.56f * KF, 0.0f, g.Pivots[N_CLAW_L]);
		fore(BAR[0], BAR[1], BAR[2], g.Pivots[N_LAMP_BAR]);
		fore(ball_l, 1.52f, BAR[2], g.Pivots[N_LAMP]);
		g.Tip[0] = g.FX * BALL_R;
		g.Tip[1] = 0.0f;
		g.Tip[2] = g.FZ * BALL_R;
		return g;
	}
};

inline Geometry const & Geom(void)
{
	static Geometry const g = Geometry::Build();
	return g;
}

inline float Mix(float a, float b, float t) { return a + (b - a) * t; }

inline float Far_Reach(float height)
{
	if (height <= FAR_KEYS[0][0]) {
		return FAR_KEYS[0][1];
	}
	for (int i = 1; i < 8; ++i) {
		if (height < FAR_KEYS[i][0]) {
			float const a = FAR_KEYS[i - 1][0], u = FAR_KEYS[i - 1][1];
			float const b = FAR_KEYS[i][0], v = FAR_KEYS[i][1];
			return u + (v - u) * (height - a) / (b - a);
		}
	}
	return FAR_KEYS[7][1];
}

inline float Cycle_Seconds(float bearing)
{
	return 0.58f + std::fabs(Special_WrapD(bearing)) / 320.0f;
}

inline float Sample_Surface(SurfaceGrid const & grid, float lx, float ly, float radius = 0.0f)
{
	if (!grid.Valid) {
		return -1.0f;
	}
	float const dx = std::max(grid.Hi[0] - grid.Lo[0], 0.1f);
	float const dy = std::max(grid.Hi[1] - grid.Lo[1], 0.1f);
	if (lx + radius < grid.Lo[0] || lx - radius > grid.Hi[0] || ly + radius < grid.Lo[1] || ly - radius > grid.Hi[1]) {
		return -1.0f;
	}
	int const x0 = std::clamp(int(std::floor((lx - radius - grid.Lo[0]) / dx * float(SurfaceGrid::DIM))), 0, SurfaceGrid::DIM - 1);
	int const x1 = std::clamp(int(std::floor((lx + radius - grid.Lo[0]) / dx * float(SurfaceGrid::DIM))), 0, SurfaceGrid::DIM - 1);
	int const y0 = std::clamp(int(std::floor((ly - radius - grid.Lo[1]) / dy * float(SurfaceGrid::DIM))), 0, SurfaceGrid::DIM - 1);
	int const y1 = std::clamp(int(std::floor((ly + radius - grid.Lo[1]) / dy * float(SurfaceGrid::DIM))), 0, SurfaceGrid::DIM - 1);
	float best = -1.0f;
	for (int gy = y0; gy <= y1; ++gy) {
		for (int gx = x0; gx <= x1; ++gx) {
			best = std::max(best, grid.Z[gy * SurfaceGrid::DIM + gx]);
		}
	}
	return best;
}

inline bool Inside_Own_Hull(float rx, float ry)
{
	return rx > -13.5f && rx < 17.5f && std::fabs(ry) < 12.2f;
}

inline float Burns(float work, float time_sec)
{
	if (work < 1.0f) {
		return 0.0f;
	}
	float t = std::fmod(time_sec, CYCLE);
	if (t < 0.0f) {
		t += CYCLE;
	}
	float best = 0.0f;
	for (auto const & w : WELDS) {
		float const v = std::clamp(std::min(t - w[0], w[1] - t) / 0.1f, 0.0f, 1.0f);
		best = std::max(best, v);
	}
	return best;
}

inline void Script(float time_sec, float & out, float & left, float & lifted, float & claw, float & roll, float & opened, float & lamp_out)
{
	float t = std::fmod(time_sec, CYCLE);
	if (t < 0.0f) {
		t += CYCLE;
	}
	for (int i = 0; i < 20; ++i) {
		ScriptKey const & a = KEYS[i];
		ScriptKey const & b = KEYS[i + 1];
		if (t < b.Time) {
			float const s = Smooth_Step((t - a.Time) / (b.Time - a.Time));
			float const px = a.Out + BEAD[0] * a.Creep;
			float const py = a.Left + BEAD[1] * a.Creep;
			float const qx = b.Out + BEAD[0] * b.Creep;
			float const qy = b.Left + BEAD[1] * b.Creep;
			out = Mix(px, qx, s);
			left = Mix(py, qy, s);
			lifted = Mix(a.Lifted, b.Lifted, s);
			claw = Mix(a.Claw, b.Claw, s);
			roll = Mix(a.Roll, b.Roll, s);
			opened = Mix(a.Open, b.Open, s);
			lamp_out = Mix(a.LampOut, b.LampOut, s);
			return;
		}
	}
	ScriptKey const & last = KEYS[20];
	out = last.Out + BEAD[0] * last.Creep;
	left = last.Left + BEAD[1] * last.Creep;
	lifted = last.Lifted;
	claw = last.Claw;
	roll = last.Roll;
	opened = last.Open;
	lamp_out = last.LampOut;
}

inline void Solve_Plane(float r, float z, float const tool[2], float away, float & j_boom, float & j_head, float & j_elbow, float & j_forearm, float & j_ram)
{
	Geometry const & g = Geom();
	float const phi = Mix(-72.0f + 46.0f * Smooth_Step((r - 15.0f) / 15.5f), -22.0f, away);
	float const ram = RAM_MAX * Smooth_Step((r - 18.0f) / 9.0f);
	float const px = r - (tool[0] * Special_CosD(phi) - tool[1] * Special_SinD(phi));
	float const pz = z - FOOT[1] - LIFT - (tool[0] * Special_SinD(phi) + tool[1] * Special_CosD(phi));
	float const d = std::hypot(px, pz);
	float e = -40.0f;
	float boom = 0.0f, head = 0.0f, used = e;
	for (int iter = 0; iter < 8; ++iter) {
		float const ax = g.LHead + ram + g.LElbow * Special_CosD(e);
		float const az = g.LElbow * Special_SinD(e);
		float const l2 = std::hypot(ax, az);
		float const denom = std::max(2.0f * g.LBoom * d, 1.0e-6f);
		float const q = std::clamp((g.LBoom * g.LBoom + d * d - l2 * l2) / denom, -1.0f, 1.0f);
		boom = (std::atan2(pz, px) + std::acos(q)) * (180.0f / PI_F);
		head = (std::atan2(pz - g.LBoom * Special_SinD(boom), px - g.LBoom * Special_CosD(boom)) - std::atan2(az, ax)) * (180.0f / PI_F);
		used = e;
		e = 0.5f * (e + std::clamp(0.5f * (phi - head), -60.0f, -12.0f));
	}
	j_boom = boom - g.ABoom;
	j_head = (head - boom) - (g.AHead - g.ABoom);
	j_elbow = used - (g.AElbow - g.AHead);
	j_forearm = (phi - head - used) - (g.AFore - g.AElbow);
	j_ram = ram;
}

inline float Cover_Lack(float turn, float boom, float head, float elbow, float ram)
{
	Geometry const & g = Geom();
	float const len[3] = { g.LBoom, g.LHead + ram, g.LElbow };
	float const ang[3] = { g.ABoom + boom, g.AHead + boom + head, g.AElbow + boom + head + elbow };
	float const thick[3] = { 0.0f, 2.3f, 1.1f };
	float r = 0.0f, z = FOOT[1] + LIFT, most = 0.0f;
	for (int i = 0; i < 3; ++i) {
		r += len[i] * Special_CosD(ang[i]);
		z += len[i] * Special_SinD(ang[i]);
		if (thick[i] > 0.0f) {
			float const x = FOOT[0] + r * Special_CosD(turn);
			float const y = r * Special_SinD(turn);
			float const m = std::min({ x - OVER_HULL[0], OVER_HULL[1] - x, COVERS[0] - std::fabs(y) });
			most = std::max(most, (COVERS[1] + thick[i] - z) * Smooth_Step(m / 1.5f));
		}
	}
	return most;
}

inline void Solve_Contact_Joints(float work, float tx, float ty, float tz, float up, float claw, float roll, float opened, float lamp,
	float out_j[J_COUNT], float * out_short = nullptr)
{
	float const x = tx - FOOT[0];
	float const y = ty;
	float turn = std::atan2(y, x) * (180.0f / PI_F);
	float const r0 = std::hypot(x, y);
	turn += ((-BAR[2] * (1.0f - claw)) / std::max(r0, NEAR_REACH)) * (180.0f / PI_F);
	float const most = Far_Reach(tz);
	float const sh = std::max(r0 - most, 0.0f);
	if (out_short != nullptr) {
		*out_short = sh;
	}
	float const away = Smooth_Step((sh - 1.0f) / 7.0f);
	float const h = std::max(tz, POINT_Z) + 1.0f + 0.5f * up;
	float z = Mix(tz + UP_CLEAR * up, h, away);
	float const far_cap = std::min(Far_Reach(z), POINT_R + POINT_SLOPE * std::min(std::max(h - POINT_Z - 1.0f, 0.0f), 3.0f));
	float const k = std::max(Mix(std::min(r0, most), std::min(r0, far_cap), away), NEAR_REACH);
	float const px = FOOT[0] + k * Special_CosD(turn);
	float const py = k * Special_SinD(turn);
	float const over = std::min(
		Smooth_Step(std::min(px - OVER_HULL[0], OVER_HULL[1] - px) / 2.0f + 0.5f),
		Smooth_Step((BESIDE + (OVER_HULL[2] - std::fabs(py)) / std::max(std::fabs(Special_SinD(turn)), 0.15f)) / (BESIDE + 1.0f)));
	z = Mix(z, std::max(z, OVER_HULL[3]), over);

	claw *= (1.0f - away);
	roll = Mix(roll, 90.0f, away);
	opened = Mix(opened, 56.0f, away);
	lamp = Mix(lamp, 1.0f, away);
	float const tool[2] = { Mix(LAMP_TOOL[0], CLAW_TOOL[0], claw), Mix(LAMP_TOOL[1], CLAW_TOOL[1], claw) };
	float goal[J_COUNT] = {};
	goal[J_LIFT] = 1.0f;
	goal[J_TURN] = Special_WrapD(turn);
	Solve_Plane(k, z, tool, away, goal[J_BOOM], goal[J_HEAD], goal[J_ELBOW], goal[J_FOREARM], goal[J_RAM]);
	float const low = Cover_Lack(turn, goal[J_BOOM], goal[J_HEAD], goal[J_ELBOW], goal[J_RAM]);
	if (low > 0.0f) {
		Solve_Plane(k, z + low, tool, away, goal[J_BOOM], goal[J_HEAD], goal[J_ELBOW], goal[J_FOREARM], goal[J_RAM]);
	}
	goal[J_ROLL] = roll;
	goal[J_OPEN] = opened;
	goal[J_OUT] = lamp;
	for (int i = 0; i < J_COUNT; ++i) {
		out_j[i] = goal[i] * Smooth_Step((work - WINDOW[i][0]) / (WINDOW[i][1] - WINDOW[i][0]));
	}
}

// Resolves a real 3D armor contact spot on the patient (clamping weld/grip offsets onto solid metal
// and avoiding tall-walker roofs) and outputs the articulated joint goals.
inline ContactTarget Resolve_Surface_Contact(float pat_x, float pat_y, float pat_rel_yaw, float pat_dz,
	SurfaceGrid const * pat_surface, float fallback_radius, float fallback_height, float time_sec)
{
	float out_off, left, up, claw, roll, opened, lamp;
	Script(time_sec, out_off, left, up, claw, roll, opened, lamp);

	float ax = pat_x, ay = pat_y, az = std::clamp(fallback_height + pat_dz, 3.8f, 19.5f);
	bool const has_surface = (pat_surface != nullptr && pat_surface->Valid);
	float const cy = std::cos(pat_rel_yaw);
	float const sy = std::sin(pat_rel_yaw);

	if (has_surface) {
		float const dx = std::max(pat_surface->Hi[0] - pat_surface->Lo[0], 0.1f);
		float const dy = std::max(pat_surface->Hi[1] - pat_surface->Lo[1], 0.1f);
		float best_reach_d = 1.0e9f;
		float best_reach[3] = {};
		bool found_reach = false;
		float best_near_d = -1.0f;
		float best_near[3] = {};
		bool found_near = false;
		for (int gy = 0; gy < SurfaceGrid::DIM; ++gy) {
			float const ly = pat_surface->Lo[1] + (float(gy) + 0.5f) / float(SurfaceGrid::DIM) * dy;
			for (int gx = 0; gx < SurfaceGrid::DIM; ++gx) {
				float const z = pat_surface->Z[gy * SurfaceGrid::DIM + gx];
				if (z < 2.2f) {
					continue;
				}
				float const lx = pat_surface->Lo[0] + (float(gx) + 0.5f) / float(SurfaceGrid::DIM) * dx;
				float const rx = pat_x + cy * lx - sy * ly;
				float const ry = pat_y + sy * lx + cy * ly;
				if (Inside_Own_Hull(rx, ry)) {
					continue;
				}
				float const d = std::hypot(rx - FOOT[0], ry);
				if (d >= NEAR_REACH - 0.5f) {
					if (d < best_reach_d) {
						best_reach_d = d;
						best_reach[0] = rx; best_reach[1] = ry; best_reach[2] = z;
						found_reach = true;
					}
				} else if (d > best_near_d) {
					best_near_d = d;
					best_near[0] = rx; best_near[1] = ry; best_near[2] = z;
					found_near = true;
				}
			}
		}
		if (found_reach || found_near) {
			float const ex = found_reach ? best_reach[0] : best_near[0];
			float const ey = found_reach ? best_reach[1] : best_near[1];
			float const ez = found_reach ? best_reach[2] : best_near[2];
			float const d_min = found_reach ? best_reach_d : best_near_d;
			float const edge_z = ez + pat_dz;
			float const ix = pat_x - ex;
			float const iy = pat_y - ey;
			float const ilen = std::hypot(ix, iy);
			if (edge_z <= 19.5f && ilen > 0.5f) {
				float const max_r = Far_Reach(std::clamp(edge_z, 4.0f, 20.0f));
				float const spare = std::max(0.0f, max_r - d_min);
				float const inward = std::clamp(spare * 0.65f, 0.0f, 2.5f);
				ax = ex + (ix / ilen) * inward;
				ay = ey + (iy / ilen) * inward;
				az = std::clamp(edge_z + 0.35f, 3.8f, 19.5f);
			} else {
				ax = ex;
				ay = ey;
				az = std::clamp(edge_z, 12.0f, 18.0f);
			}
		}
	} else {
		float const vx = pat_x - FOOT[0];
		float const vy = pat_y;
		float const d_c = std::hypot(vx, vy);
		float const edge_d = std::max(d_c - fallback_radius, NEAR_REACH);
		float const max_r = Far_Reach(az);
		float const inward = std::clamp((max_r - edge_d) * 0.65f, 0.0f, 2.0f);
		float const use_d = std::min(d_c, edge_d + inward);
		float const inv = (d_c > 1.0e-4f) ? (1.0f / d_c) : 0.0f;
		ax = FOOT[0] + vx * inv * use_d;
		ay = vy * inv * use_d;
	}

	float const adx = ax - FOOT[0];
	float const ady = ay;
	float const adr = std::max(std::hypot(adx, ady), 1.0e-4f);
	float const ux = adx / adr;
	float const uy = ady / adr;

	float tx = ax;
	float ty = ay;
	float tz = az;
	if (has_surface) {
		float const anchor_max = Far_Reach(std::clamp(az, 4.0f, 20.0f));
		bool const anchor_in_reach = adr <= anchor_max + 0.5f;
		static constexpr float SCALES[4] = { 1.0f, 0.65f, 0.35f, 0.0f };
		for (float const sc : SCALES) {
			float const cx = ax + sc * (ux * out_off - uy * left);
			float const cy_pt = ay + sc * (uy * out_off + ux * left);
			if (sc > 0.0f && Inside_Own_Hull(cx, cy_pt)) {
				continue;
			}
			float const tlx = cy * (cx - pat_x) + sy * (cy_pt - pat_y);
			float const tly = -sy * (cx - pat_x) + cy * (cy_pt - pat_y);
			float const h_near = Sample_Surface(*pat_surface, tlx, tly, 1.5f);
			if (sc > 0.0f && h_near < 2.2f) {
				continue;
			}
			float const h_wide = Sample_Surface(*pat_surface, tlx, tly, 3.2f);
			float const raw_z = (h_near >= 2.2f) ? (std::max(h_near, h_wide - 2.0f) + pat_dz) : az;
			float const cand_z = (raw_z > 19.5f) ? 16.0f : std::clamp(raw_z + 0.35f, 3.8f, 19.5f);
			float const cand_r = std::hypot(cx - FOOT[0], cy_pt);
			if (sc > 0.0f && anchor_in_reach && cand_r > Far_Reach(cand_z) + 0.75f) {
				continue;
			}
			tx = cx;
			ty = cy_pt;
			tz = cand_z;
			break;
		}
	} else {
		tx = ax + ux * out_off - uy * left;
		ty = ay + uy * out_off + ux * left;
	}

	float const sh = std::max(std::hypot(tx - FOOT[0], ty) - Far_Reach(tz), 0.0f);
	return ContactTarget{ tx, ty, tz, sh, sh < 2.0f };
}

inline void Compute_Contact_Joints(float work, ContactTarget const & contact, float time_sec, float out_j[J_COUNT], float * out_short = nullptr)
{
	float out_off, left, up, claw, roll, opened, lamp;
	Script(time_sec, out_off, left, up, claw, roll, opened, lamp);
	Solve_Contact_Joints(work, contact.X, contact.Y, contact.Z, up, claw, roll, opened, lamp, out_j, out_short);
}

// Safe poised stance while rolling into the final cells beside a patient: post lifted and turntable
// slewed toward the target while the upper arm stays tucked clear of the deck.
inline void Compute_Ready_Joints(float pat_x, float pat_y, float out_j[J_COUNT])
{
	for (int i = 0; i < J_COUNT; ++i) {
		out_j[i] = 0.0f;
	}
	float const turn = std::atan2(pat_y, pat_x - FOOT[0]) * (180.0f / PI_F);
	out_j[J_LIFT] = 1.0f;
	out_j[J_TURN] = Special_WrapD(turn);
}

inline void Compute_Joints(float work, float bearing, float reach, float height, float time_sec, float out_j[J_COUNT])
{
	float out_off, left, up, claw, roll, opened, lamp;
	Script(time_sec, out_off, left, up, claw, roll, opened, lamp);
	float const x = reach * Special_CosD(bearing) - FOOT[0];
	float const y = reach * Special_SinD(bearing);
	float const r = std::max(std::hypot(x, y), 1.0e-4f);
	float const ux = x / r;
	float const uy = y / r;
	float const tx = FOOT[0] + ux * (r + out_off) - uy * left;
	float const ty = uy * (r + out_off) + ux * left;
	Solve_Contact_Joints(work, tx, ty, height, up, claw, roll, opened, lamp, out_j);
}

inline float Lowest(float const j[J_COUNT])
{
	return std::clamp(std::max(-j[J_BOOM] / 20.0f, -j[J_HEAD] / 30.0f), 0.0f, 1.0f);
}

inline bool Arrived(float const now[J_COUNT], float const goal[J_COUNT])
{
	if (std::fabs(Special_WrapD(goal[J_TURN] - now[J_TURN])) >= 5.0f) {
		return false;
	}
	for (int i = 0; i < J_COUNT; ++i) {
		if (i == J_TURN) {
			continue;
		}
		float const tol = (i == J_LIFT || i == J_RAM || i == J_OUT) ? 0.35f : 7.0f;
		if (std::fabs(goal[i] - now[i]) >= tol) {
			return false;
		}
	}
	return true;
}

inline void Follow_Step(float now[J_COUNT], float speed[J_COUNT], float const goal[J_COUNT], float dt)
{
	float const off = Special_WrapD(goal[J_TURN] - now[J_TURN]);
	float const high = Smooth_Step((std::fabs(off) - 18.0f) / 14.0f);
	float const low = Lowest(now);
	float next_j[J_COUNT];
	float next_v[J_COUNT];
	for (int n = 0; n < J_COUNT; ++n) {
		float miss = (n == J_TURN) ? off : (Mix(goal[n], 0.0f, high) - now[n]);
		if (n == J_TURN) {
			miss *= (1.0f - high * Smooth_Step((low - 0.25f) / 0.5f))
				* std::max(Smooth_Step((now[J_LIFT] - 0.6f) / 0.4f), 1.0f - Smooth_Step((std::fabs(off) - 2.0f) / 3.0f));
		} else if (n == J_LIFT) {
			miss = std::max({ goal[n], Smooth_Step((std::fabs(now[J_TURN]) - 1.0f) / 3.0f), Smooth_Step(low * 4.0f) }) - now[n];
		}
		float const want = std::clamp(miss * PULL, -SPEED[n], SPEED[n]);
		float const step = SPEED[n] * PULL * dt;
		next_v[n] = speed[n] + std::clamp(want - speed[n], -step, step);
		next_j[n] = now[n] + next_v[n] * dt;
		if (std::fabs(miss) < 1.0e-3f && std::fabs(next_v[n]) < 1.0e-2f) {
			next_j[n] = now[n] + miss;
			next_v[n] = 0.0f;
		}
	}
	next_j[J_TURN] = Special_WrapD(next_j[J_TURN]);
	std::copy(next_j, next_j + J_COUNT, now);
	std::copy(next_v, next_v + J_COUNT, speed);
}

inline void Follow(float now[J_COUNT], float speed[J_COUNT], float const goal[J_COUNT], float dt)
{
	if (!(dt > 0.0f)) {
		return;
	}
	float const clamped = std::min(dt, 0.2f);
	int const steps = std::clamp(int(std::ceil(clamped / 0.025f)), 1, 8);
	float const h = clamped / float(steps);
	for (int s = 0; s < steps; ++s) {
		Follow_Step(now, speed, goal, h);
	}
}

inline float Hose_Angle(float boom)
{
	Geometry const & g = Geom();
	float const sx = SOCKET[0] - FOOT[0];
	float const sz = SOCKET[1] - FOOT[1];
	auto const end_pt = [sx, sz](float b, float rho, float & ex, float & ez) {
		float const ux = Special_CosD(b), uz = Special_SinD(b);
		float const qx = sx - 0.6f * uz, qz = sz + 0.6f * ux;
		float const along = qx * ux + qz * uz;
		float const off = qz * ux - qx * uz;
		float const l = along + std::sqrt(std::max(rho * rho - off * off, 0.0f));
		ex = l * ux + 0.6f * uz - sx;
		ez = l * uz - 0.6f * ux - sz;
	};
	float const c0 = Special_CosD(g.ABoom), s0 = Special_SinD(g.ABoom);
	float const l0 = 0.36f * g.LBoom;
	float const x0 = l0 * c0 + 0.6f * s0 - sx;
	float const z0 = l0 * s0 - 0.6f * c0 - sz;
	float x1, z1;
	end_pt(g.ABoom + boom, std::hypot(x0, z0), x1, z1);
	return (std::atan2(z1, x1) - std::atan2(z0, x0)) * (180.0f / PI_F);
}

inline void Matrices(float const j[J_COUNT], Mat34 out[N_COUNT])
{
	Geometry const & g = Geom();
	float const ux = Special_CosD(g.AHead), uz = Special_SinD(g.AHead);
	float const bx = g.FX * BAR_DIR[0] - g.FZ * BAR_DIR[1];
	float const bz = g.FZ * BAR_DIR[0] + g.FX * BAR_DIR[1];
	float const o = j[J_OUT];

	Mat34 rot[N_COUNT];
	float shift[N_COUNT][3] = {};
	rot[N_HULL] = Mat34::Identity();
	rot[N_TURNTABLE] = Special_Rot_Axis_Deg(0.0f, 0.0f, 1.0f, j[J_TURN]);
	shift[N_TURNTABLE][2] = LIFT * j[J_LIFT];
	rot[N_HOSE] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, Hose_Angle(j[J_BOOM]));
	rot[N_BOOM] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, j[J_BOOM]);
	rot[N_HEAD] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, j[J_HEAD]);
	rot[N_RAM] = Mat34::Identity();
	shift[N_RAM][0] = ux * j[J_RAM];
	shift[N_RAM][2] = uz * j[J_RAM];
	rot[N_ELBOW] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, j[J_ELBOW]);
	rot[N_FOREARM] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, j[J_FOREARM]);
	rot[N_HAND] = Special_Rot_Axis_Deg(g.FX, 0.0f, g.FZ, j[J_ROLL]);
	rot[N_CLAW_U] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, j[J_OPEN]);
	rot[N_CLAW_L] = Special_Rot_Axis_Deg(0.0f, -1.0f, 0.0f, -j[J_OPEN]);
	rot[N_LAMP_BAR] = Mat34::Identity();
	shift[N_LAMP_BAR][0] = bx * BAR_RUN * o;
	shift[N_LAMP_BAR][2] = bz * BAR_RUN * o;
	rot[N_LAMP] = Mat34::Identity();
	shift[N_LAMP][0] = bx * LAMP_RUN * o;
	shift[N_LAMP][2] = bz * LAMP_RUN * o;

	for (int n = 0; n < N_COUNT; ++n) {
		int const p = g.Parents[n];
		float const qx = (p >= 0) ? g.Pivots[p][0] : 0.0f;
		float const qy = (p >= 0) ? g.Pivots[p][1] : 0.0f;
		float const qz = (p >= 0) ? g.Pivots[p][2] : 0.0f;
		Mat34 local = rot[n];
		local.M[3] = g.Pivots[n][0] - qx + shift[n][0];
		local.M[7] = g.Pivots[n][1] - qy + shift[n][1];
		local.M[11] = g.Pivots[n][2] - qz + shift[n][2];
		out[n] = (p >= 0) ? Multiply(out[p], local) : local;
	}
}

inline void Tip_Point(Mat34 const mats[N_COUNT], float out[3])
{
	Geometry const & g = Geom();
	mats[N_LAMP].Transform_Point(g.Tip[0], g.Tip[1], g.Tip[2], out[0], out[1], out[2]);
}

inline bool Matches_Model(int count, int const * parents)
{
	Geometry const & g = Geom();
	if (count != N_COUNT) {
		return false;
	}
	for (int n = 0; n < N_COUNT; ++n) {
		if (parents[n] != g.Parents[n]) {
			return false;
		}
	}
	return true;
}

}	// namespace RepairArm

// ============================================================================
// Dropship (tools/vehicle_3d/dropship/pose.py)
// ============================================================================
inline constexpr float DSHP_TILT = 0.5f * PI_F;
inline constexpr float DSHP_SLIDE = 4.85f;

inline float Dropship_Engine_Pitch(float land) { return -DSHP_TILT * Smooth_Step(land); }
inline float Dropship_Door_Lift(float door) { return DSHP_SLIDE * Smooth_Step(door); }


// Retract the Firehawk's gear toward its belly in hull space. False once it is stowed: the part is left out then.
inline bool Pose_Firehawk_Gear(int height_agl, Mat34 & gear)
{
	if (height_agl >= 180) {
		return false;
	}
	float const t = Smooth_Step(float(height_agl) / 180.0f);
	Mat34 local = Mat34::Translation(0.0f, 0.0f, 4.9f * t);
	local.M[0] = local.M[5] = local.M[10] = 1.0f - t;
	gear = Multiply(gear, local);
	return true;
}

// ============================================================================
// Montauk (tools/vehicle_3d/montauk/pose.py)
// ============================================================================
inline constexpr float MNTK_DOWN_DEG = 14.0f;
inline constexpr float MNTK_FALL_DEG = 121.0f;
inline constexpr float MNTK_OPEN_KEYS[4] = { 0.0f, 0.9f, 0.7f, 1.7f };

inline float Montauk_Mouth_Rad(float share) { return MNTK_DOWN_DEG * (1.0f - Smooth_Step(share)) * (PI_F / 180.0f); }
inline float Montauk_Ramp_Rad(float share) { return -MNTK_FALL_DEG * Smooth_Step(share) * (PI_F / 180.0f); }

// ============================================================================
// Hunter-Seeker (tools/vehicle_3d/hunterseeker/pose.py)
// ============================================================================
namespace HunterSeeker {

inline constexpr float K = 4.10f;
inline constexpr float HUB[3] = { -0.51f, 1.52f, 4.52f };
inline constexpr float TILT_DEG = 31.0f;
inline constexpr float COL[3] = { -0.20f, 0.0f, 4.02f };
inline constexpr float MAST[3] = { -3.22f, 0.0f, 5.72f };
inline constexpr float EYE[3] = { -1.66f, 0.0f, 5.72f };
inline constexpr float FOOT[3] = { 0.0f, 0.0f, 0.10f };
inline constexpr float LEAN_DEG = 13.0f;
inline constexpr float ROLL_DEG = 12.0f;
inline constexpr float SPIN_HOVER = 560.0f;
inline constexpr float SPIN_FULL = 900.0f;
inline constexpr float HOLD = 1.15f;
inline constexpr float TURN = 0.32f;
inline constexpr float LOOK[8][2] = {
	{ 0.0f, 0.0f }, { 28.0f, 0.0f }, { 28.0f, 8.0f }, { -6.0f, -4.0f },
	{ -34.0f, 2.0f }, { -20.0f, 10.0f }, { 0.0f, 3.0f }, { 14.0f, -6.0f }
};
inline constexpr float PULSE[8] = { 0.35f, 0.45f, 0.60f, 1.0f, 0.75f, 0.60f, 0.45f, 0.38f };
inline constexpr float LAMP_LOCAL[3] = { K * (-1.08f - EYE[0]), K * (0.0f - EYE[1]), K * (5.72f - EYE[2]) };

enum NodeId : int
{
	N_HULL = 0,
	N_FAN_L,
	N_FAN_R,
	N_ARM,
	N_EYE,
	N_BODY,
	N_FEELERS,
	N_COUNT
};

inline constexpr int PARENTS[N_COUNT] = { -1, 0, 0, 0, 3, 0, 5 };

inline void Look(float time_sec, float seed, float & yaw_deg, float & down_deg)
{
	float const s = time_sec / HOLD + seed * 8.0f;
	int const i = int(std::floor(s));
	float const f = Smooth_Step((s - float(i)) * HOLD / TURN);
	int const ia = ((i - 1) % 8 + 8) % 8;
	int const ib = (i % 8 + 8) % 8;
	yaw_deg = LOOK[ia][0] + (LOOK[ib][0] - LOOK[ia][0]) * f;
	down_deg = LOOK[ia][1] + (LOOK[ib][1] - LOOK[ia][1]) * f;
}

struct Sway
{
	float Speed = 0.0f;
	float Bank = 0.0f;
	float Twist = 0.0f;
	float Swing[2] = {};
	float Trail[2] = {};
	float V[2] = {};
	float W[2] = {};
	float Push = 0.0f;

	void Step(float dt, float speed, float turning_deg_s)
	{
		dt = std::clamp(dt, 0.0f, 0.1f);
		int const n = std::max(1, int(std::ceil(dt / 0.01f)));
		float const h = dt / float(n);
		constexpr float BODY_Q = 5.2f, BODY_D = 0.34f;
		constexpr float RODS_Q = 8.0f, RODS_D = 0.40f;
		constexpr float PUSH_K = 2.6f, SIDE_K = 0.040f, TWIST_K = 0.070f;
		constexpr float MOST = 10.0f, RODMOST = 16.0f, TWMOST = 18.0f;
		for (int step = 0; step < n; ++step) {
			Push += ((speed - Speed) / 0.22f - Push) * std::min(1.0f, h / 0.08f);
			Speed += Push * h;
			float const t = std::clamp(turning_deg_s, -270.0f, 270.0f);
			Bank += (std::clamp(t / 150.0f, -1.0f, 1.0f) * Speed - Bank) * std::min(1.0f, h / 0.16f);
			Twist += (std::clamp(-t * TWIST_K, -TWMOST, TWMOST) - Twist) * std::min(1.0f, h / 0.13f);
			float const goal[2] = { -PUSH_K * Push - 2.5f * Speed, -SIDE_K * t * Speed };
			for (int i = 0; i < 2; ++i) {
				V[i] += ((goal[i] - Swing[i]) * BODY_Q * BODY_Q - 2.0f * BODY_D * BODY_Q * V[i]) * h;
				Swing[i] = std::clamp(Swing[i] + V[i] * h, -MOST, MOST);
				float const drag = (i == 0) ? (1.4f * Speed) : 0.0f;
				W[i] += ((0.7f * (goal[i] - Swing[i]) - drag - 0.10f * V[i] - Trail[i]) * RODS_Q * RODS_Q - 2.0f * RODS_D * RODS_Q * W[i]) * h;
				Trail[i] = std::clamp(Trail[i] + W[i] * h, -RODMOST, RODMOST);
			}
		}
	}
};

inline void Pose(float time_sec, float speed, Sway const & sway, float seed, bool still, Mat34 out[N_COUNT])
{
	float const lean = LEAN_DEG * Smooth_Step(speed);
	float const roll = -ROLL_DEG * sway.Bank;
	Mat34 const H = Multiply(Special_Rot_Axis_Deg(1, 0, 0, roll), Special_Rot_Axis_Deg(0, 1, 0, lean));
	float const cx = K * COL[0], cy = K * COL[1], cz = K * COL[2];
	float rcx, rcy, rcz;
	H.Rotate_Vec(cx, cy, cz, rcx, rcy, rcz);

	float a = 0.0f, d = 0.0f, spin = 0.0f;
	if (!still) {
		Look(time_sec, seed, a, d);
		float const free_k = 1.0f - 0.85f * Smooth_Step(speed / 0.6f);
		a *= free_k;
		d = d * free_k + 5.0f * Smooth_Step(speed);
		float const rate = SPIN_HOVER + (SPIN_FULL - SPIN_HOVER) * Smooth_Step(speed);
		spin = std::fmod(time_sec * rate + 360.0f * seed, 360.0f);
		if (spin < 0.0f) {
			spin += 360.0f;
		}
	}
	float const st = Special_SinD(TILT_DEG), ct = Special_CosD(TILT_DEG);
	Mat34 R[N_COUNT];
	R[N_HULL] = H;
	R[N_FAN_L] = Special_Rot_Axis_Deg(0.0f, st, ct, spin);
	R[N_FAN_R] = Special_Rot_Axis_Deg(0.0f, -st, ct, -spin);
	R[N_ARM] = Special_Rot_Axis_Deg(0, 0, 1, 0.45f * a);
	R[N_EYE] = Multiply(Special_Rot_Axis_Deg(0, 0, 1, 0.55f * a), Special_Rot_Axis_Deg(0, 1, 0, d));
	R[N_BODY] = Multiply(
		Multiply(Special_Rot_Axis_Deg(1, 0, 0, -0.75f * roll), Special_Rot_Axis_Deg(0, 1, 0, -0.75f * lean)),
		Multiply(Special_Rot_Axis_Deg(1, 0, 0, sway.Swing[1]),
			Multiply(Special_Rot_Axis_Deg(0, 1, 0, -sway.Swing[0]), Special_Rot_Axis_Deg(0, 0, 1, sway.Twist))));
	R[N_FEELERS] = Multiply(Special_Rot_Axis_Deg(1, 0, 0, sway.Trail[1]), Special_Rot_Axis_Deg(0, 1, 0, -sway.Trail[0]));

	float const pivots[N_COUNT][3] = {
		{ cx - rcx, cy - rcy, cz - rcz },
		{ K * HUB[0], K * HUB[1], K * HUB[2] },
		{ K * HUB[0], -K * HUB[1], K * HUB[2] },
		{ K * MAST[0], K * MAST[1], K * MAST[2] },
		{ K * (EYE[0] - MAST[0]), K * (EYE[1] - MAST[1]), K * (EYE[2] - MAST[2]) },
		{ K * COL[0], K * COL[1], K * COL[2] },
		{ K * (FOOT[0] - COL[0]), K * (FOOT[1] - COL[1]), K * (FOOT[2] - COL[2]) }
	};

	for (int n = 0; n < N_COUNT; ++n) {
		Mat34 local = R[n];
		local.M[3] = pivots[n][0];
		local.M[7] = pivots[n][1];
		local.M[11] = pivots[n][2];
		out[n] = (PARENTS[n] >= 0) ? Multiply(out[PARENTS[n]], local) : local;
	}
}

}	// namespace HunterSeeker

// ============================================================================
// Drop Pod (tools/vehicle_3d/droppod/pose.py)
// ============================================================================
namespace DropPod {

enum NodeId : int
{
	N_HULL = 0,
	N_PETAL_1,
	N_PETAL_2,
	N_PETAL_3,
	N_PETAL_4,
	N_CANOPY,
	N_COUNT
};

inline constexpr float HINGE[N_COUNT][3] = {
	{ 0.0f, 0.0f, 0.0f },
	{ -0.14f, 0.0f, 3.74f },
	{ -0.14f, 4.95f, -0.22f },
	{ -0.14f, 0.0f, -3.52f },
	{ -0.14f, -4.95f, -0.22f },
	{ 0.63f, 0.0f, 1.54f }
};
inline constexpr float SHUT[4] = { 72.6f, 76.6f, 66.6f, 76.6f };
inline constexpr float CANOPY_DEG = 60.0f;
inline constexpr float FLY[4][2] = {
	{ -93.0f, 22.0f }, { 1.0f, 25.0f }, { 3.0f, 22.0f }, { -91.0f, 25.0f }
};
inline constexpr float NOSE_DOWN = 4.0f;
inline constexpr float HIGH = 4.4f;
inline constexpr float SLIDE = 2.5f;
inline constexpr float BACK = 5.0f;
inline constexpr float DROOP = 16.0f;
inline constexpr float OPEN_TIME = 0.60f;
inline constexpr float COOL_TIME = 3.2f;

inline float Slam(float t, float first = 0.30f, float bounce = 0.16f)
{
	if (t <= 0.0f) {
		return 0.0f;
	}
	if (t < first) {
		return std::pow(t / first, 1.6f);
	}
	float const a = (t - first) / (1.0f - first);
	if (a < 0.55f) {
		float const q = a / 0.55f;
		return 1.0f - bounce * 4.0f * q * (1.0f - q);
	}
	if (a < 1.0f) {
		float const q = (a - 0.55f) / 0.45f;
		return 1.0f - bounce * 0.28f * 4.0f * q * (1.0f - q);
	}
	return 1.0f;
}

inline void Build_World(Mat34 const & R, float tx, float ty, float tz, float spread, float lean, float droop, float canopy, Mat34 out[N_COUNT])
{
	float const f = 1.0f - spread;
	Mat34 turns[N_COUNT];
	turns[N_HULL] = Mat34::Identity();
	turns[N_PETAL_1] = Mat34::RotY((SHUT[0] * f - lean) * (PI_F / 180.0f));
	turns[N_PETAL_2] = Multiply(Mat34::RotX(-droop * (PI_F / 180.0f)), Mat34::RotZ(-SHUT[1] * f * (PI_F / 180.0f)));
	turns[N_PETAL_3] = Mat34::RotY(-SHUT[2] * f * (PI_F / 180.0f));
	turns[N_PETAL_4] = Multiply(Mat34::RotX(droop * (PI_F / 180.0f)), Mat34::RotZ(SHUT[3] * f * (PI_F / 180.0f)));
	turns[N_CANOPY] = Mat34::RotY(CANOPY_DEG * (1.0f - canopy) * (PI_F / 180.0f));

	out[N_HULL] = R;
	out[N_HULL].M[3] = tx;
	out[N_HULL].M[7] = ty;
	out[N_HULL].M[11] = tz;
	for (int k = 1; k < N_COUNT; ++k) {
		out[k] = Multiply(R, turns[k]);
		float hx, hy, hz;
		R.Rotate_Vec(HINGE[k][0], HINGE[k][1], HINGE[k][2], hx, hy, hz);
		out[k].M[3] = tx + hx;
		out[k].M[7] = ty + hy;
		out[k].M[11] = tz + hz;
	}
}

inline void Fall(int direction, float /*height*/, Mat34 out[N_COUNT])
{
	int const d = std::clamp(direction, 0, 3);
	Mat34 const R = Multiply(Mat34::RotZ(FLY[d][0] * (PI_F / 180.0f)), Mat34::RotY(FLY[d][1] * (PI_F / 180.0f)));
	Build_World(R, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, out);
}

inline void Open(float share, int direction, Mat34 out[N_COUNT])
{
	int const d = std::clamp(direction, 0, 3);
	float const y = FLY[d][0];
	float const p = FLY[d][1];
	float const a = Smooth_Step(share / 0.16f);
	float const s = Slam(share);
	float const c = Slam((share - 0.22f) / 0.78f, 0.55f, 0.07f);
	float const jolt = 1.3f * std::exp(-7.0f * share) * std::sin(share * 26.0f);
	Mat34 const R = Multiply(Mat34::RotZ(y * (PI_F / 180.0f)), Mat34::RotY((p + (NOSE_DOWN - p) * a + jolt) * (PI_F / 180.0f)));
	Build_World(R, SLIDE * a * Special_CosD(y), SLIDE * a * Special_SinD(y), HIGH * a, 1.0f, BACK * s, DROOP * s, c, out);
}

}	// namespace DropPod

// ============================================================================
// Core Defender (tools/vehicle_3d/coredefender/{rig,walk,deploy}.py)
// ============================================================================
namespace CoreDefender {

inline constexpr float PELVIS[3] = { 0.0f, 0.0f, 45.0f };
inline constexpr float WAIST[3] = { 1.5f, 0.0f, 52.2f };
inline constexpr float ROOT[3] = { -11.5f, 0.0f, 12.0f };
inline constexpr float SHOULDER[3] = { 3.5f, 14.5f, 21.5f };
inline constexpr float UPPER = 19.0f;
inline constexpr float HIP = 6.5f;
inline constexpr float THIGH = 18.8f;
inline constexpr float SHIN = 18.7f;
inline constexpr float ANKLE = 7.5f;
inline constexpr float MUZZLE_X = 33.2f;

inline constexpr float STRIDE = 55.4f;
inline constexpr float LAND = 0.10f;
inline constexpr float DOWN = 0.585f;
inline constexpr float REACH = 7.0f;
inline constexpr float SIDE = 6.5f;
inline constexpr float LIFT = 5.0f;
inline constexpr float HEEL = 23.0f * (PI_F / 180.0f);
inline constexpr float TOE = 12.0f * (PI_F / 180.0f);
inline constexpr float FRONT = 14.0f;
inline constexpr float BACK = -5.0f;

inline constexpr float SWAY[5] = { 0.0f, 3.6f, -1.7f, 0.0f, 0.0f };
inline constexpr float BOB[5] = { -3.2f, 0.0f, 0.0f, 1.2f, -0.4f };
inline constexpr float LEAN[5] = { 0.0f, 6.4f, 4.8f, 0.0f, 0.0f };
inline constexpr float TWIST[5] = { 0.0f, -2.8f, -1.4f, 0.0f, 0.0f };
inline constexpr float ARM[5] = { -32.0f, 10.5f, 18.0f, -6.5f, 0.3f };
inline constexpr float ARM_OUT[5] = { 26.8f, -9.5f, -7.2f, -1.7f, 8.5f };
inline constexpr float RISE[5] = { -37.8f, 19.0f, 16.8f, 8.0f, 5.5f };
inline constexpr float OPEN[5] = { 16.0f, 4.0f, 0.6f, 0.0f, 0.0f };

struct Stance
{
	float Pos[3];
	float Hull[3];
	float Torso[3];
	float Waist;
	float Blade[3];
	float ArmL[2], ForeL[3];
	float ArmR[2], ForeR[3];
	float FootL[3], StepL[2], KneeL;
	float FootR[3], StepR[2], KneeR;
	float Gun[5];		// size, x, y, z, tilt
	float ShellL[4];	// size, x, y, yaw
	float ShellR[4];
};

inline float Wave(float const k[5], float p)
{
	float const a = 2.0f * PI_F * p;
	return k[0] + k[1] * std::cos(a) + k[2] * std::sin(a) + k[3] * std::cos(2.0f * a) + k[4] * std::sin(2.0f * a);
}

inline Mat34 Turn_YPR(float yaw, float pitch, float roll)
{
	return Multiply(Mat34::RotZ(yaw), Multiply(Mat34::RotY(-pitch), Mat34::RotX(roll)));
}

inline void Vec_Unit(float v[3])
{
	float const n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	float const inv = (n > 0.0f) ? (1.0f / n) : 1.0f;
	v[0] *= inv;
	v[1] *= inv;
	v[2] *= inv;
}

inline Mat34 Bone_Frame(float const axis[3], float const front[3])
{
	float z[3] = { -axis[0], -axis[1], -axis[2] };
	Vec_Unit(z);
	float const k = front[0] * z[0] + front[1] * z[1] + front[2] * z[2];
	float x[3] = { front[0] - z[0] * k, front[1] - z[1] * k, front[2] - z[2] * k };
	Vec_Unit(x);
	float const y[3] = { z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0] };
	Mat34 r = { { x[0], y[0], z[0], 0.0f,  x[1], y[1], z[1], 0.0f,  x[2], y[2], z[2], 0.0f } };
	return r;
}

inline void Solve_Leg(float const hip[3], float const ankle[3], float const knee[3], float p[3], float q[3], Mat34 & A, Mat34 & B)
{
	float const d[3] = { ankle[0] - hip[0], ankle[1] - hip[1], ankle[2] - hip[2] };
	float const dlen = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	float const L = std::clamp(dlen, std::fabs(THIGH - SHIN) + 0.01f, (THIGH + SHIN) * 0.9995f);
	float e[3] = { d[0], d[1], d[2] };
	Vec_Unit(e);
	float const a = (THIGH * THIGH - SHIN * SHIN + L * L) / (2.0f * L);
	float const k = knee[0] * e[0] + knee[1] * e[1] + knee[2] * e[2];
	float f[3] = { knee[0] - e[0] * k, knee[1] - e[1] * k, knee[2] - e[2] * k };
	Vec_Unit(f);
	float const h = std::sqrt(std::max(0.0f, THIGH * THIGH - a * a));
	for (int i = 0; i < 3; ++i) {
		p[i] = hip[i] + e[i] * a + f[i] * h;
		q[i] = hip[i] + e[i] * L;
	}
	float const pa[3] = { p[0] - hip[0], p[1] - hip[1], p[2] - hip[2] };
	float const qp[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
	A = Bone_Frame(pa, f);
	B = Bone_Frame(qp, f);
}

// ground: how the ground under either foot turns its sole, where that is known.
inline void Place(Stance const & s, Mat34 out[CDN_COUNT], Mat34 const * ground = nullptr)
{
	Mat34 const H = Turn_YPR(s.Hull[0], s.Hull[1], s.Hull[2]);
	float rp[3];
	H.Rotate_Vec(PELVIS[0], PELVIS[1], PELVIS[2], rp[0], rp[1], rp[2]);
	float const hp[3] = { s.Pos[0] + PELVIS[0] - rp[0], s.Pos[1] + PELVIS[1] - rp[1], s.Pos[2] + PELVIS[2] - rp[2] };
	out[CDN_HULL] = H;
	out[CDN_HULL].M[3] = hp[0];
	out[CDN_HULL].M[7] = hp[1];
	out[CDN_HULL].M[11] = hp[2];

	auto const at_h = [&](float x, float y, float z, float o[3]) {
		out[CDN_HULL].Transform_Point(x, y, z, o[0], o[1], o[2]);
	};

	Mat34 const T = Multiply(H, Turn_YPR(s.Torso[0], s.Torso[1], s.Torso[2]));
	float tp[3];
	at_h(WAIST[0], 0.0f, WAIST[2] - s.Waist, tp);
	out[CDN_TORSO] = T;
	out[CDN_TORSO].M[3] = tp[0];
	out[CDN_TORSO].M[7] = tp[1];
	out[CDN_TORSO].M[11] = tp[2];

	out[CDN_BLADE] = Multiply(T, Mat34::RotY(-s.Blade[0]));
	float rb[3];
	T.Rotate_Vec(ROOT[0] + s.Blade[1], ROOT[1], ROOT[2] + s.Blade[2], rb[0], rb[1], rb[2]);
	out[CDN_BLADE].M[3] = tp[0] + rb[0];
	out[CDN_BLADE].M[7] = tp[1] + rb[1];
	out[CDN_BLADE].M[11] = tp[2] + rb[2];

	for (int side = 0; side < 2; ++side) {
		float const d = (side == 0) ? 1.0f : -1.0f;
		int const ui = (side == 0) ? CDN_UPPER_L : CDN_UPPER_R;
		int const fi = (side == 0) ? CDN_FORE_L : CDN_FORE_R;
		float const * const arm = (side == 0) ? s.ArmL : s.ArmR;
		float const * const fore = (side == 0) ? s.ForeL : s.ForeR;
		Mat34 const U = Multiply(T, Multiply(Mat34::RotX(d * arm[1]), Mat34::RotY(-arm[0])));
		float sh[3];
		T.Rotate_Vec(SHOULDER[0], d * SHOULDER[1], SHOULDER[2], sh[0], sh[1], sh[2]);
		sh[0] += tp[0]; sh[1] += tp[1]; sh[2] += tp[2];
		out[ui] = U;
		out[ui].M[3] = sh[0]; out[ui].M[7] = sh[1]; out[ui].M[11] = sh[2];

		Mat34 const Fm = Multiply(T, Multiply(Mat34::RotZ(d * fore[0]), Multiply(Mat34::RotY(-fore[1]), Mat34::RotX(-d * fore[2]))));
		float el[3];
		U.Rotate_Vec(0.0f, 0.0f, -UPPER, el[0], el[1], el[2]);
		out[fi] = Fm;
		out[fi].M[3] = sh[0] + el[0]; out[fi].M[7] = sh[1] + el[1]; out[fi].M[11] = sh[2] + el[2];
	}

	for (int side = 0; side < 2; ++side) {
		float const d = (side == 0) ? 1.0f : -1.0f;
		int const ti = (side == 0) ? CDN_THIGH_L : CDN_THIGH_R;
		float const * const foot = (side == 0) ? s.FootL : s.FootR;
		float const * const stp = (side == 0) ? s.StepL : s.StepR;
		float const kn = (side == 0) ? s.KneeL : s.KneeR;
		float hip[3];
		at_h(0.0f, d * HIP, PELVIS[2], hip);
		Mat34 const flat = Multiply(Mat34::RotZ(d * stp[0]), Mat34::RotY(-stp[1]));
		Mat34 const F = (ground != nullptr) ? Multiply(ground[side], flat) : flat;
		float af[3];
		F.Rotate_Vec(0.0f, 0.0f, ANKLE, af[0], af[1], af[2]);
		float const an[3] = { foot[0] + af[0], foot[1] + af[1], foot[2] + af[2] };
		float kdir[3];
		H.Rotate_Vec(std::cos(kn), d * std::sin(kn), 0.0f, kdir[0], kdir[1], kdir[2]);
		float p[3], q[3];
		Mat34 A, B;
		Solve_Leg(hip, an, kdir, p, q, A, B);
		out[ti] = A;
		out[ti].M[3] = hip[0]; out[ti].M[7] = hip[1]; out[ti].M[11] = hip[2];
		out[ti + 1] = B;
		out[ti + 1].M[3] = p[0]; out[ti + 1].M[7] = p[1]; out[ti + 1].M[11] = p[2];
		out[ti + 2] = F;
		out[ti + 2].M[3] = q[0]; out[ti + 2].M[7] = q[1]; out[ti + 2].M[11] = q[2];
	}

	out[CDN_GUN] = Special_Scale3(Mat34::RotX(-s.Gun[4]), s.Gun[0]);
	out[CDN_GUN].M[3] = s.Gun[1]; out[CDN_GUN].M[7] = s.Gun[2]; out[CDN_GUN].M[11] = s.Gun[3];
	out[CDN_SHELL_L] = Special_Scale3(Mat34::RotZ(s.ShellL[3]), s.ShellL[0]);
	out[CDN_SHELL_L].M[3] = s.ShellL[1]; out[CDN_SHELL_L].M[7] = s.ShellL[2]; out[CDN_SHELL_L].M[11] = 0.0f;
	out[CDN_SHELL_R] = Special_Scale3(Mat34::RotZ(s.ShellR[3]), s.ShellR[0]);
	out[CDN_SHELL_R].M[3] = s.ShellR[1]; out[CDN_SHELL_R].M[7] = s.ShellR[2]; out[CDN_SHELL_R].M[11] = 0.0f;
}

inline Stance Stand_Stance(void)
{
	constexpr float D = PI_F / 180.0f;
	Stance s = {};
	s.Pos[0] = 0.2f; s.Pos[1] = 0.1f; s.Pos[2] = -1.3f;
	s.Hull[0] = -3.0f * D; s.Hull[1] = -1.5f * D;
	s.Torso[0] = 8.8f * D; s.Torso[2] = 4.2f * D;
	s.FootL[0] = 1.0f; s.FootL[1] = 16.2f;
	s.StepL[0] = -6.5f * D;
	s.FootR[0] = 1.7f; s.FootR[1] = -17.5f;
	s.StepR[0] = -4.0f * D;
	s.KneeL = 0.35f; s.KneeR = 0.35f;
	s.ArmL[0] = -26.9f * D; s.ArmL[1] = 20.5f * D;
	s.ForeL[0] = 20.1f * D; s.ForeL[1] = -20.6f * D; s.ForeL[2] = 12.5f * D;
	s.ArmR[0] = -18.8f * D; s.ArmR[1] = 32.5f * D;
	s.ForeR[0] = 6.5f * D; s.ForeR[1] = -22.5f * D; s.ForeR[2] = 19.4f * D;
	return s;
}

inline void Set_Arms(Stance & s, float la, float lo, float lfo, float lfu, float lfr, float ra, float ro, float rfo, float rfu, float rfr)
{
	constexpr float D = PI_F / 180.0f;
	s.ArmL[0] = la * D; s.ArmL[1] = lo * D;
	s.ForeL[0] = lfo * D; s.ForeL[1] = lfu * D; s.ForeL[2] = lfr * D;
	s.ArmR[0] = ra * D; s.ArmR[1] = ro * D;
	s.ForeR[0] = rfo * D; s.ForeR[1] = rfu * D; s.ForeR[2] = rfr * D;
}

inline Stance Blend(Stance const & a, Stance const & b, float t)
{
	Stance o = {};
	auto const bl = [t](float u, float v) { return u + (v - u) * t; };
	for (int i = 0; i < 3; ++i) {
		o.Pos[i] = bl(a.Pos[i], b.Pos[i]);
		o.Hull[i] = bl(a.Hull[i], b.Hull[i]);
		o.Torso[i] = bl(a.Torso[i], b.Torso[i]);
		o.Blade[i] = bl(a.Blade[i], b.Blade[i]);
		o.ForeL[i] = bl(a.ForeL[i], b.ForeL[i]);
		o.ForeR[i] = bl(a.ForeR[i], b.ForeR[i]);
		o.FootL[i] = bl(a.FootL[i], b.FootL[i]);
		o.FootR[i] = bl(a.FootR[i], b.FootR[i]);
	}
	o.Waist = bl(a.Waist, b.Waist);
	for (int i = 0; i < 2; ++i) {
		o.ArmL[i] = bl(a.ArmL[i], b.ArmL[i]);
		o.ArmR[i] = bl(a.ArmR[i], b.ArmR[i]);
		o.StepL[i] = bl(a.StepL[i], b.StepL[i]);
		o.StepR[i] = bl(a.StepR[i], b.StepR[i]);
	}
	o.KneeL = bl(a.KneeL, b.KneeL);
	o.KneeR = bl(a.KneeR, b.KneeR);
	for (int i = 0; i < 5; ++i) o.Gun[i] = bl(a.Gun[i], b.Gun[i]);
	for (int i = 0; i < 4; ++i) {
		o.ShellL[i] = bl(a.ShellL[i], b.ShellL[i]);
		o.ShellR[i] = bl(a.ShellR[i], b.ShellR[i]);
	}
	return o;
}

inline void Step_Foot(float p, float & x, float & z, float & toe_up)
{
	p -= std::floor(p);
	if (p < DOWN) {
		float const sx = REACH - STRIDE * p;
		float const t = TOE * (1.0f - Smooth_Step(p / 0.07f));
		float const h = HEEL * Smooth_Step((p / DOWN - 0.62f) / 0.38f);
		if (t > 0.0f) {
			x = sx + BACK * (1.0f - std::cos(t));
			z = -BACK * std::sin(t);
			toe_up = t;
		} else {
			x = sx + FRONT * (1.0f - std::cos(h));
			z = FRONT * std::sin(h);
			toe_up = -h;
		}
		return;
	}
	float const s = (p - DOWN) / (1.0f - DOWN);
	float const x0 = REACH - STRIDE * DOWN + FRONT * (1.0f - std::cos(HEEL));
	float const z0 = FRONT * std::sin(HEEL);
	float const t0 = -HEEL;
	float const x1 = REACH + BACK * (1.0f - std::cos(TOE));
	float const z1 = -BACK * std::sin(TOE);
	float const t1 = TOE;
	float const v = -STRIDE * (1.0f - DOWN);
	float const a = s * s * (3.0f - 2.0f * s);
	float const b = s * (1.0f - s);
	x = x0 + (x1 - x0) * a + v * b * (1.0f - s) - v * b * s;
	z = z0 + (z1 - z0) * a + (LIFT - 0.5f * (z0 + z1)) * 16.0f * b * b;
	toe_up = t0 + (t1 - t0) * Smooth_Step(s * 1.25f);
}

// How far the foot's origin goes ahead and up as it rolls over its heel (toe up) or its toe.
inline void Roll_Foot(float toe_up, float & ahead, float & up)
{
	float const edge = (toe_up > 0.0f) ? BACK : FRONT;
	ahead = edge * (1.0f - std::cos(toe_up));
	up = -edge * std::sin(toe_up);
}

// Its walk for walkfeet.h: the height over that roll and the toe's pitch at a foot's phase.
inline constexpr float CLEAR = 3.2f;				// The highest of it.

inline void Foot_Path(WalkGear const &, float q, float (&out)[4])
{
	float x, z, toe_up, ahead, up;
	Step_Foot(std::clamp(q, 0.0f, 0.99999f), x, z, toe_up);
	Roll_Foot(toe_up, ahead, up);
	out[0] = std::clamp((z - up) / CLEAR, 0.0f, 1.0f);
	out[1] = 0.0f;
	out[2] = toe_up;
	out[3] = 0.0f;
}

inline WalkGear Walk_Gear(void)
{
	constexpr double D = double(PI_F) / 180.0;
	WalkGear gear;
	double const rest[2][3] = { { 1.0, 16.2, -6.5 * D }, { 1.7, -17.5, 4.0 * D } };		// Stand_Stance's.
	for (int side = 0; side < 2; ++side) {
		for (int k = 0; k < 3; ++k) gear.Rest[side][k] = rest[side][k];
		gear.Stand[side][0] = double(REACH) - 0.5 * double(DOWN) * double(STRIDE);
		gear.Stand[side][1] = (side == 0) ? double(SIDE) : -double(SIDE);
		gear.Stand[side][2] = ((side == 0) ? 8.0 : -8.0) * D;
	}
	gear.Duty = double(DOWN);
	gear.Stride = double(STRIDE);
	gear.Radius = 26.0;		// Of its own size: on a smaller circle it would stand on one foot through a third of a turn.
	gear.Lift = gear.TurnLift = double(CLEAR);
	gear.TurnBody = 0.35;		// Its shoulders sway by a tenth of its height: at the pace of a turn that would shake it.
	gear.PhaseMs = 90.0;
	gear.Path = Foot_Path;
	return gear;
}

inline Stance Walking_Stance(float phase)
{
	constexpr float D = PI_F / 180.0f;
	Stance s = {};
	s.Pos[1] = Wave(SWAY, phase);
	s.Pos[2] = Wave(BOB, phase);
	s.Hull[0] = 1.5f * std::sin(2.0f * PI_F * phase) * D;
	s.Hull[1] = 1.7f * D;
	s.Torso[0] = Wave(TWIST, phase) * D;
	s.Torso[1] = 3.0f * D;
	s.Torso[2] = Wave(LEAN, phase) * D;
	s.KneeL = 0.26f;
	s.KneeR = 0.26f;
	for (int side = 0; side < 2; ++side) {
		float const d = (side == 0) ? 1.0f : -1.0f;
		float const a = phase + 0.5f * float(side);
		float x, z, t;
		Step_Foot(a - LAND - 0.5f, x, z, t);
		float const u = Wave(RISE, a);
		float * arm = (side == 0) ? s.ArmL : s.ArmR;
		float * fore = (side == 0) ? s.ForeL : s.ForeR;
		float * foot = (side == 0) ? s.FootL : s.FootR;
		float * stp = (side == 0) ? s.StepL : s.StepR;
		arm[0] = Wave(ARM, a) * D;
		arm[1] = Wave(ARM_OUT, a) * D;
		fore[0] = Wave(OPEN, a) * D;
		fore[1] = u * D;
		fore[2] = (15.0f + 55.0f * Smooth_Step((-15.0f - u) / 50.0f)) * D;
		foot[0] = x;
		foot[1] = d * SIDE;
		foot[2] = z;
		stp[0] = 8.0f * D;
		stp[1] = t;
	}
	return s;
}

inline Stance Fire_Stance(float tick)
{
	constexpr float D = PI_F / 180.0f;
	Stance const st = Stand_Stance();
	static constexpr float KEY_T[8] = { 23.6f, 21.5f, 17.5f, 14.0f, 2.0f, -1.0f, -5.0f, -9.0f };
	auto const pose_k = [&st](int idx) {
		Stance p = st;
		switch (idx) {
			case 1: Set_Arms(p, 21, 42, 23, -6, 42, 25, 32, 18, 0, 27); break;
			case 2: Set_Arms(p, 10, 34, -42, 60, 45, 10, 36, -18, 60, 30); break;
			case 3:
			case 4: Set_Arms(p, 61, 55, 2, 4, 41, 68, 44, 2, 10, 30); break;
			case 5: Set_Arms(p, 5, 30, 19, 12, -10, 22, 25, 17, 15, -5); break;
			case 6: Set_Arms(p, -6, 30, 16, 2, 5, 2, 28, 12, 0, 10); break;
			default: break;
		}
		return p;
	};
	if (tick >= KEY_T[0] || tick <= KEY_T[7]) {
		return st;
	}
	int i = 0;
	while (i < 6 && tick < KEY_T[i + 1]) {
		++i;
	}
	Stance r = Blend(pose_k(i), pose_k(i + 1), Smooth_Step((KEY_T[i] - tick) / (KEY_T[i] - KEY_T[i + 1])));
	float const back = 7.0f * D * std::max(0.0f, 1.0f - std::fabs(tick - 17.5f) / 4.0f);
	r.Torso[0] += 1.0f * D;
	r.Torso[1] += Smooth_Step(back / (7.0f * D)) * 7.0f * D;
	for (int side = 0; side < 2; ++side) {
		float const t = (side == 0) ? 3.0f : 8.0f;
		float const k = (tick > t) ? 0.0f : std::max(0.0f, 1.0f - (t - tick) / 4.0f);
		float const k2 = k * k;
		if (k2 > 0.0f) {
			float * arm = (side == 0) ? r.ArmL : r.ArmR;
			float * fore = (side == 0) ? r.ForeL : r.ForeR;
			arm[0] -= 24.0f * D * k2;
			fore[1] += 7.0f * D * k2;
		}
	}
	return r;
}

inline Stance Walk_Or_Fire_Stance(float phase, float moving, bool firing, float tick)
{
	Stance const st = firing ? Fire_Stance(tick) : Stand_Stance();		// It fires as its legs still come to rest, and walks on from there.
	return (moving <= 0.0f) ? st : Blend(st, Walking_Stance(phase), Smooth_Step(moving));
}

inline constexpr float FOLD_T[9] = { 0, 2, 4, 6, 8, 11, 14, 17, 23 };
inline constexpr float FOLD_V[9][23] = {
	{  0.2f,  0.1f,  -1.3f,  -1.5f,  8.8f,   0.0f,  4.2f,  0.0f,  0.0f, 0.0f, 0.0f, -26.9f, 20.5f,  20.1f, -20.6f, -18.8f, 32.5f,   6.5f, -22.5f,  1.0f, 16.2f,  1.7f, -17.5f },
	{  0.7f,  0.8f,  -3.8f, -15.3f,  8.8f,  -8.2f,  2.0f,  0.0f,  2.5f, 0.0f, 0.0f, -14.4f, 30.5f,  20.6f, -15.6f, -17.6f, 32.5f,   9.5f, -15.0f,  3.5f, 17.0f,  1.1f, -17.0f },
	{ -0.6f,  0.8f,  -7.8f, -25.8f,  8.8f, -16.2f,  0.0f,  0.0f,  5.6f, 0.0f, 0.0f, -14.4f, 25.5f,  25.6f,  -0.6f, -22.6f, 32.5f,   9.5f, -12.5f,  5.0f, 15.0f,  0.5f, -15.5f },
	{ -1.8f,  0.8f, -13.8f, -31.0f,  9.0f, -20.4f, -5.0f,  0.0f, 11.9f, 0.0f, 0.0f, -18.0f, 16.0f,   0.1f, -61.8f, -38.0f, 20.0f,  19.5f, -32.5f,  5.0f, 11.5f, -1.5f, -12.5f },
	{ -4.5f, -0.5f, -21.0f, -42.0f,  7.0f, -16.0f, -5.0f,  3.0f, 29.5f, 2.0f, 6.0f, -22.0f, 18.0f,  -9.5f, -64.3f, -34.0f, 18.0f,  -9.1f, -63.0f,  2.5f,  7.5f, -2.5f,  -9.5f },
	{ -3.5f, -0.5f, -20.0f, -62.0f,  8.0f, -20.0f, -3.0f,  7.0f, 42.0f, 2.0f, 4.5f, -18.0f, 20.0f, -23.0f, -52.2f, -30.0f, 20.0f, -12.9f, -56.3f, -5.5f,  6.5f, -7.5f,  -9.5f },
	{ -0.5f, -0.5f, -17.5f, -74.0f, 10.0f, -30.0f,  0.0f, 10.0f, 49.5f, 2.0f, 4.0f, -15.0f, 18.0f, -24.2f, -35.8f, -28.0f, 18.0f,  -6.4f, -39.0f, -9.5f,  6.5f, -9.5f,  -9.5f },
	{  2.0f, -0.5f, -15.0f, -76.0f, 10.0f, -34.0f,  0.0f, 10.0f, 35.0f, 2.0f, 4.0f, -12.0f, 15.0f, -23.2f, -28.6f, -24.0f, 15.0f,  -4.1f, -33.3f, -9.5f,  6.5f, -9.5f,  -9.5f },
	{  3.5f, -0.5f, -14.5f, -76.0f, 10.0f, -35.0f,  0.0f, 10.0f, 30.0f, 1.0f, 3.0f,  -8.0f, 14.0f, -22.3f, -25.5f, -20.0f, 14.0f,  -3.6f, -33.6f, -9.5f,  6.5f, -9.5f,  -9.5f }
};

inline float Fold_Soft(int n, float t)
{
	int i = 0;
	while (i < 7 && t > FOLD_T[i + 1]) {
		++i;
	}
	auto const slope = [n](int j) {
		return (FOLD_V[j + 1][n] - FOLD_V[j][n]) / (FOLD_T[j + 1] - FOLD_T[j]);
	};
	auto const tang = [&slope](int j) {
		if (j == 0 || j == 8) {
			return 0.0f;
		}
		float const a = slope(j - 1);
		float const b = slope(j);
		return (a * b <= 0.0f) ? 0.0f : (2.0f * a * b / (a + b));
	};
	float const h = FOLD_T[i + 1] - FOLD_T[i];
	float const u = std::clamp((t - FOLD_T[i]) / h, 0.0f, 1.0f);
	float const p = FOLD_V[i][n], q = FOLD_V[i + 1][n];
	return p + (q - p) * u * u * (3.0f - 2.0f * u) + h * u * (1.0f - u) * (tang(i) * (1.0f - u) - tang(i + 1) * u);
}

template<size_t N>
inline float Fold_Line(float const (&k)[N][2], float t)
{
	if (t <= k[0][0]) return k[0][1];
	for (size_t i = 1; i < N; ++i) {
		if (t <= k[i][0]) {
			return k[i - 1][1] + (k[i][1] - k[i - 1][1]) * (t - k[i - 1][0]) / (k[i][0] - k[i - 1][0]);
		}
	}
	return k[N - 1][1];
}

template<size_t N>
inline float Fold_Line4(float const (&k)[N][4], float t, int col)
{
	if (t <= k[0][0]) return k[0][col];
	for (size_t i = 1; i < N; ++i) {
		if (t <= k[i][0]) {
			return k[i - 1][col] + (k[i][col] - k[i - 1][col]) * (t - k[i - 1][0]) / (k[i][0] - k[i - 1][0]);
		}
	}
	return k[N - 1][col];
}

inline Stance Fold_Stance(float share)
{
	constexpr float D = PI_F / 180.0f;
	Stance s = Stand_Stance();
	float const t = std::clamp(share, 0.0f, 1.0f) * 23.0f;
	if (t <= 0.0f) {
		return s;
	}
	float v[23];
	for (int n = 0; n < 23; ++n) {
		v[n] = Fold_Soft(n, t);
	}
	s.Pos[0] = v[0]; s.Pos[1] = v[1]; s.Pos[2] = v[2];
	s.Hull[0] = -3.0f * D; s.Hull[1] = v[3] * D; s.Hull[2] = 0.0f;
	s.Torso[0] = v[4] * D; s.Torso[1] = v[5] * D; s.Torso[2] = v[6] * D;
	s.Waist = v[7];
	s.Blade[0] = v[8] * D; s.Blade[1] = v[9]; s.Blade[2] = v[10];
	s.ArmL[0] = v[11] * D; s.ArmL[1] = v[12] * D;
	s.ForeL[0] = v[13] * D; s.ForeL[1] = v[14] * D;
	s.ArmR[0] = v[15] * D; s.ArmR[1] = v[16] * D;
	s.ForeR[0] = v[17] * D; s.ForeR[1] = v[18] * D;
	s.FootL[0] = v[19]; s.FootL[1] = v[20]; s.FootL[2] = 0.0f;
	s.FootR[0] = v[21]; s.FootR[1] = v[22]; s.FootR[2] = 0.0f;

	static constexpr float GUN_UP[5][2] = { { 10, 0.0f }, { 11, 0.58f }, { 12, 0.77f }, { 13, 0.92f }, { 14, 1.0f } };
	static constexpr float GUN_DOWN[7][2] = { { 14, 0 }, { 15, 12 }, { 16, 21 }, { 17, 32 }, { 18, 45 }, { 19, 56 }, { 23, 58 } };
	static constexpr float SHELL_L[7][4] = {
		{ 13, 0.0f, 6.0f, 5.5f }, { 14, 0.5f, 9.1f, 7.7f }, { 15, 0.6f, 13.7f, 11.6f },
		{ 16, 0.72f, 21.1f, 18.3f }, { 17, 0.82f, 27.1f, 23.6f }, { 18, 0.92f, 33.9f, 28.2f },
		{ 19, 1.0f, 38.8f, 31.7f }
	};
	static constexpr float SHELL_R[11][4] = {
		{ 13, 0.0f, 8.0f, -9.5f }, { 14, 0.22f, 10.5f, -10.7f }, { 15, 0.3f, 12.6f, -12.8f },
		{ 16, 0.4f, 15.8f, -13.2f }, { 17, 0.5f, 20.8f, -13.9f }, { 18, 0.62f, 26.8f, -14.2f },
		{ 19, 0.72f, 31.4f, -14.6f }, { 20, 0.82f, 36.7f, -14.2f }, { 21, 0.9f, 39.5f, -14.2f },
		{ 22, 0.95f, 42.3f, -14.2f }, { 23, 1.0f, 44.8f, -13.9f }
	};
	s.Gun[0] = Fold_Line(GUN_UP, t);
	s.Gun[1] = -3.0f; s.Gun[2] = 4.0f; s.Gun[3] = 8.0f;
	s.Gun[4] = Fold_Line(GUN_DOWN, t) * D;
	s.ShellL[0] = Fold_Line4(SHELL_L, t, 1);
	s.ShellL[1] = Fold_Line4(SHELL_L, t, 2);
	s.ShellL[2] = Fold_Line4(SHELL_L, t, 3);
	s.ShellL[3] = 39.0f * D;
	s.ShellR[0] = Fold_Line4(SHELL_R, t, 1);
	s.ShellR[1] = Fold_Line4(SHELL_R, t, 2);
	s.ShellR[2] = Fold_Line4(SHELL_R, t, 3);
	s.ShellR[3] = -2.0f * D;
	return s;
}

// Brings the hull down as far as the longer of its two legs needs to stand on its foot; a raised one (lift) counts as if it stood, or the hull would jump up as it leaves.
inline void Lower_Hull(Stance & s, float const (&lift)[2], Mat34 const (&ground)[2])
{
	Mat34 const hull = Turn_YPR(s.Hull[0], s.Hull[1], s.Hull[2]);
	float const reach = (THIGH + SHIN) * 0.995f;
	float const soft = 0.12f;
	float sum = 1.0f;
	for (int side = 0; side < 2; ++side) {
		float const d = (side == 0) ? 1.0f : -1.0f;
		float const * const foot = (side == 0) ? s.FootL : s.FootR;
		float const * const turn = (side == 0) ? s.StepL : s.StepR;
		float hip[3], ankle[3];
		hull.Rotate_Vec(0.0f, d * HIP, 0.0f, hip[0], hip[1], hip[2]);
		Multiply(ground[side], Multiply(Mat34::RotZ(d * turn[0]), Mat34::RotY(-turn[1]))).Rotate_Vec(0.0f, 0.0f, ANKLE, ankle[0], ankle[1], ankle[2]);
		float const dx = foot[0] + ankle[0] - (s.Pos[0] + PELVIS[0] + hip[0]);
		float const dy = foot[1] + ankle[1] - (s.Pos[1] + PELVIS[1] + hip[1]);
		float const top = foot[2] - lift[side] + ankle[2] + std::sqrt(std::max(reach * reach - dx * dx - dy * dy, 1.0f));
		sum += std::exp(std::clamp((s.Pos[2] + PELVIS[2] + hip[2] - top) / soft, -40.0f, 40.0f));
	}
	s.Pos[2] -= soft * std::log(sum);
}

struct PoseInput
{
	Mat34 Hull = Mat34::Identity();		// RotZ(yaw)
	float Phase = 0.0f;
	float Moving = 0.0f;
	bool Firing = false;
	float FireTick = 0.0f;
	bool Held = false;					// The feet are where Feet has them (walkfeet.h), else where phase and moving put them.
	HeldFoot Feet[2];
};

/*
 * The arms' clock. The simulation counts a shot down to 0; the picture is behind that by so many ticks, so it shows a higher count.
 * After it they come down in the time of the game, for the next shot can follow at once.
 */
struct ArmClock
{
	float Tick = -10.0f;

	void Advance(int count, double behind, double ticks)
	{
		if (count >= 0) {
			Tick = float(double(count) + behind);
		} else if (Tick > -9.5f) {
			Tick = std::max(-9.5f, Tick - float(ticks));
		}
	}
	bool Fires(void) const { return Tick > -9.0f; }
};

inline void Pose_Walk(TwoFeet const & walk, PoseInput & in)
{
	float const phase = float(walk.Phase) + LAND + 0.5f;		// The left foot lands at 0 there.
	in.Phase = phase - std::floor(phase);
	in.Moving = float(walk.Weight);
	in.Held = true;
	TitanPoseInput feet;
	walk.Pose(feet);
	in.Feet[0] = feet.Feet[0];
	in.Feet[1] = feet.Feet[1];
}

inline void Evaluate_Nodes(PoseInput const & in, Mat34 out_world[CDN_COUNT])
{
	Mat34 local[CDN_COUNT];
	Stance s = Walk_Or_Fire_Stance(in.Phase, in.Moving, in.Firing, in.FireTick);
	if (in.Held) {
		Mat34 const ground[2] = { in.Feet[0].Ground_Turn(), in.Feet[1].Ground_Turn() };
		for (int side = 0; side < 2; ++side) {
			HeldFoot const & h = in.Feet[side];
			float * const foot = (side == 0) ? s.FootL : s.FootR;
			float * const turn = (side == 0) ? s.StepL : s.StepR;
			float ahead, up;
			Roll_Foot(h.ToeUp, ahead, up);
			float to[3];
			ground[side].Rotate_Vec(ahead * std::cos(h.Yaw), ahead * std::sin(h.Yaw), up, to[0], to[1], to[2]);
			foot[0] = h.X + to[0];
			foot[1] = h.Y + to[1];
			foot[2] = h.Ground + h.Lift + to[2];
			turn[0] = (side == 0) ? h.Yaw : -h.Yaw;
			turn[1] = h.ToeUp;
		}
		Lower_Hull(s, { in.Feet[0].Lift, in.Feet[1].Lift }, ground);
		Place(s, local, ground);
	} else {
		Place(s, local);
	}
	for (int n = 0; n < CDN_COUNT; ++n) {
		out_world[n] = Multiply(in.Hull, local[n]);
	}
}

inline void Evaluate_Fold(float share, Mat34 const & hull, Mat34 out_world[CDN_COUNT])
{
	Mat34 local[CDN_COUNT];
	Place(Fold_Stance(share), local);
	for (int n = 0; n < CDN_COUNT; ++n) {
		out_world[n] = Multiply(hull, local[n]);
	}
}

}	// namespace CoreDefender

}	// namespace GpuMeshPose
