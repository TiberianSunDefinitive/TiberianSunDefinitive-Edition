/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * The machines that are no walkers (meshvehicle.h): the belts' block of the file format, the parts of a vehicle and their
 * matrices, wheels and belts against the ground covered, the four feet of the Mammoth Mk. II and of the Cyborg Reaper, and
 * where a flier's jets leave it (airjet.h).
 */

#include "airjet.h"
#include "carrierwalkmath.h"
#include "gpumuzzle.h"
#include "leapfxmath.h"
#include "meshdeploy.h"
#include "meshformat.h"
#include "meshvehicle.h"
#include "transportexit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace GpuMeshPose;

namespace {

int g_vehicle_fails = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_vehicle_fails;
	}
}

bool Near(float a, float b, float eps = 1.0e-3f)
{
	return std::fabs(a - b) <= eps;
}

struct Point
{
	float X, Y, Z;
};

Point Apply(Mat34 const & m, float x, float y, float z)
{
	Point p;
	m.Transform_Point(x, y, z, p.X, p.Y, p.Z);
	return p;
}

float Apart(Point const & a, Point const & b)
{
	return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

// A file of two triangles on one hull, with or without a detail map and belts.
std::vector<uint8_t> Make_File(bool detail, bool track, float pitch)
{
	GpuMeshFormat::Header h;
	h.Magic = GpuMeshFormat::MAGIC;
	h.Version = GpuMeshFormat::VERSION;
	h.NodeCount = 1u;
	h.VertexCount = 6u;
	h.IndexCount = 6u;
	h.TexW = 2u;
	h.TexH = 2u;
	h.Flags = (detail ? GpuMeshFormat::FLAG_DETAIL : 0u) | (track ? GpuMeshFormat::FLAG_TRACK : 0u);
	if (track) {
		std::memcpy(&h.Reserved, &pitch, sizeof(pitch));
	}
	std::vector<uint8_t> buf;
	auto append = [&buf](void const * p, size_t n) {
		auto const * b = static_cast<uint8_t const *>(p);
		buf.insert(buf.end(), b, b + n);
	};
	append(&h, sizeof(h));
	GpuMeshFormat::NodeDesc hull = {};
	std::strncpy(hull.Name, "hull", sizeof(hull.Name) - 1);
	hull.Parent = -1;
	append(&hull, sizeof(hull));
	GpuMeshFormat::Vertex verts[6] = {};
	for (int i = 0; i < 6; ++i) {
		verts[i].Pos[0] = float(i % 3);
		verts[i].Pos[1] = (i < 3) ? 5.0f : -5.0f;
		verts[i].Normal[2] = 1.0f;
	}
	append(verts, sizeof(verts));
	uint32_t const indices[6] = { 0u, 1u, 2u, 3u, 4u, 5u };
	append(indices, sizeof(indices));
	buf.insert(buf.end(), size_t(2u * 2u * 4u) * (detail ? 3u : 2u), uint8_t(128u));
	if (track) {
		float ways[6][3] = {};
		ways[0][0] = -pitch;
		append(ways, sizeof(ways));
	}
	return buf;
}

void Test_Track_Format(void)
{
	GpuMeshFormat::Layout lay;
	for (bool detail : { false, true }) {
		std::vector<uint8_t> const plain = Make_File(detail, false, 0.0f);
		Check(GpuMeshFormat::Validate_And_Parse(plain.data(), plain.size(), lay) && lay.TrackOffset == 0u && lay.TrackPitch == 0.0f, "a file without belts has none");
		std::vector<uint8_t> const good = Make_File(detail, true, 1.75f);
		Check(GpuMeshFormat::Validate_And_Parse(good.data(), good.size(), lay), "a file with belts parses");
		Check(lay.TrackOffset == plain.size() && lay.TotalBytes == good.size() && lay.TrackPitch == 1.75f, "the belts' block stands at the end, behind the maps");
		float way = 0.0f;
		std::memcpy(&way, good.data() + lay.TrackOffset, sizeof(way));
		Check(way == -1.75f, "and holds three floats a vertex");
		Check(!GpuMeshFormat::Validate_And_Parse(good.data(), good.size() - 1, lay), "a cut block is refused");
		std::vector<uint8_t> flagged = plain;
		flagged[offsetof(GpuMeshFormat::Header, Flags)] |= uint8_t(GpuMeshFormat::FLAG_TRACK);
		Check(!GpuMeshFormat::Validate_And_Parse(flagged.data(), flagged.size(), lay), "the flag without the block is refused");
		std::vector<uint8_t> unflagged = good;
		unflagged[offsetof(GpuMeshFormat::Header, Flags)] &= uint8_t(0xFFu ^ GpuMeshFormat::FLAG_TRACK);
		Check(!GpuMeshFormat::Validate_And_Parse(unflagged.data(), unflagged.size(), lay), "the block without the flag is refused");
	}
	for (float const pitch : { 0.0f, -1.0f, 65.0f, NAN, INFINITY }) {
		std::vector<uint8_t> const bad = Make_File(true, true, pitch);
		Check(!GpuMeshFormat::Validate_And_Parse(bad.data(), bad.size(), lay), "a pitch no link has is refused");
	}
	for (float const odd : { NAN, INFINITY, 1.0e6f }) {
		std::vector<uint8_t> bad = Make_File(true, true, 1.75f);
		std::memcpy(bad.data() + bad.size() - sizeof(float), &odd, sizeof(odd));
		Check(!GpuMeshFormat::Validate_And_Parse(bad.data(), bad.size(), lay), "a way that leads nowhere is refused");
	}
	std::vector<uint8_t> unknown = Make_File(false, false, 0.0f);
	unknown[offsetof(GpuMeshFormat::Header, Flags)] = 4u;
	Check(!GpuMeshFormat::Validate_And_Parse(unknown.data(), unknown.size(), lay), "an unknown flag is refused");
}

struct TestVehicle
{
	std::vector<std::string> Names;
	std::vector<int> Parents;
	std::vector<std::array<float, 3>> Pivots;
	std::vector<GpuMeshFormat::Vertex> Verts;
	std::vector<float> Ways;
	float Pitch = 0.0f;
	VehicleParts Parts;

	int Node(char const * name, int parent, float x, float y, float z)
	{
		Names.push_back(name);
		Parents.push_back(parent);
		Pivots.push_back({ x, y, z });
		return int(Names.size()) - 1;
	}

	void Vert(int node, float x, float y, float z, float way_x = 0.0f, float way_z = 0.0f)
	{
		GpuMeshFormat::Vertex v = {};
		v.Pos[0] = x;
		v.Pos[1] = y;
		v.Pos[2] = z;
		v.NodeIdx = uint32_t(node);
		Verts.push_back(v);
		Ways.insert(Ways.end(), { way_x, 0.0f, way_z });
	}

	float const (*Pivot_Table(void) const)[3]
	{
		return reinterpret_cast<float const (*)[3]>(Pivots.data());
	}

	void Measure(void)
	{
		Measure_Vehicle(int(Names.size()), Parents.data(), Pivot_Table(), [this](int n) { return Names[size_t(n)].c_str(); }, Verts.data(), Verts.size(),
			(Pitch > 0.0f) ? Ways.data() : nullptr, Pitch, Parts);
	}

	std::vector<Mat34> Pose(VehiclePoseInput const & in) const
	{
		std::vector<Mat34> world(Names.size());
		Evaluate_Vehicle_Nodes(Parts, Pivot_Table(), Parents.data(), int(Names.size()), in, world.data());
		return world;
	}
};

void Test_Vehicle_Rig(void)
{
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const turret = v.Node("turret", hull, -8.0f, 0.0f, 9.0f);
	int const barrel = v.Node("barrel", turret, 5.0f, 0.0f, 3.0f);
	int const steer = v.Node("steer_l", hull, 12.0f, 6.0f, 3.0f);
	int const front = v.Node("wheel_fl", steer, 0.0f, 0.5f, 0.0f);
	int const rear = v.Node("wheel_rr", hull, -10.0f, -6.5f, 3.0f);
	int const axle = v.Node("wheel_mid", hull, 0.0f, 0.0f, 3.0f);
	int const fan_l = v.Node("fan_l", hull, 2.0f, 9.0f, 8.0f);
	int const fan_r = v.Node("fan_r", hull, 2.0f, -9.0f, 8.0f);
	int const tail = v.Node("tailfan_l", hull, -20.0f, 0.0f, 14.0f);
	int const flash = v.Node("flash", barrel, 6.0f, 0.0f, 0.0f);
	int const hatch = v.Node("hatch", turret, 0.0f, 2.0f, 2.0f);
	for (int n : { front, rear, axle }) {
		for (int i = 0; i < 16; ++i) {
			float const a = 2.0f * PI_F * float(i) / 16.0f;
			for (float side : { -1.0f, 1.0f }) {
				v.Vert(n, 3.0f * std::cos(a), side * ((n == axle) ? 6.5f : 0.75f), 3.0f * std::sin(a));
			}
		}
	}
	v.Vert(fan_l, 1.0f, 0.0f, 0.0f);
	v.Vert(fan_r, 1.0f, 0.0f, 0.0f);
	v.Vert(tail, 1.0f, 0.0f, 0.0f);
	v.Measure();
	VehicleParts const & p = v.Parts;
	Check(Find_Rig(int(v.Names.size()), v.Parents.data(), [&v](int n) { return v.Names[size_t(n)].c_str(); }) == RIG_VEHICLE, "a hull is a vehicle");
	Check(p.HasTurret && p.HasBarrel && p.HasFans && p.BeltPitch == 0.0f, "its parts are known by their names");
	Check(p.Role[hatch] == ROLE_RIDE && p.Role[flash] == ROLE_FLASH && p.Role[steer] == ROLE_STEER, "a name nobody knows rides along");
	Check(p.Role[fan_l] == ROLE_FAN && p.Role[tail] == ROLE_TAILFAN && Node_Role("tail") == ROLE_RIDE && Node_Role("fan_tail") == ROLE_FAN, "a fan in the tail is told from one that lifts");
	Check(Near(p.Radius[front], 3.0f) && Near(p.Side[front], 6.5f) && Near(p.Side[rear], -6.5f) && p.Side[axle] == 0.0f, "wheels are measured from their vertices");
	Check(Near(p.Wheelbase, 12.0f - 0.5f * (-10.0f + 0.0f)), "the wheelbase runs from the steered wheels to the others");

	// Standing as modelled: every node is its pivots' sum under the hull's matrix, the drawer's turret matrix or not.
	VehiclePoseInput in;
	in.Hull = Multiply(Multiply(Mat34::Translation(3.0f, -2.0f, 5.0f), Mat34::RotX(0.2f)), Mat34::RotZ(1.1f));
	std::vector<Mat34> const still = v.Pose(in);
	in.HasTurret = true;
	in.TurretX = -8.0f;
	in.Turret = Multiply(in.Hull, Mat34::Translation(-8.0f, 0.0f, 0.0f));
	std::vector<Mat34> const placed = v.Pose(in);
	float worst = 0.0f;
	for (size_t n = 0; n < still.size(); ++n) {
		for (int k = 0; k < 12; ++k) {
			worst = std::max(worst, std::fabs(still[n].M[k] - placed[n].M[k]));
		}
	}
	Check(worst < 1.0e-4f, "the turret straight ahead is where the model has it");
	Check(Apart(Apply(placed[hatch], 0.0f, 0.0f, 0.0f), Apply(in.Hull, -8.0f, 2.0f, 11.0f)) < 1.0e-4f, "what rides on the turret stands on it");

	// Unit_Draw_Voxel's turret: along the hull to the axis, the turn, two pixels back in recoil.
	in.Turret = Multiply(Multiply(in.Turret, Mat34::RotZ(0.7f)), Mat34::Translation(-2.0f, 0.0f, 0.0f));
	in.BarrelPitchRad = 0.3f;
	std::vector<Mat34> const aimed = v.Pose(in);
	Point const muzzle = Apply(aimed[barrel], 6.0f, 0.0f, 0.0f);
	Mat34 const want = Multiply(Multiply(in.Turret, Mat34::Translation(5.0f, 0.0f, 12.0f)), Mat34::RotY(-0.3f));
	Check(Apart(muzzle, Apply(want, 6.0f, 0.0f, 0.0f)) < 1.0e-4f, "the barrel pitches on the turning turret");
	Check(Apart(muzzle, Apply(aimed[flash], 0.0f, 0.0f, 0.0f)) < 1.0e-4f, "the flash joint sits at the muzzle");
	Check(Apply(aimed[barrel], 6.0f, 0.0f, 0.0f).Z > Apply(aimed[barrel], 0.0f, 0.0f, 0.0f).Z, "a positive pitch raises it");

	// Fans on both sides run against each other, about their own axis.
	in = VehiclePoseInput();
	in.FanRad = 0.5f;
	std::vector<Mat34> const spun = v.Pose(in);
	Point const l = Apply(spun[fan_l], 1.0f, 0.0f, 0.0f);
	Point const r = Apply(spun[fan_r], 1.0f, 0.0f, 0.0f);
	Check(Near(l.Y - 9.0f, std::sin(0.5f)) && Near(r.Y + 9.0f, -std::sin(0.5f)) && Near(l.Z, 8.0f) && Near(r.Z, 8.0f), "the fans spin about their upright axes, against each other");
	Point const t = Apply(spun[tail], 1.0f, 0.0f, 0.0f);
	Point const axis = Apply(spun[tail], 0.0f, 3.0f, 0.0f);
	Check(Near(t.X + 20.0f, std::cos(0.5f)) && t.Y == 0.0f && Near(t.Z - 14.0f, -std::sin(0.5f)), "the one in the tail spins as a wheel stands");
	Check(Near(axis.X, -20.0f) && Near(axis.Y, 3.0f) && Near(axis.Z, 14.0f), "about the axis across the hull");
	{
		// A machine with nothing but a fan in its tail still turns its fans itself.
		TestVehicle alone;
		int const body = alone.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		alone.Vert(alone.Node("tailfan_x", body, -9.0f, 0.0f, 5.0f), 0.0f, 0.0f, 1.0f);
		alone.Measure();
		Check(alone.Parts.HasFans, "and counts as a fan");
	}
	std::printf("vehicle rig: %d nodes, turret, barrel, wheels, fans\n", int(v.Names.size()));
}

// The place of a wheel that touches the ground stands still on it, straight ahead, backward and in a turn.
void Test_Wheels_And_Belts(void)
{
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const left = v.Node("wheel_l", hull, 4.0f, 7.0f, 3.0f);
	int const right = v.Node("wheel_r", hull, 4.0f, -7.0f, 3.0f);
	for (int n : { left, right }) {
		for (int i = 0; i < 32; ++i) {
			float const a = 2.0f * PI_F * float(i) / 32.0f;
			v.Vert(n, 3.0f * std::cos(a), 0.0f, 3.0f * std::sin(a));
		}
	}
	// Belts of links 1.5 long: the left one counted along the ground forward, the right one backward.
	v.Pitch = 1.5f;
	for (int i = 0; i < 12; ++i) {
		float const x = -8.0f + 1.5f * float(i);
		v.Vert(hull, x, 8.0f, 0.0f, 1.5f);
		v.Vert(hull, x, 8.0f, 6.0f, -1.5f);
		v.Vert(hull, x, -8.0f, 0.0f, -1.5f);
		v.Vert(hull, x, -8.0f, 6.0f, 1.5f);
	}
	v.Measure();
	Check(v.Parts.BeltPitch == 1.5f && Near(v.Parts.BeltY[0], 8.0f) && Near(v.Parts.BeltY[1], -8.0f), "both belts are measured");
	Check(v.Parts.BeltSign[0] == -1.0f && v.Parts.BeltSign[1] == 1.0f, "whichever way round their links are counted");

	struct Drive { double Forward, Turned; char const * Name; };
	float worst = 0.0f;
	float worst_belt = 0.0f;
	for (Drive const & d : { Drive{ 0.02, 0.0, "ahead" }, Drive{ -0.02, 0.0, "back" }, Drive{ 0.02, 0.0015, "a bend" }, Drive{ 0.0, 0.002, "on the spot" } }) {
		DriveMotion motion;
		Mat34 hull_at = Mat34::Identity();
		double x = 0.0, y = 0.0, yaw = 0.0;
		Point last[2] = {};
		float last_phase[2] = {};
		for (int step = 0; step < 4000; ++step) {
			// The point of each wheel at the ground, watched from one picture to the next.
			VehiclePoseInput in;
			in.Hull = hull_at;
			in.Ground = motion.Ground;
			std::vector<Mat34> const now = v.Pose(in);
			float phase[2];
			Belt_Phases(v.Parts, motion.Ground, phase);
			int const wheels[2] = { left, right };
			Mat34 next_hull = hull_at;
			DriveMotion next = motion;
			next.Advance(d.Forward, d.Turned, 1.0, v.Parts.Wheelbase, 0.0);
			x += std::cos(yaw + 0.5 * d.Turned) * d.Forward;
			y += std::sin(yaw + 0.5 * d.Turned) * d.Forward;
			yaw += d.Turned;
			next_hull = Multiply(Mat34::Translation(float(x), float(y), 0.0f), Mat34::RotZ(float(yaw)));
			VehiclePoseInput in2;
			in2.Hull = next_hull;
			in2.Ground = next.Ground;
			std::vector<Mat34> const then = v.Pose(in2);
			for (int side = 0; side < 2; ++side) {
				Mat34 const & a = now[wheels[side]];
				// The rim point that is lowest now, in the wheel's own frame.
				Mat34 const back = Rotation_Inverse(a);
				float lx, ly, lz;
				back.Rotate_Vec(0.0f, 0.0f, -3.0f, lx, ly, lz);
				Point const p = Apply(a, lx, ly, lz);
				Point const q = Apply(then[wheels[side]], lx, ly, lz);
				// Along the way the machine faces; a wheel in a turn also scrubs sideways by nature.
				float const slip = (q.X - p.X) * hull_at.M[0] + (q.Y - p.Y) * hull_at.M[4];
				worst = std::max(worst, std::fabs(slip));

				// The belt's run on the ground: the links' shift undoes the machine's own.
				float const by = v.Parts.BeltY[side];
				float const way = -v.Parts.BeltSign[side] * 1.5f;		// Of a link on the ground.
				double const moved = d.Forward - d.Turned * double(by);
				double link = double(phase[side] - last_phase[side]);
				if (step > 0) {
					link -= std::round(link);
					worst_belt = std::max(worst_belt, float(std::fabs(moved + link * double(way))));
				}
				last_phase[side] = phase[side];
				last[side] = p;
			}
			motion = next;
			hull_at = next_hull;
		}
		(void)last;
	}
	std::printf("wheels slip %.5f, belts %.5f mesh units a picture (of 0.02 driven)\n", double(worst), double(worst_belt));
	Check(worst < 0.0012f, "a wheel's rim stands still where it touches the ground");
	Check(worst_belt < 0.0012f, "so does the belt's run on the ground");

	// The front wheels: into the bend, the other way in reverse, locked over on the spot, kept when it stops.
	DriveMotion m;
	for (int i = 0; i < 100; ++i) m.Advance(0.5, 0.01, 16.0, 20.0f, 0.0);
	float const bend = m.Steer;
	Check(Near(bend, std::atan(20.0f * 0.01f / 0.5f), 0.01f), "the steered wheels follow the bend");
	for (int i = 0; i < 100; ++i) m.Advance(0.0, 0.0, 16.0, 20.0f, 0.0);
	Check(m.Steer == bend, "they stay as they are when it stops");
	for (int i = 0; i < 100; ++i) m.Advance(-0.5, 0.01, 16.0, 20.0f, 0.0);
	Check(Near(m.Steer, -bend, 0.01f), "and turn the other way when it backs");
	for (int i = 0; i < 100; ++i) m.Advance(0.0, 0.01, 16.0, 20.0f, 0.0);
	Check(Near(m.Steer, STEER_MOST, 0.01f), "on the spot they lock over");

	// Fans: up to speed, down again, the same whatever the picture rate, still in a pause.
	DriveMotion fine, coarse;
	for (int i = 0; i < 600; ++i) fine.Advance(0.0, 0.0, 5.0, 0.0f, double(FAN_FLIGHT));
	for (int i = 0; i < 200; ++i) coarse.Advance(0.0, 0.0, 15.0, 0.0f, double(FAN_FLIGHT));
	Check(std::fabs(fine.FanSpeed - coarse.FanSpeed) < 1.0e-3 && std::fabs(std::remainder(fine.FanRad - coarse.FanRad, 2.0 * double(PI_F))) < 1.0e-3, "the fans do not depend on the picture rate");
	Check(fine.FanSpeed > 0.9 * double(FAN_FLIGHT), "they come up to speed");
	double const held = fine.FanRad;
	fine.Advance(0.0, 0.0, 0.0, 0.0f, double(FAN_FLIGHT));
	Check(fine.FanRad == held, "a pause holds them");
	for (int i = 0; i < 1500; ++i) fine.Advance(0.0, 0.0, 10.0, 0.0f, 0.0);
	Check(fine.FanSpeed < 0.05, "and they run down");

	// The way of a blade between two pictures, as a share of the way to the next blade: below a half it is seen to turn the way it turns.
	double const blade = 2.0 * double(PI_F) / double(FAN_BLADES);
	for (double rate : { 24.0, 30.0, 60.0, 75.0, 144.0 }) {
		DriveMotion m;
		for (int i = 0; i < 2000; ++i) m.Advance(0.0, 0.0, 1000.0 / rate, 0.0f, double(FAN_FLIGHT));
		double const before = m.FanRad;
		m.Advance(0.0, 0.0, 1000.0 / rate, 0.0f, double(FAN_FLIGHT));
		double const share = std::remainder(m.FanRad - before, 2.0 * double(PI_F)) / blade;
		Check(share > 0.1 && share < 0.45, "at any picture rate a fan in flight is seen to turn forward");
		if (rate == 60.0) {
			Check(std::fabs(share - 1.0 / 3.0) < 0.01, "a third of the way to the next blade at 60 pictures a second");
			std::printf("fans: %.1f radians a second in flight, %.2f of a blade's way a picture at 60\n", double(FAN_FLIGHT), share);
		}
	}
	Check(FAN_IDLE > 0.0f && FAN_IDLE < 0.5f * FAN_FLIGHT, "and plainly slower on the ground");
}

// The Mammoth's joints, from HMEC.HVA frame 0 (voxel_ref.py).
struct MammothCase
{
	float P[MN_COUNT][3];
};

MammothCase Make_Mammoth(float scale)
{
	float const body[3] = { 6.0f, 0.51f, 20.08f };
	float const legs[4][3][3] = {
		{ { 11.26f, 7.24f, 16.68f }, { 7.37f, 8.09f, 9.74f }, { 7.54f, 8.74f, 0.87f } },
		{ { 11.24f, -5.89f, 16.82f }, { 14.05f, -6.74f, 9.20f }, { 16.76f, -7.39f, 0.83f } },
		{ { -13.86f, 7.24f, 16.63f }, { -10.29f, 8.09f, 9.51f }, { -5.91f, 8.74f, 0.85f } },
		{ { -13.62f, -5.89f, 16.63f }, { -18.26f, -6.74f, 9.93f }, { -14.98f, -7.39f, 0.89f } },
	};
	MammothCase m = {};
	std::copy(body, body + 3, m.P[MN_BODY]);
	for (int leg = 0; leg < 4; ++leg) {
		for (int part = 0; part < 3; ++part) {
			float const * const from = (part == 0) ? body : legs[leg][part - 1];
			for (int k = 0; k < 3; ++k) {
				m.P[MN_LEGS + 3 * leg + part][k] = legs[leg][part][k] - from[k];
			}
		}
	}
	float const head[3] = { 16.0f, 0.0f, 2.0f };
	float const rail_l[3] = { -2.0f, 12.0f, 3.0f };
	float const rail_r[3] = { -2.0f, -12.0f, 3.0f };
	std::copy(head, head + 3, m.P[MN_HEAD]);
	std::copy(rail_l, rail_l + 3, m.P[MN_RAIL_L]);
	std::copy(rail_r, rail_r + 3, m.P[MN_RAIL_R]);
	for (auto & pivot : m.P) {
		for (float & v : pivot) {
			v *= scale;
		}
	}
	return m;
}

struct WalkReport
{
	double Slide = 0.0;			// The most a standing foot moved over the ground between two pictures, and over its whole stand.
	double Drift = 0.0;
	double Turned = 0.0;		// The most it turned on it, radians.
	float Open = 0.0f;			// The widest open joint.
	float Gap = 1.0e9f;			// The least room between the ankles of a front and a hind foot of one side.
	float Aside = 1.0e9f;		// And between the ankles of the left and the right foot of one pair, across the hull.
	float Under = 0.0f;			// How far a sole went below the ground.
	float Low = 1.0e9f, High = -1.0e9f;		// The body's height.
	float Tilt = 0.0f;			// The most the body leaned.
	int Least = 4;				// Fewest feet on the ground.
	double Air = 0.0;			// Pictures with a foot up, share.
	int Pictures = 0;
	int Strikes = 0;
};

// Walks it along: speed forward and turn a millisecond given by the time, one picture every step ms.
template<class SpeedAt>
WalkReport Walk(MammothCase const & m, double step_ms, double total_ms, double measure_from, SpeedAt speed, MammothWalk & walk)
{
	WalkReport r;
	float const scale = Mammoth_Scale(m.P);
	double x = 40.0, y = -25.0, yaw = 0.7;
	Point planted[4] = {};
	Point start[4] = {};
	float heading[4] = {};
	bool was[4] = {};
	walk.Reset(m.P, x, y, yaw);
	for (double t = 0.0; t < total_ms; t += step_ms) {
		double forward = 0.0, turn = 0.0;
		speed(t, forward, turn);
		x += std::cos(yaw + 0.5 * turn * step_ms) * forward * step_ms;
		y += std::sin(yaw + 0.5 * turn * step_ms) * forward * step_ms;
		yaw += turn * step_ms;
		walk.Advance(m.P, x, y, yaw, step_ms, 0.0, false);
		MammothPoseInput in;
		in.Hull = Multiply(Mat34::Translation(float(x), float(y), 0.0f), Mat34::RotZ(float(yaw)));
		walk.Pose(in);
		Mat34 w[MN_COUNT];
		Evaluate_Mammoth_Nodes(m.P, MAMMOTH_PARENTS, in, w);
		if (t < measure_from) {
			std::fill(was, was + 4, false);
			continue;
		}
		r.Pictures++;
		int down = 0;
		Point ankles[4];
		for (int leg = 0; leg < 4; ++leg) {
			int const foot = MN_LEGS + 3 * leg + 2;
			Point const at = { w[foot].M[3], w[foot].M[7], w[foot].M[11] };
			ankles[leg] = at;
			float const facing = std::atan2(w[foot].M[4], w[foot].M[0]);
			bool const stands = walk.Feet[leg].Down;
			down += stands ? 1 : 0;
			if (stands && was[leg]) {
				r.Slide = std::max(r.Slide, double(std::hypot(at.X - planted[leg].X, at.Y - planted[leg].Y)));
				r.Drift = std::max(r.Drift, double(std::hypot(at.X - start[leg].X, at.Y - start[leg].Y)));
				r.Turned = std::max(r.Turned, double(std::fabs(std::remainder(facing - heading[leg], 2.0f * PI_F))));
			} else if (stands) {
				start[leg] = at;
				heading[leg] = facing;
				r.Strikes++;
			}
			planted[leg] = at;
			was[leg] = stands;
			// The sole's lowest edge.
			for (float end : { -MAMMOTH_SOLE * scale, MAMMOTH_SOLE * scale }) {
				Point const sole = Apply(w[foot], end, 0.0f, -0.85f * scale);
				r.Under = std::max(r.Under, -sole.Z);
			}
			// Every joint sits where its parent carries it.
			for (int part = 0; part < 3; ++part) {
				int const n = MN_LEGS + 3 * leg + part;
				Point const joint = Apply(w[MAMMOTH_PARENTS[n]], m.P[n][0], m.P[n][1], m.P[n][2]);
				r.Open = std::max(r.Open, Apart(joint, { w[n].M[3], w[n].M[7], w[n].M[11] }));
			}
		}
		r.Least = std::min(r.Least, down);
		r.Air += (down < 4) ? 1.0 : 0.0;
		for (int side = 0; side < 2; ++side) {
			// Along the hull, where the two feet stand in one line.
			float const dx = ankles[side].X - ankles[side + 2].X;
			float const dy = ankles[side].Y - ankles[side + 2].Y;
			r.Gap = std::min(r.Gap, float(dx * std::cos(yaw) + dy * std::sin(yaw)));
			float const ax = ankles[2 * side].X - ankles[2 * side + 1].X;
			float const ay = ankles[2 * side].Y - ankles[2 * side + 1].Y;
			r.Aside = std::min(r.Aside, float(-ax * std::sin(yaw) + ay * std::cos(yaw)));
		}
		float const height = w[MN_BODY].M[11];
		r.Low = std::min(r.Low, height);
		r.High = std::max(r.High, height);
		r.Tilt = std::max(r.Tilt, std::acos(std::clamp(w[MN_BODY].M[10], -1.0f, 1.0f)));
	}
	r.Air /= std::max(r.Pictures, 1);
	return r;
}

void Report(char const * name, WalkReport const & r)
{
	std::printf("Mammoth %-22s slide %.6f a picture, %.6f a stand, foot turn %.5f, joints open %.5f, front to hind ankle %.2f, left to right %.2f, under ground %.3f, body %.2f..%.2f, tilt %.2f deg, least feet down %d, %d strikes\n",
		name, r.Slide, r.Drift, r.Turned, double(r.Open), double(r.Gap), double(r.Aside), double(r.Under), double(r.Low), double(r.High), double(r.Tilt) * 57.29578, r.Least, r.Strikes);
}

void Test_Mammoth(void)
{
	char const * names[MN_COUNT];
	std::copy(MAMMOTH_NODES, MAMMOTH_NODES + MN_COUNT, names);
	Check(Find_Rig(MN_COUNT, MAMMOTH_PARENTS, [&names](int n) { return names[n]; }) == RIG_MAMMOTH, "sixteen named nodes are the Mammoth");
	names[5] = "shin_xx";
	Check(Find_Rig(MN_COUNT, MAMMOTH_PARENTS, [&names](int n) { return names[n]; }) == RIG_NONE, "one wrong name and they are not");

	// Westwood's own: 7 leptons a tick, 15 ticks a second.
	double const pace = 7.0 * 15.0 * 33.9411255 / 256.0 / 1000.0;
	for (float const scale : { 1.0f, 1.15f }) {
		MammothCase const m = Make_Mammoth(scale);
		MammothWalk walk;
		WalkReport const ahead = Walk(m, 16.0, 12000.0, 2000.0, [pace](double, double & f, double &) { f = pace; }, walk);
		Report("ahead", ahead);
		Check(ahead.Slide < 1.0e-4 && ahead.Drift < 1.0e-4, "a standing foot stays where it is");
		Check(ahead.Turned < 1.0e-4 && ahead.Open < 1.0e-3f, "it does not turn and no joint opens");
		Check(ahead.Under < 0.05f * scale, "no sole goes under the ground");
		Check(ahead.Gap > 14.0f * scale, "a hind foot never meets the front one");
		Check(ahead.Least >= 2, "two feet at least are down");
		Check(ahead.High - ahead.Low < 1.4f * scale && ahead.Tilt < 0.03f, "the body goes level");
		double const cycles = pace * 10000.0 / (double(MAMMOTH_STRIDE) * double(scale));
		Check(std::abs(ahead.Strikes - int(std::lround(4.0 * cycles))) <= 5, "the steps are as many as the ground asks for");
		if (scale == 1.0f) {
			std::printf("Mammoth cycle %.2f s, %.1f ticks (the 1999 walk: 34)\n", double(MAMMOTH_STRIDE) / pace / 1000.0, double(MAMMOTH_STRIDE) / pace / (1000.0 / 15.0));
		}

		WalkReport const back = Walk(m, 16.0, 12000.0, 2000.0, [pace](double, double & f, double &) { f = -pace; }, walk);
		Report("back", back);
		Check(back.Slide < 1.0e-4 && back.Drift < 1.0e-4 && back.Gap > 12.0f * scale, "backward as well");
		WalkReport const spot = Walk(m, 16.0, 12000.0, 2000.0, [](double, double &, double & turn) { turn = 0.0011; }, walk);
		Report("turning on the spot", spot);
		Check(spot.Slide < 1.0e-4 && spot.Drift < 1.0e-4 && spot.Turned < 1.0e-4 && spot.Strikes > 20, "turning on the spot it steps round");
		Check(spot.Aside > 12.5f * scale && spot.Gap > 14.0f * scale, "with feet that keep clear of each other");
		WalkReport const bend = Walk(m, 16.0, 12000.0, 2000.0, [pace](double, double & f, double & turn) { f = pace; turn = 0.0006; }, walk);
		Report("in a bend", bend);
		Check(bend.Slide < 1.0e-4 && bend.Open < 1.0e-3f, "and in a bend");

		// Orders as they come: go, turn, stop short, go again.
		WalkReport const orders = Walk(m, 16.0, 40000.0, 0.0, [pace](double t, double & f, double & turn) {
			int const part = int(t / 730.0) % 11;
			f = (part == 0 || part == 1 || part == 4 || part == 7) ? pace : ((part == 9) ? -pace : 0.0);
			turn = (part == 2 || part == 7) ? 0.0011 : ((part == 5) ? -0.0011 : 0.0);
		}, walk);
		Report("stopping and starting", orders);
		Check(orders.Slide < 1.0e-4 && orders.Drift < 1.0e-4 && orders.Open < 1.0e-3f, "nothing slides when the orders change");
		Check(orders.High - orders.Low < 6.5f * scale, "and it never squats");

		// Stopped, the last foot comes down and then nothing moves.
		WalkReport const halt = Walk(m, 16.0, 6000.0, 3500.0, [pace](double t, double & f, double &) { f = (t < 1300.0) ? pace : 0.0; }, walk);
		Report("standing", halt);
		Check(halt.Least == 4 && halt.Drift < 1.0e-4, "it stands on all four");

		// At a slow picture rate, and with the simulation's own 15 steps a second.
		for (double const ms : { 66.7, 33.3, 7.0 }) {
			WalkReport const other = Walk(m, ms, 12000.0, 2000.0, [pace](double, double & f, double &) { f = pace; }, walk);
			Report("another picture rate", other);
			Check(other.Slide < 1.0e-4 && other.Drift < 1.0e-4 && other.Gap > 13.0f * scale && other.Open < 1.0e-3f, "at every picture rate");
		}
	}

	// A paused game holds the picture; a machine set down elsewhere stands there; one that is carried keeps its legs still.
	MammothCase const m = Make_Mammoth(1.0f);
	MammothWalk walk;
	walk.Reset(m.P, 0.0, 0.0, 0.0);
	for (int i = 1; i <= 40; ++i) walk.Advance(m.P, 0.25 * i, 0.0, 0.0, 16.0, 0.0, false);
	MammothPoseInput a, b;
	walk.Pose(a);
	for (int i = 0; i < 50; ++i) walk.Advance(m.P, 10.0, 0.0, 0.0, 0.0, 0.0, false);
	walk.Pose(b);
	float moved = 0.0f;
	for (int leg = 0; leg < 4; ++leg) {
		moved = std::max({ moved, std::fabs(a.FootX[leg] - b.FootX[leg]), std::fabs(a.FootLift[leg] - b.FootLift[leg]) });
	}
	Check(moved < 1.0e-5f && a.Heave == b.Heave, "a pause holds it");
	for (int i = 1; i <= 40; ++i) walk.Advance(m.P, 10.0 + 0.5 * i, 0.0, 0.02 * i, 16.0, 0.0, true);
	walk.Pose(b);
	moved = 0.0f;
	for (int leg = 0; leg < 4; ++leg) {
		moved = std::max(moved, walk.Feet[leg].Down ? std::hypot(a.FootX[leg] - b.FootX[leg], a.FootY[leg] - b.FootY[leg]) : 0.0f);
	}
	Check(moved < 1.0e-3f, "carried through the air it holds its legs still");
	walk.Advance(m.P, 500.0, 300.0, 1.0, 16.0, 0.0, false);
	Check(walk.Feet[0].Down && walk.Feet[1].Down && walk.Feet[2].Down && walk.Feet[3].Down, "set down elsewhere it stands on its feet");

	// Idle steps in place.
	for (int i = 0; i < 400; ++i) walk.Advance(m.P, 500.0, 300.0, 1.0, 16.0, 0.01, false);
	Check(std::fabs(walk.Sway[1]) > 0.02 && walk.X == 500.0, "an idle animation steps on the spot");

	// The shot: rails back, body tipped, feet still.
	MammothPoseInput still, shot;
	walk.Reset(m.P, 0.0, 0.0, 0.0);
	walk.Pose(still);
	shot = still;
	shot.Recoil[0] = 1.0f;
	shot.Kick = 1.0f;
	Mat34 w0[MN_COUNT], w1[MN_COUNT];
	Evaluate_Mammoth_Nodes(m.P, MAMMOTH_PARENTS, still, w0);
	Evaluate_Mammoth_Nodes(m.P, MAMMOTH_PARENTS, shot, w1);
	Check(w1[MN_RAIL_L].M[3] < w0[MN_RAIL_L].M[3] - 0.9f * MAMMOTH_RECOIL && w1[MN_RAIL_R].M[3] > w0[MN_RAIL_R].M[3] - 2.0f, "the gun that fires runs back");
	Check(w1[MN_BODY].M[8] > w0[MN_BODY].M[8] + 0.02f, "the body tips up");
	float feet = 0.0f;
	for (int leg = 0; leg < 4; ++leg) {
		int const foot = MN_LEGS + 3 * leg + 2;
		feet = std::max(feet, Apart({ w0[foot].M[3], w0[foot].M[7], w0[foot].M[11] }, { w1[foot].M[3], w1[foot].M[7], w1[foot].M[11] }));
	}
	Check(feet < 1.0e-3f, "the feet do not move for it");

	// On a slope, level hull: every sole lies on the ground.
	for (int dir = 0; dir < 8; ++dir) {
		float const climb = 0.40625f;		// A level of height over a cell.
		float const at = PI_F * float(dir) / 4.0f;
		MammothPoseInput slope = still;
		float const len = std::sqrt(1.0f + climb * climb);
		slope.Slope[0] = -climb * std::cos(at) / len;
		slope.Slope[1] = -climb * std::sin(at) / len;
		slope.Slope[2] = 1.0f / len;
		Mat34 w[MN_COUNT];
		Evaluate_Mammoth_Nodes(m.P, MAMMOTH_PARENTS, slope, w);
		float off = 0.0f, open = 0.0f;
		for (int leg = 0; leg < 4; ++leg) {
			int const foot = MN_LEGS + 3 * leg + 2;
			for (float end : { -5.0f, 0.0f, 5.0f }) {
				Point const sole = Apply(w[foot], end, 0.0f, -0.85f);
				off = std::max(off, std::fabs(sole.Z - climb * (std::cos(at) * sole.X + std::sin(at) * sole.Y)));
			}
			for (int part = 0; part < 3; ++part) {
				int const n = MN_LEGS + 3 * leg + part;
				Point const joint = Apply(w[MAMMOTH_PARENTS[n]], m.P[n][0], m.P[n][1], m.P[n][2]);
				open = std::max(open, Apart(joint, { w[n].M[3], w[n].M[7], w[n].M[11] }));
			}
		}
		Check(off < 0.45f && open < 1.0e-3f, "on a slope its feet stand on the ground");
		if (dir % 2 == 0) {
			std::printf("Mammoth on a slope to %3d deg: soles off the ground %.2f, body height %.2f\n", dir * 45, double(off), double(w[MN_BODY].M[11]));
		}
	}

	// Odd joints and ground give finite poses.
	unsigned seed = 99u;
	auto rnd = [&seed](float range) {
		seed = seed * 1103515245u + 12345u;
		return (float((seed >> 16) & 0x7fffu) / 16383.5f - 1.0f) * range;
	};
	bool ok = true;
	for (int i = 0; i < 4000 && ok; ++i) {
		MammothCase odd = Make_Mammoth(1.0f);
		for (auto & p : odd.P) {
			for (float & v : p) {
				v = (i % 5 == 0) ? 0.0f : v + rnd(i % 3 == 0 ? 20.0f : 3.0f);
			}
		}
		MammothWalk w;
		MammothPoseInput in;
		for (int k = 0; k < 20; ++k) w.Advance(odd.P, rnd(20.0f), rnd(20.0f), rnd(4.0f), 16.0 + double(rnd(16.0f)), 0.0, k % 7 == 3);
		w.Pose(in);
		in.Slope[0] = rnd(1.0f);
		in.Slope[1] = rnd(1.0f);
		in.Slope[2] = rnd(1.0f);
		Mat34 out[MN_COUNT];
		Evaluate_Mammoth_Nodes(odd.P, MAMMOTH_PARENTS, in, out);
		for (Mat34 const & node : out) {
			for (float v : node.M) {
				ok = ok && std::isfinite(v);
			}
		}
	}
	Check(ok, "odd joints and ground give finite poses");
}

// The Reaper's joints, as tools/vehicle_3d/reaper/walk.py places them.
struct ReaperCase
{
	float P[RN_COUNT][3];
};

ReaperCase Make_Reaper(float scale)
{
	float const body[4][3] = { { 0.0f, 0.0f, 0.0f }, { 0.1f, 0.0f, 12.0f }, { 0.7f, 5.72f, 8.43f }, { 0.7f, -5.72f, 8.43f } };
	float const leg[3][3] = { { 2.12132f, 2.12132f, 6.33f }, { 3.23333f, 3.23333f, -2.64f }, { 0.66978f, 0.66978f, 7.13742f } };
	ReaperCase r = {};
	for (int n = 0; n < RN_COUNT; ++n) {
		bool const limb = n >= RN_LEGS;
		int const side = (n - RN_LEGS) / 3;
		float const * const from = limb ? leg[(n - RN_LEGS) % 3] : body[n];
		r.P[n][0] = scale * ((limb && side >= 2) ? -from[0] : from[0]);
		r.P[n][1] = scale * ((limb && (side & 1) != 0) ? -from[1] : from[1]);
		r.P[n][2] = scale * from[2];
	}
	return r;
}

// Where the tip of a leg is on its shin: the machine stands with it on the diagonal, and its nodes unturned.
Point Reaper_Tip(ReaperCase const & r, int leg)
{
	float const out = REAPER_STAND * INV_SQRT2 * Reaper_Scale(r.P);
	int const hip = RN_LEGS + 3 * leg;
	Point tip = { (leg < 2) ? out : -out, ((leg & 1) == 0) ? out : -out, 0.0f };
	for (int part = 0; part < 3; ++part) {
		tip.X -= r.P[hip + part][0];
		tip.Y -= r.P[hip + part][1];
		tip.Z -= r.P[hip + part][2];
	}
	return tip;
}

float const LEVEL_GROUND[3] = { 0.0f, 0.0f, 1.0f };

// What a machine that walks over a plane showed in its pictures.
struct ReaperWatch
{
	float Off = 0.0f;			// The most a standing foot's tip was off the place it stands on.
	double Slide = 0.0;			// The most that place moved while it stood.
	float Open = 0.0f;			// The widest open joint.
	float Knee = 1.0e9f;		// The least a knee stood over the line from its pin to the tip.
	float Under = 0.0f;			// How far a tip went below the ground.
	float Step = 0.0f;			// The most a tip moved between two pictures.
	int Least = 4;				// Fewest feet on the ground.
	int Strikes = 0;
	bool Finite = true;
	Point Tips[4] = {};			// In the last picture.
	bool Seen = false;
	bool Down[4] = {};
	double At[4][2] = {};

	void Look(ReaperCase const & r, ReaperWalk const & walk, float const (&up)[3] = LEVEL_GROUND)
	{
		auto const ground = [&up](double x, double y) { return -(double(up[0]) * x + double(up[1]) * y) / double(up[2]); };
		ReaperPoseInput in;
		walk.Pose(in);
		in.Hull = Multiply(Mat34::Translation(float(walk.X), float(walk.Y), float(ground(walk.X, walk.Y))), Mat34::RotZ(float(walk.Yaw)));
		float const c = float(std::cos(walk.Yaw));
		float const s = float(std::sin(walk.Yaw));
		in.Slope[0] = c * up[0] + s * up[1];
		in.Slope[1] = -s * up[0] + c * up[1];
		in.Slope[2] = up[2];
		for (int leg = 0; leg < 4; ++leg) {
			in.FootGround[leg] = -(in.Slope[0] * in.FootX[leg] + in.Slope[1] * in.FootY[leg]) / in.Slope[2];
		}
		Mat34 w[RN_COUNT];
		Evaluate_Reaper_Nodes(r.P, in, w);
		for (int n = 0; n < RN_COUNT; ++n) {
			for (float v : w[n].M) {
				Finite = Finite && std::isfinite(v);
			}
			if (n > 0) {
				Point const joint = Apply(w[REAPER_PARENTS[n]], r.P[n][0], r.P[n][1], r.P[n][2]);
				Open = std::max(Open, Apart(joint, { w[n].M[3], w[n].M[7], w[n].M[11] }));
			}
		}
		int down = 0;
		for (int leg = 0; leg < 4; ++leg) {
			int const shin = RN_LEGS + 3 * leg + 2;
			ReaperWalk::Foot const & foot = walk.Feet[leg];
			Point const end = Reaper_Tip(r, leg);
			Point const tip = Apply(w[shin], end.X, end.Y, end.Z);
			if (foot.Down) {
				down++;
				Off = std::max(Off, Apart(tip, { float(foot.X), float(foot.Y), float(ground(foot.X, foot.Y)) }));
				if (Seen && Down[leg]) {
					Slide = std::max(Slide, std::hypot(foot.X - At[leg][0], foot.Y - At[leg][1]));
				} else {
					Strikes++;
				}
			}
			Under = std::max(Under, float(ground(tip.X, tip.Y)) - tip.Z);
			if (Seen) {
				Step = std::max(Step, Apart(tip, Tips[leg]));
			}
			float const pin[3] = { w[shin - 1].M[3], w[shin - 1].M[7], w[shin - 1].M[11] };
			float const way[3] = { tip.X - pin[0], tip.Y - pin[1], tip.Z - pin[2] };
			float const knee[3] = { w[shin].M[3] - pin[0], w[shin].M[7] - pin[1], w[shin].M[11] - pin[2] };
			float const share = (knee[0] * way[0] + knee[1] * way[1] + knee[2] * way[2]) / std::max(way[0] * way[0] + way[1] * way[1] + way[2] * way[2], 1.0e-6f);
			Knee = std::min(Knee, knee[2] - share * way[2]);
			Tips[leg] = tip;
			Down[leg] = foot.Down;
			At[leg][0] = foot.X;
			At[leg][1] = foot.Y;
		}
		Least = std::min(Least, down);
		Seen = true;
	}
};

// Walks it along as it is drawn: the speed a millisecond and the game's own heading given by the time, one picture every step ms.
template<class OrderAt>
ReaperWatch Prowl(ReaperCase const & r, double step_ms, double total_ms, OrderAt order, ReaperWalk & walk, float const (&up)[3] = LEVEL_GROUND)
{
	ReaperWatch watch;
	double x = 40.0, y = -25.0, forward = 0.0, heading = 0.0;
	order(0.0, forward, heading);
	double yaw = heading;
	walk.Reset(r.P, x, y, yaw);
	for (double t = 0.0; t < total_ms; t += step_ms) {
		order(t, forward, heading);
		x += std::cos(heading) * forward * step_ms;
		y += std::sin(heading) * forward * step_ms;
		yaw = Reaper_Turn(yaw, heading, step_ms);
		walk.Advance(r.P, x, y, yaw, step_ms, 0.0, REAPER_STANDS, double(up[2]));
		watch.Look(r, walk, up);
	}
	return watch;
}

void Test_Reaper(void)
{
	// The nodes: its own rig, though the root has the vehicles' name.
	char const * names[RN_COUNT];
	int parents[RN_COUNT];
	std::copy(REAPER_NODES, REAPER_NODES + RN_COUNT, names);
	std::copy(REAPER_PARENTS, REAPER_PARENTS + RN_COUNT, parents);
	auto const name = [&names](int n) { return names[n]; };
	Check(Find_Rig(RN_COUNT, parents, name) == RIG_REAPER, "sixteen named nodes are the Reaper");
	parents[RN_ARM_L] = RN_HULL;
	Check(Find_Rig(RN_COUNT, parents, name) == RIG_VEHICLE, "with an arm on the hull they are a vehicle");
	parents[RN_ARM_L] = RN_TORSO;
	names[RN_LEGS] = "leg";
	Check(Find_Rig(RN_COUNT, parents, name) == RIG_VEHICLE && !Is_Walker(RIG_REAPER) && std::strcmp(Rig_Name(RIG_REAPER), "Reaper") == 0, "nor is another name the Reaper's");

	double const pace = 1.697 * 15.0 / 1000.0;		// Speed 5, in mesh units a millisecond.
	for (float scale : { 1.0f, 1.3f }) {
		ReaperCase const r = Make_Reaper(scale);
		Mat34 w[RN_COUNT];
		Evaluate_Reaper_Nodes(r.P, ReaperPoseInput(), w);
		float worst = 0.0f;
		float at[RN_COUNT][3] = {};
		for (int n = 0; n < RN_COUNT; ++n) {
			for (int k = 0; k < 3; ++k) {
				at[n][k] = r.P[n][k] + ((n > 0) ? at[REAPER_PARENTS[n]][k] : 0.0f);
				worst = std::max(worst, std::fabs(w[n].M[k * 4 + 3] - at[n][k]));
				for (int j = 0; j < 3; ++j) {
					worst = std::max(worst, std::fabs(w[n].M[k * 4 + j] - ((j == k) ? 1.0f : 0.0f)));
				}
			}
		}
		Check(worst < 1.0e-3f, "it stands as it was built");

		for (double share : { 0.4, 1.0, 1.8 }) {
			ReaperWalk walk;
			double const speed = pace * share * double(scale);
			ReaperWatch const seen = Prowl(r, 16.0, 8000.0, [speed](double, double & forward, double & heading) { forward = speed; heading = 0.7; }, walk);
			Check(seen.Off < 0.05f && seen.Slide == 0.0, "a planted foot stays where it is at any speed");
			Check(seen.Finite && seen.Open < 1.0e-3f && seen.Under < 0.05f && seen.Least >= 2 && seen.Strikes > 12, "a walk on whole legs, over the ground, two feet on it");
			Check(seen.Knee > 1.5f * scale, "every knee stays up");
		}
	}

	// The numbers of walk.py.
	ReaperCase const r = Make_Reaper(1.0f);
	{
		ReaperPoseInput in;
		in.Phase = 0.25f;
		in.Walk = 1.0f;
		in.Aim = 0.3f;
		in.Recoil[0] = 1.0f;
		in.HasFeet = true;
		float const feet[4][3] = { { 13.872f, 14.2f, 0.0f }, { 16.6636f, -17.3088f, 4.7383f }, { -17.3327f, 17.0901f, 4.5941f }, { -13.865f, -14.2f, 0.0f } };
		for (int leg = 0; leg < 4; ++leg) {
			in.FootX[leg] = feet[leg][0];
			in.FootY[leg] = feet[leg][1];
			in.FootLift[leg] = feet[leg][2];
		}
		Mat34 w[RN_COUNT];
		Evaluate_Reaper_Nodes(r.P, in, w);
		Check(Apart(Apply(w[RN_ARM_L], 9.19f, 7.48f, -7.8f), { 12.173f, 13.346f, 18.271f }) < 0.01f
			&& Apart(Apply(w[RN_ARM_R], 9.19f, -7.48f, -7.8f), { 11.507f, -13.068f, 16.244f }) < 0.01f, "walking, aiming and firing its arms are where walk.py has them");
		Check(Apart(Apply(w[RN_LEGS + 2], 0.0f, 0.0f, 0.0f), { 7.785f, 8.088f, 10.632f }) < 0.01f
			&& Apart(Apply(w[RN_LEGS + 11], 0.0f, 0.0f, 0.0f), { -7.942f, -7.963f, 10.652f }) < 0.01f
			&& Apart(Apply(w[RN_HULL], 0.0f, 0.0f, 0.0f), { -0.175f, 0.104f, 0.274f }) < 0.01f, "and its knees and its hull");

		ReaperPoseInput leap;
		leap.Crouch = 0.5f;
		leap.Air = 0.6f;
		leap.Leap = 0.3f;
		Evaluate_Reaper_Nodes(r.P, leap, w);
		Check(Apart(Apply(w[RN_ARM_L], 9.19f, 7.48f, -7.8f), { 9.552f, 13.2f, 10.388f }) < 0.01f
			&& Apart(Apply(w[RN_LEGS + 2], 0.0f, 0.0f, 0.0f), { 5.475f, 6.143f, 11.797f }) < 0.01f
			&& Apart(Apply(w[RN_LEGS + 11], 0.0f, 0.0f, 0.0f), { -8.52f, -6.484f, 10.122f }) < 0.01f, "so it is in a leap");

		// The arm that fires is thrown up, the other hardly moves.
		ReaperPoseInput shot;
		shot.Recoil[1] = 1.0f;
		Mat34 rest[RN_COUNT];
		Evaluate_Reaper_Nodes(r.P, ReaperPoseInput(), rest);
		Evaluate_Reaper_Nodes(r.P, shot, w);
		float const left = Apply(w[RN_ARM_L], 9.19f, 7.48f, -7.8f).Z - Apply(rest[RN_ARM_L], 9.19f, 7.48f, -7.8f).Z;
		float const right = Apply(w[RN_ARM_R], 9.19f, -7.48f, -7.8f).Z - Apply(rest[RN_ARM_R], 9.19f, -7.48f, -7.8f).Z;
		Check(right > 1.5f && right > 3.0f * std::fabs(left), "the arm that fires is thrown up");
	}

	// Backward, on the spot, in a bend, under orders that turn it at once, and at other picture rates.
	{
		ReaperWalk walk;
		auto const good = [](ReaperWatch const & seen) {
			return seen.Off < 0.05f && seen.Slide == 0.0 && seen.Finite && seen.Open < 1.0e-3f && seen.Under < 0.05f && seen.Least >= 2 && seen.Knee > 1.0f;
		};
		Check(good(Prowl(r, 16.0, 8000.0, [pace](double, double & forward, double & heading) { forward = -pace; heading = 0.7; }, walk)), "backward");
		ReaperWatch const spot = Prowl(r, 16.0, 8000.0, [](double t, double & forward, double & heading) { forward = 0.0; heading = 0.0018 * t; }, walk);
		Check(good(spot) && spot.Strikes > 20, "turning on the spot it steps");
		Check(good(Prowl(r, 16.0, 8000.0, [](double t, double & forward, double & heading) { forward = 0.0; heading = -0.004 * t; }, walk)), "and quickly the other way");
		Check(good(Prowl(r, 16.0, 8000.0, [pace](double t, double & forward, double & heading) { forward = pace; heading = 0.0012 * t; }, walk)), "in a bend");
		ReaperWatch const ordered = Prowl(r, 16.0, 14000.0, [pace](double t, double & forward, double & heading) {
			static int const EIGHTHS[10] = { 0, 1, 3, -1, 4, 2, -3, 0, 2, -2 };
			int const order = int(t / 700.0);
			forward = (order % 4 == 3) ? 0.0 : pace;
			heading = 0.25 * double(PI_F) * double(EIGHTHS[order % 10]);
		}, walk);
		Check(good(ordered) && ordered.Step < 12.0f, "under one order after the other");
		for (double step_ms : { 66.7, 33.3, 7.0 }) {
			Check(good(Prowl(r, step_ms, 4000.0, [pace](double, double & forward, double & heading) { forward = pace; heading = 0.7; }, walk)), "at any picture rate");
		}

		Prowl(r, 16.0, 5000.0, [pace](double t, double & forward, double & heading) { forward = (t < 1300.0) ? pace : 0.0; heading = 0.7; }, walk);
		bool home = walk.Run == 0.0;
		for (int leg = 0; leg < 4; ++leg) {
			home = home && walk.Feet[leg].Down && walk.Astray(leg, 0.0) <= REAPER_ASTRAY;
		}
		Check(home, "stopped, it soon stands on its own four places");
	}

	// It stands, and nothing moves but its breath; in a pause not even that.
	{
		ReaperWalk walk;
		ReaperWatch const seen = Prowl(r, 16.0, 1000.0, [](double, double & forward, double & heading) { forward = 0.0; heading = 0.7; }, walk);
		Check(seen.Finite && seen.Off < 0.05f && seen.Step < 0.01f && seen.Strikes == 4 && walk.Run == 0.0, "at no speed its feet stand");

		Prowl(r, 16.0, 1000.0, [pace](double, double & forward, double & heading) { forward = pace; heading = 0.7; }, walk);
		walk.Advance(r.P, walk.X, walk.Y, walk.Yaw, 0.0, 0.0, REAPER_STANDS);
		ReaperPoseInput a, b;
		walk.Pose(a);
		walk.Advance(r.P, walk.X, walk.Y, walk.Yaw, 0.0, 0.0, REAPER_STANDS);
		walk.Pose(b);
		Check(a.Phase == b.Phase && a.Walk == b.Walk && a.Breath == b.Breath && std::equal(a.FootX, a.FootX + 4, b.FootX) && std::equal(a.FootLift, a.FootLift + 4, b.FootLift), "a pause holds the picture");

		// Without power a foot in the air comes down, and none goes home.
		ReaperWalk limp = walk;
		double const breath = limp.Breath;
		for (int k = 0; k < 120; ++k) {
			limp.Advance(r.P, walk.X, walk.Y, walk.Yaw, 16.0, 0.0, REAPER_LIMP);
		}
		double const phase = limp.Phase;
		bool down = true;
		double astray = 0.0;
		for (int leg = 0; leg < 4; ++leg) {
			down = down && limp.Feet[leg].Down;
			astray = std::max(astray, limp.Astray(leg, 0.0));
		}
		limp.Advance(r.P, walk.X, walk.Y, walk.Yaw, 16.0, 0.0, REAPER_LIMP);
		Check(down && astray > REAPER_ASTRAY && limp.Phase == phase && limp.Breath == breath, "without power it stands as it was caught");

		// An idle animation has it step on the spot, and it ends where it began.
		ReaperWalk idle;
		idle.Reset(r.P, 5.0, 6.0, 0.3);
		ReaperWatch steps;
		for (int k = 0; k < 400; ++k) {
			idle.Advance(r.P, 5.0, 6.0, 0.3, 16.0, (k < 100) ? 0.02 : 0.0, REAPER_STANDS);
			steps.Look(r, idle);
		}
		Check(steps.Strikes >= 8 && steps.Off < 0.05f && steps.Least >= 2, "it steps on the spot");
		for (int leg = 0; leg < 4; ++leg) {
			Check(idle.Feet[leg].Down && idle.Astray(leg, 0.0) <= REAPER_ASTRAY, "and stands there afterwards");
		}
	}

	// The same way gives the same pose.
	{
		ReaperWalk first, second;
		auto const order = [pace](double t, double & forward, double & heading) { forward = pace; heading = 0.0012 * t; };
		Prowl(r, 21.0, 3000.0, order, first);
		Prowl(r, 21.0, 3000.0, order, second);
		ReaperPoseInput a, b;
		first.Pose(a);
		second.Pose(b);
		Mat34 w0[RN_COUNT], w1[RN_COUNT];
		Evaluate_Reaper_Nodes(r.P, a, w0);
		Evaluate_Reaper_Nodes(r.P, b, w1);
		bool same = true;
		for (int n = 0; n < RN_COUNT; ++n) {
			same = same && std::equal(w0[n].M, w0[n].M + 12, w1[n].M);
		}
		Check(same, "the same way gives the same pose");
	}

	// Up, down and across the steepest ramp of the maps.
	{
		float const rise = 0.40625f;
		float const length = std::sqrt(1.0f + rise * rise);
		float const up[3] = { -rise / length, 0.0f, 1.0f / length };
		for (int eighth = 0; eighth < 8; ++eighth) {
			ReaperWalk walk;
			double const way = 0.25 * double(PI_F) * eighth;
			ReaperWatch const seen = Prowl(r, 16.0, 3000.0, [pace, way](double, double & forward, double & heading) { forward = 0.93 * pace; heading = way; }, walk, up);
			Check(seen.Off < 0.05f && seen.Slide == 0.0 && seen.Under < 0.05f && seen.Least >= 2, "on a slope its feet stand on the ground");
			Check(seen.Open < 1.0e-3f && seen.Knee > 0.5f, "and its legs are whole");
		}
	}

	// A leap as leapfx.h hands it over: fifteen ticks down, twenty-two through the air on to a cliff of forty, and the landing.
	{
		double const tick = 1000.0 / 15.0;
		double const step_ms = 1000.0 / 60.0;
		float const lead = 15.0f;
		float const air = 22.0f;
		ReaperWalk walk;
		walk.Reset(r.P, 0.0, 0.0, 0.0);
		Point before[4] = {};
		float step = 0.0f, under = 0.0f, tucked = 1.0e9f;
		float low = 1.0e9f;
		bool begun = false, finite = true;
		for (double t = 0.0; t < double(lead + air + 45.0f) * tick; t += step_ms) {
			float const ticks = float(t / tick);
			float const flown = std::clamp((ticks - lead) / air, 0.0f, 1.0f);
			float const x = 60.0f * flown;
			float const z = 40.0f * flown + 120.0f * flown * (1.0f - flown);
			float const ground = (x >= 30.0f) ? 40.0f : 0.0f;
			LeapFXMath::Legs const legs = (ticks < lead + air) ? LeapFXMath::Spring_Legs(ticks, int(lead), int(air)) : LeapFXMath::Spring_Legs_Land(ticks - lead - air, 1.0f);
			ReaperHold const hold = (legs.Flies && legs.Air < 1.0f) ? REAPER_HANGS : ((legs.Air > 0.5f) ? REAPER_LEAPS : REAPER_STANDS);
			walk.Advance(r.P, double(x), 0.0, 0.0, step_ms, 0.0, hold);
			ReaperPoseInput in;
			walk.Pose(in);
			in.Crouch = legs.Crouch;
			in.Air = legs.Air;
			in.Leap = legs.Leap;
			in.Floor = legs.Flies ? std::min(ground - z, 0.0f) : 0.0f;
			in.Hull = Mat34::Translation(x, 0.0f, z);
			for (float & foot : in.FootGround) {
				foot = legs.Flies ? -std::min(z, 9.0f) : 0.0f;
			}
			Mat34 w[RN_COUNT];
			Evaluate_Reaper_Nodes(r.P, in, w);
			for (int leg = 0; leg < 4; ++leg) {
				Point const end = Reaper_Tip(r, leg);
				Point const tip = Apply(w[RN_LEGS + 3 * leg + 2], end.X, end.Y, end.Z);
				finite = finite && std::isfinite(tip.X + tip.Y + tip.Z);
				step = begun ? std::max(step, Apart(tip, before[leg])) : step;
				before[leg] = tip;
				if (x < 20.0f || x > 40.0f) {
					under = std::max(under, ground - tip.Z);
				}
				if (flown > 0.4f && flown < 0.6f) {
					tucked = std::min(tucked, tip.Z - z);
				}
			}
			low = (ticks < lead) ? std::min(low, w[RN_HULL].M[11]) : low;
			begun = true;
		}
		Check(finite && step < 5.0f, "no foot jumps in a leap");
		Check(under < 0.05f, "none goes through the ground");
		Check(low < -1.9f && low > -2.4f, "it crouches before it goes");
		Check(tucked > 1.0f, "in the air it draws its feet up");
		bool home = true;
		for (int leg = 0; leg < 4; ++leg) {
			home = home && walk.Feet[leg].Down && walk.Astray(leg, 0.0) <= REAPER_ASTRAY;
		}
		Check(home, "after the landing it stands on its four places");
	}

	// The game turns it at once, the eye sees it turn: the short way round, no faster than its rate, and it arrives.
	for (double to : { 0.785, 3.1, -3.1, 6.0 }) {
		double yaw = 0.2;
		double left = std::fabs(std::remainder(to - yaw, 2.0 * double(PI_F)));
		bool nearer = true;
		for (int k = 0; k < 120; ++k) {
			double const next = Reaper_Turn(yaw, to, 16.0);
			double const now = std::fabs(std::remainder(to - next, 2.0 * double(PI_F)));
			nearer = nearer && now <= left + 1.0e-12 && std::fabs(next - yaw) <= 16.0 * REAPER_TURN + 1.0e-9;
			yaw = next;
			left = now;
		}
		Check(nearer && left < 0.001, "it turns the short way to its heading");
		Check(Reaper_Turn(0.2, to, 0.0) == 0.2, "and not in a pause");
	}

	// Its rockets and its web leave the same arms at two places.
	MuzzlePlace const * const rockets = Find_Muzzle("REAPER", false, 0);
	MuzzlePlace const * const web = Find_Muzzle("REAPER", false, 1);
	Check(rockets != nullptr && web != nullptr && rockets != web && Find_Muzzle("REAPER", true, 0) == nullptr, "each weapon has its muzzle");
	if (rockets != nullptr && web != nullptr) {
		unsigned shot = 0u;
		Check(Muzzle_Side(*rockets, 0, 7u, shot) == 0 && Muzzle_Side(*rockets, 1, 7u, shot) == 1, "a burst of two rockets leaves both arms");
		Check(Muzzle_Side(*web, 0, 0u, shot) == 0 && Muzzle_Side(*web, 0, 1u, shot) == 1, "single webs leave them in turn");
	}

	// Whatever it is given, the pose is one.
	unsigned seed = 7u;
	auto const rnd = [&seed](float most) {
		seed = seed * 1664525u + 1013904223u;
		return most * (float(seed >> 8) / 8388608.0f - 1.0f);
	};
	bool ok = true;
	for (int i = 0; i < 3000 && ok; ++i) {
		ReaperCase odd = Make_Reaper(1.0f);
		for (auto & p : odd.P) {
			for (float & v : p) {
				v = (i % 5 == 0) ? 0.0f : v + rnd(i % 3 == 0 ? 20.0f : 3.0f);
			}
		}
		ReaperWalk walk;
		for (int k = 0; k < 20; ++k) {
			walk.Advance(odd.P, double(rnd(20.0f)), double(rnd(20.0f)), double(rnd(4.0f)), 16.0 + double(rnd(16.0f)), (k % 5 == 0) ? 0.1 : 0.0, ReaperHold(k % 4), double(rnd(1.0f)));
		}
		ReaperPoseInput in;
		walk.Pose(in);
		in.Aim = rnd(2.0f);
		in.Crouch = rnd(2.0f);
		in.Air = rnd(2.0f);
		in.Leap = rnd(2.0f);
		for (float & v : in.Slope) {
			v = rnd(1.0f);
		}
		for (float & v : in.FootGround) {
			v = rnd(30.0f);
		}
		Mat34 out[RN_COUNT];
		Evaluate_Reaper_Nodes(odd.P, in, out);
		for (Mat34 const & node : out) {
			for (float v : node.M) {
				ok = ok && std::isfinite(v);
			}
		}
	}
	Check(ok, "odd joints and ground give finite poses");
}

// Where the shots leave the finished models, and how their pictures join the true path.
void Test_Muzzles(void)
{
	Check(Find_Muzzle("APC", false) == nullptr && Find_Muzzle("HVR", true) == nullptr, "what has no gun has no muzzle");
	for (MuzzlePlace const & place : MUZZLE_PLACES) {
		Check(Find_Muzzle(place.Model, place.Railgun, std::max(place.Slot, 0)) == &place, "each gun is found by its machine");
		unsigned const tubes = unsigned(place.Across * place.Up);
		float seen[16][3] = {};
		for (unsigned shot = 0; shot < tubes; ++shot) {
			float right[3];
			Muzzle_Point(place, 0, shot, seen[shot]);
			Muzzle_Point(place, 1, shot, right);
			// The Tick Tank has one gun for both.
			float const across = (place.Y[0] == place.Y[1]) ? right[1] : -right[1];
			Check(right[0] == seen[shot][0] && Near(across, seen[shot][1]) && right[2] == seen[shot][2], "the right side mirrors the left");
			for (unsigned before = 0; before < shot; ++before) {
				Check(std::fabs(seen[shot][1] - seen[before][1]) + std::fabs(seen[shot][2] - seen[before][2]) > 1.0f, "every tube has its turn");
			}
		}
		float again[3];
		Muzzle_Point(place, 0, tubes, again);
		Check(std::equal(again, again + 3, seen[0]), "and then the first once more");
	}

	MuzzlePlace const * const nose = Find_Muzzle("HMEC", false, 3);
	MuzzlePlace const * const missiles = Find_Muzzle("HMEC", false, 0);
	Check(nose != nullptr && missiles != nullptr && nose != missiles && std::strcmp(nose->Node[0], "head") == 0, "the Mk. II's small gun is not one of its missile tubes");

	// A machine that was not drawn: hull to the left, turret straight on, as the drawn one would have it.
	int const parents[] = { -1, 0, 1 };
	float const pivots[][3] = { { 0.0f, 0.0f, 1.0f }, { -2.0f, 0.0f, 9.0f }, { 5.0f, 0.0f, 2.0f } };
	float const tip[3] = { 10.0f, 1.0f, 0.0f };
	float at[3];
	float const quarter = std::acos(0.0f);
	Standing_Point(2, 1, parents, pivots, quarter, -quarter, tip, at);
	Check(Near(at[0], 15.0f) && Near(at[1], -1.0f) && Near(at[2], 12.0f), "a muzzle on a turned turret is where the turret points");
	Standing_Point(2, -1, parents, pivots, quarter, -quarter, tip, at);
	Check(Near(at[0], -1.0f) && Near(at[1], 13.0f) && Near(at[2], 12.0f), "and without a turret where the hull points");

	Check(Shift_Left(0.0, 700.0) == 1.0f && Shift_Left(700.0, 700.0) == 0.0f && Shift_Left(9000.0, 700.0) == 0.0f && Shift_Left(0.0, 0.0) == 0.0f, "a shot starts at the muzzle and ends on its true path");
	float worst = 0.0f;
	for (int k = 1; k <= 100; ++k) {
		float const step = Shift_Left(7.0 * (k - 1), 700.0) - Shift_Left(7.0 * k, 700.0);
		Check(step >= 0.0f, "it never swings back");
		worst = std::max(worst, step);
	}
	Check(worst < 0.0151f, "and joins it without a jump");
}

// The camera zoom sorts by the depth toward the viewer (vs_gpumesh.sc), the 1x picture by the height over the pixel's ground row: one key, for a machine as for the flames at its muzzles.
void Test_Zoom_Depth(void)
{
	float const base = float(0x8000 - 94);
	float worst = 0.0f;
	for (int k = 0; k < 200; ++k) {
		float const at[3] = { 40.0f * std::sin(1.7f * float(k)), 40.0f * std::sin(2.9f * float(k) + 1.0f), 25.0f + 25.0f * std::sin(0.7f * float(k)) };
		float dir[3] = { std::sin(0.31f * float(k)), std::cos(0.31f * float(k)), 0.4f * std::sin(0.11f * float(k)) };
		float const length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		std::for_each(dir, dir + 3, [&](float & v) { v /= length; });
		auto const toward = [](float const v[3]) { return -0.8660254f * INV_SQRT2 * (v[1] - v[0]) + 0.5f * v[2]; };
		GpuMuzzleFlash f;
		GpuMuzzle_Place(f, 700.0f, 310.0f, base, at, dir);
		worst = std::max(worst, std::fabs(f.Key - (base - 310.0f - 2.0f - 0.57735027f * toward(at))));
		worst = std::max(worst, std::fabs(f.KeyStep + 0.57735027f * toward(dir)));
	}
	Check(worst < 0.02f, "the zoomed picture keeps the order of the 1x picture");
}

// A Carryall over its load or over the machine it takes up: nothing of either comes through it, and the ground hides neither.
void Test_Stacked(void)
{
	// Where a line of sight y pixels above the draw point meets a height: how far toward the viewer that is, and its nearness (vs_gpumesh.sc).
	struct Sight { float Toward, Vz; };
	auto const sight = [](float y, float z) {
		float const toward = (0.8660254f * z - y) * 2.0f;
		return Sight{ toward, 0.8660254f * toward + 0.5f * z };
	};
	auto const nearness = [](Stacked const & s, float y, float vz) { return 0.57735027f * vz + Stacked_Nearer(s, -y, vz); };

	float gap = 1.0e9f, bent = 1.0e9f, clear = 1.0e9f, before = 1.0e9f;
	for (float over : { 0.0f, 11.0f, 20.0f, 40.0f, 80.0f }) {		// 0: it hangs on the carrier, under whose draw point it is drawn.
		for (float height : { 11.0f, 30.0f, 100.0f }) {
			Stacked under, carrier;
			under.Weight = carrier.Weight = 1.0f;
			under.Step = STACK_UNDER;
			float const above = (over > 0.0f) ? over : STACK_DROP;
			if (over <= 0.0f) {
				under = Stack_Load(height);
			}
			carrier.Step = (over > 0.0f) ? Stack_Over(over) : STACK_OVER;
			carrier.Height = (over > 0.0f) ? over : height;
			for (float row = -40.0f; row <= 80.0f; row += 1.0f) {		// Above the draw point of what is under it.
				float low = 1.0e9f, high = -1.0e9f, own = 1.0e9f;
				for (float z = -7.0f; z <= 24.0f; z += 0.5f) {			// The Carryall's own heights, pitched, and its length.
					Sight const at = sight(row - above, z);
					if (std::fabs(at.Toward) <= 30.0f) {
						low = std::min(low, nearness(carrier, row - above, at.Vz));
						own = std::min(own, 0.57735027f * at.Vz);
					}
				}
				for (float z = 0.0f; z <= 61.0f; z += 0.5f) {			// A Titan's.
					Sight const at = sight(row, z);
					if (std::fabs(at.Toward) <= 36.0f) {
						float const near_side = nearness(under, row, at.Vz);
						high = std::max(high, near_side);
						clear = std::min(clear, near_side + Stacked_Clear(under, -row) + row + ((over > 0.0f) ? 0.0f : height));		// The ground's row in this pixel is its nearness.
					}
				}
				if (low < 1.0e8f && high > -1.0e8f) {
					// The height is in the carrier's own depth on the way down; the drop is in the load's place alone, not in its depth.
					float const drop = (over > 0.0f) ? 0.0f : STACK_DROP;
					gap = std::min(gap, low - high - drop);
					bent = std::min(bent, low + Stacked_Clear(carrier, above - row) - high - Stacked_Clear(under, -row) - drop);
					before = std::min(before, own - high - drop);
				}
			}
		}
	}
	Check(gap > 1.0f, "no part of a Titan comes through the Carryall over it");
	Check(bent > 1.0f, "nor where both are kept over the ground");
	Check(clear > 0.0f, "and the ground does not hide its feet");
	Stacked const none;
	Check(before < -10.0f && Stacked_Nearer(none, 5.0f, 9.0f) == 0.0f, "any other model keeps its own depth");
	Check(Stack_Weight(0.0, 11.0f) == 1.0f && Stack_Weight(400.0, 11.0f) == 0.0f && Stack_Weight(0.0, 0.0f) == 0.0f && Stack_Weight(0.0, 101.0f) == 0.0f,
		"one that stands beside it, or flies far above, is none of its");
	std::printf("under a Carryall: %.1f rows between the two, %.1f near the ground, %.1f over it\n", gap, bent, clear);
}

// Moving the parts of a wreck.
void Test_Wreck(void)
{
	Mat34 const m = Multiply(Mat34::Translation(3.0f, -7.0f, 11.0f), Multiply(Mat34::RotZ(0.7f), Multiply(Mat34::RotY(-0.4f), Mat34::RotX(1.9f))));
	Point const back = Apply(Multiply(Rigid_Inverse(m), m), 5.0f, 6.0f, 7.0f);
	Check(Apart(back, { 5.0f, 6.0f, 7.0f }) < 1.0e-4f, "a turn and a move are undone");

	Mat34 const joint = Multiply(Mat34::Translation(4.0f, 5.0f, 6.0f), Mat34::RotY(0.3f));
	Check(Apart(Apply(Multiply(Part_Frame(m, joint, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f), joint), 1.0f, 2.0f, 3.0f), Apply(Multiply(m, joint), 1.0f, 2.0f, 3.0f)) < 1.0e-4f, "a part that does not move stays on the hull");
	Mat34 const loose = Part_Frame(m, joint, 1.0f, -2.0f, 0.5f, 10.0f, 0.0f, -3.0f);
	Check(Apart(Apply(Multiply(loose, joint), 0.0f, 0.0f, 0.0f), Apply(m, 14.0f, 5.0f, 3.0f)) < 1.0e-4f, "one that does turns about its joint");

	// The ground's plane as the shader sees it: any point, by its pixel and its height.
	float worst = 0.0f;
	for (int k = 0; k < 200; ++k) {
		auto const at = [k](int n) { return std::sin(float(k * 7 + n) * 1.7f); };
		float up[3] = { 0.4f * at(1), 0.4f * at(2), 1.0f };
		float const length = std::sqrt(up[0] * up[0] + up[1] * up[1] + 1.0f);
		for (float & v : up) {
			v /= length;
		}
		float const over = 5.0f * at(3);
		float const p[3] = { 30.0f * at(4), 30.0f * at(5), 20.0f * at(6) };
		float plane[4];
		Floor_Plane(up, over, 0.0f, plane);
		float const right = INV_SQRT2 * (p[0] + p[1]);
		float const below = 0.5f * INV_SQRT2 * (p[0] - p[1]) - SIN_60 * p[2];
		float const want = up[0] * p[0] + up[1] * p[1] + up[2] * (p[2] + over);
		worst = std::max(worst, std::fabs(plane[0] * right + plane[1] * below + plane[2] * p[2] + plane[3] - want));
	}
	Check(worst < 1.0e-4f, "a pixel and its height tell what lies under the ground");

	Check(Set_Down_Lift(-3.0f, 10.0f) == 0.0f && Set_Down_Lift(0.0f, 10.0f) == 0.0f, "a part over the ground stays where it is");
	Check(Near(Set_Down_Lift(1.0f, 20.0f), 0.45f) && Near(Set_Down_Lift(15.0f, 20.0f), 15.0f) && Near(Set_Down_Lift(4.0f, 0.0f), 4.0f), "one that leans digs in, one that has turned over does not");

	// Against the key the shader writes: the draw point's row less the pixel's, and 4/3 of the height as it shows.
	for (int k = 0; k < 50; ++k) {
		auto const at = [k](int n) { return 30.0f * std::sin(float(k * 5 + n) * 2.3f); };
		float const x = at(1), y = at(2), z = at(3);
		float const row = 0.5f * INV_SQRT2 * (x - y) - SIN_60 * z;
		worst = std::max(worst, std::fabs(Key_Front(x, y, z) - (row + LIFT_PER_WORLD_Z * z)));
	}
	Check(worst < 1.0e-4f, "the near side of a model is as near as the shader draws it");
}

// The jets of a flier: each comes into sight at the lower edge of its own ring, behind the ring's near wall, however the machine stands.
void Test_Lift_Jets(void)
{
	float const RADIUS = 3.3f, EDGE = 6.4f, HUB = 9.0f, TOP = 10.5f;
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const fans[2] = { v.Node("fan_l", hull, -7.0f, 6.8f, HUB), v.Node("fan_r", hull, -7.0f, -6.8f, HUB) };
	int const tail = v.Node("fan_tail", hull, -18.0f, 0.0f, 12.0f);
	v.Vert(tail, 2.0f, 0.0f, 0.0f);
	for (int f = 0; f < 2; ++f) {
		for (int i = 0; i < 32; ++i) {
			float const a = 2.0f * PI_F * float(i) / 32.0f;
			v.Vert(fans[f], RADIUS * std::cos(a), RADIUS * std::sin(a), 0.0f);
			if (i / 4 == 5) {
				continue;		// The ring is open where the wing joins it.
			}
			v.Vert(hull, -7.0f + 1.06f * RADIUS * std::cos(a), (f == 0 ? 6.8f : -6.8f) + 1.06f * RADIUS * std::sin(a), (i == 9) ? 2.0f : EDGE);		// One strut hangs lower.
			v.Vert(hull, -7.0f + 1.06f * RADIUS * std::cos(a), (f == 0 ? 6.8f : -6.8f) + 1.06f * RADIUS * std::sin(a), TOP);
		}
	}
	v.Measure();
	VehicleParts const & parts = v.Parts;
	Check(parts.DuctCount == 2 && parts.Ducts[0].Node == fans[0] && parts.Ducts[1].Node == fans[1], "each fan that lies flat is a duct, the one in the tail is none");
	Check(Near(parts.Ducts[0].Down, HUB - EDGE) && Near(parts.Ducts[1].Down, HUB - EDGE) && Near(parts.Ducts[0].Radius, RADIUS), "its mouth is the lower edge of the ring, not a strut and not the gap");

	int poses = 0;
	float off = 0.0f, beside = 0.0f, wall = 1.0e9f, behind = 1.0e9f, slope = 0.0f, trail = 0.0f, key = 0.0f;
	bool down = true, sides = true;
	for (int heading = 0; heading < 16; ++heading) {
		for (float pitch : { -0.25f, 0.0f, 0.3f }) {
			for (float bank : { -0.35f, 0.0f, 0.35f }) {
				for (float lean : { 0.0f, 0.9f }) {
					VehiclePoseInput in;
					in.Hull = Multiply(Mat34::Translation(0.0f, 0.0f, 1.5f), Multiply(Mat34::RotZ(PI_F * float(heading) / 8.0f), Multiply(Mat34::RotY(pitch), Mat34::RotX(bank))));
					in.FanRad = 0.7f * float(heading);
					std::vector<Mat34> const nodes = v.Pose(in);
					AirJet::Body body;
					body.Hull = in.Hull;
					body.X = 400.0f;
					body.Y = 300.0f;
					body.ZAdjust = -70.0f;
					AirJet::Jet jets[2];
					for (int f = 0; f < 2; ++f) {
						Duct const & duct = parts.Ducts[f];
						AirJet::Mouth const mouth = { 0.0f, 0.0f, -duct.Down, duct.Radius };
						Mat34 const & frame = nodes[size_t(duct.Node)];
						AirJet::Jet const jet = AirJet::Find(body, frame, mouth, lean);
						jets[f] = jet;
						++poses;
						// The ring's lower edge as it stands in the picture: the start is on it, and none of it is lower along the mouth's short axis.
						float const up[3] = { frame.M[2], frame.M[6], frame.M[10] };
						float nx = 0.0f, ny = 0.0f;
						AirJet::On_Screen(up, nx, ny);
						float const n = std::hypot(nx, ny);
						float over_it = 0.0f, nearest = 1.0e9f, lowest = -1.0e9f, start = -((jet.X - body.X) * nx + (jet.Y - body.Y) * ny) / n;
						for (int i = 0; i < 720; ++i) {
							float const a = 2.0f * PI_F * float(i) / 720.0f;
							float p[3];
							float x = 0.0f, y = 0.0f;
							frame.Transform_Point(mouth.R * std::cos(a), mouth.R * std::sin(a), mouth.Z, p[0], p[1], p[2]);
							AirJet::On_Screen(p, x, y);
							float const away = std::hypot(body.X + x - jet.X, body.Y + y - jet.Y);
							if (away < nearest) {
								nearest = away;
								over_it = jet.Z - AirJet::Offset(body, p);		// The wall stands on this point: how much nearer it is than the jet that comes out under it.
							}
							lowest = std::max(lowest, -(x * nx + y * ny) / n);
							key = std::max(key, std::fabs(AirJet::Offset(body, p) - (body.ZAdjust - LIFT_PER_WORLD_Z * p[2])));
						}
						wall = std::min(wall, over_it);
						beside = std::max(beside, nearest);
						off = std::max(off, std::fabs(lowest - start));
						// One blown aft may rise in the picture when its machine comes toward the viewer: behind the hull then.
						down = down && (jet.DirY > 0.0f || lean > 0.0f) && jet.Half > 0.0f && std::fabs(std::hypot(jet.DirX, jet.DirY) - 1.0f) < 1.0e-4f;
						// The depth along it is that of its axis.
						if (lean == 0.0f && pitch == 0.0f && bank == 0.0f) {
							slope = std::max(slope, std::fabs(jet.Slope - 4.0f / 3.0f));
						}
						// Its trail begins behind the ring.
						float out[3], c[3];
						AirJet::Behind(body, frame, mouth, out);
						frame.Transform_Point(mouth.X, mouth.Y, mouth.Z, c[0], c[1], c[2]);
						float aft = 0.0f;
						for (int k = 0; k < 3; ++k) {
							aft -= in.Hull.M[k * 4] * (out[k] - c[k]);
						}
						trail = std::max(trail, std::fabs(aft - mouth.R));
					}
					if (pitch == 0.0f && bank == 0.0f && heading % 8 == 2) {		// Flying straight across the picture.
						sides = sides && (jets[0].Side > 0.0f) != (jets[1].Side > 0.0f);
					}
					behind = std::min(behind, std::hypot(jets[0].X - jets[1].X, jets[0].Y - jets[1].Y));
				}
			}
		}
	}
	Check(beside < 0.05f && off < 0.02f, "a jet starts at the lowest point of its ring's edge in the picture, at every heading and pose");
	Check(down, "it runs down from there, and the ring hides its mouth");
	Check(wall > 0.0f && wall < 1.0e8f, "behind the ring's near wall");
	Check(slope < 1.0e-3f, "an upright jet has the depth of an upright line");
	Check(key < 1.0e-2f, "at the depth the body's own pixels have there");
	Check(behind > 2.0f, "each of the two at its own");
	Check(sides, "one on the viewer's side of the hull, one beyond it");
	Check(trail < 1.0e-3f, "a trail begins behind the ring");

	// A machine on its back shows the mouth itself: nothing hides the jet there.
	AirJet::Body body;
	body.Hull = Mat34::RotX(PI_F);
	AirJet::Mouth const mouth = { -7.0f, 6.8f, EDGE, RADIUS };
	AirJet::Jet const over = AirJet::Find(body, body.Hull, mouth, 0.0f);
	Check(over.Half < 0.0f && over.DirY < 0.0f, "one that has turned over blows upward out of an open mouth");

	// The light of an engine in the rear face.
	AirJet::Body astern, abeam, ahead;
	astern.Hull = Mat34::RotZ(0.75f * PI_F);		// Flying away from the viewer ...
	abeam.Hull = Mat34::RotZ(0.25f * PI_F);			// ... across the picture ...
	ahead.Hull = Mat34::RotZ(-0.25f * PI_F);		// ... and toward him.
	Check(Near(AirJet::Seen_Aft(astern, 0.4f, 1.2f), 1.0f) && Near(AirJet::Seen_Aft(abeam, 0.4f, 1.2f), 0.4f) && Near(AirJet::Seen_Aft(ahead, 0.4f, 1.2f), 0.0f),
		"an engine in the rear is seen whole from behind, in part from the side and not from ahead");

	// Over its load a carrier's model steps toward the viewer, and its jets with it.
	AirJet::Body stacked;
	stacked.Stack.Weight = 1.0f;
	stacked.Stack.Step = STACK_OVER;
	stacked.Stack.Height = 200.0f;
	float const at[3] = { 0.0f, 0.0f, 0.0f };
	Check(Near(AirJet::Offset(AirJet::Body(), at) - AirJet::Offset(stacked, at), STACK_OVER), "a carrier's jets keep to the carrier");
	std::printf("lift jets: %d of them, starts within %.3f px of the ring, %.2f rows behind its wall\n", poses, beside, wall);
}

// The smaller levels of an atlas: what no triangle uses stays out of them, and a file made to keep the loader busy does not.
void Test_Used_Texels(void)
{
	int const SIDE = 256;
	auto const corner = [](float u, float v) {
		GpuMeshFormat::Vertex vertex = {};
		vertex.Uv[0] = u;
		vertex.Uv[1] = v;
		return vertex;
	};
	std::vector<GpuMeshFormat::Vertex> const verts = { corner(0.0f, 0.0f), corner(0.25f, 0.0f), corner(0.0f, 0.25f), corner(1.0f, 0.0f), corner(0.0f, 1.0f) };
	std::vector<uint32_t> const small = { 0, 1, 2 };
	std::vector<uint8_t> const used = GpuMeshFormat::Used_Texels(verts.data(), small.data(), small.size(), SIDE, SIDE);
	Check(used.size() == size_t(SIDE) * SIDE && used[10 * SIDE + 10] == 1u && used[10 * SIDE + 200] == 0u && used[200 * SIDE + 10] == 0u, "a triangle marks its own corner of the atlas alone");

	// The most triangles the format allows, each over the whole atlas: some 4 thousand million tests without the limit.
	std::vector<uint32_t> heavy;
	for (uint32_t i = 0; i < GpuMeshFormat::MAX_INDICES / 3u; ++i) {
		heavy.insert(heavy.end(), { 0u, 3u, 4u });
	}
	Check(GpuMeshFormat::Used_Texels(verts.data(), heavy.data(), heavy.size(), SIDE, SIDE).empty(), "a hostile file is given up early");
	std::vector<uint32_t> many;
	for (uint32_t i = 0; i < 40u; ++i) {
		many.insert(many.end(), { 0u, 3u, 4u });
	}
	Check(GpuMeshFormat::Used_Texels(verts.data(), many.data(), many.size(), SIDE, SIDE).size() == size_t(SIDE) * SIDE, "islands lying over each other are not");

	// An empty answer counts every texel: one white in a black atlas comes through at a quarter.
	std::vector<uint8_t> src(4u * 4u * 4u, 0u);
	std::fill(src.begin(), src.begin() + 4, uint8_t(255));
	std::vector<uint8_t> chain(GpuMeshFormat::Mip_Chain_Bytes(4, 4));
	GpuMeshFormat::Build_Mip_Chain(src.data(), {}, 4, 4, false, chain.data());
	Check(chain[4u * 4u * 4u] == 64u, "without marks every texel counts toward the smaller level");

	// A night picture's lit window next to the black between the islands: marked, it keeps its light in every level.
	std::vector<uint8_t> marked(4u * 4u, 0u);
	marked[0] = 1u;
	GpuMeshFormat::Build_Mip_Chain(src.data(), marked, 4, 4, true, chain.data());
	Check(chain[4u * 4u * 4u] == 255u && chain[4u * 4u * 4u + 2u * 2u * 4u] == 255u, "black that no triangle wears does not dim a lit window");
}

// A crusher's two drums: named, on their pivots' axes, both fronts toward the gap between them, whatever the hull does.
void Test_Harvesters(void)
{
	Check(std::strcmp(Harvester_Look("HARV", false), "HARV") == 0 && std::strcmp(Harvester_Look("HORV", false), "HORV") == 0, "GDI has its tanker and empty bed");
	Check(std::strcmp(Harvester_Look("HARV", true), "NHARV") == 0 && std::strcmp(Harvester_Look("HORV", true), "NHORV") == 0, "Nod keeps the stock truck at the refinery");
	Check(Harvester_Look("HARVEST", true) == nullptr && Harvester_Look("HVR", false) == nullptr, "other graphics keep their looks");
	Check(std::strcmp(Harvester_Tank("HORV"), "HARV_TANK") == 0 && std::strcmp(Harvester_Tank("NHORV"), "NHARV_TANK") == 0 && Harvester_Tank("HARV") == nullptr, "each emptied truck has its tank, a full one carries it");

	for (bool stock : { false, true }) {
		TestVehicle v;
		int const hull = v.Node("hull", -1, 0, 0, 0);
		int const rake = v.Node(stock ? "stock_rake" : "harv_rake", hull, 16, 0, 4);
		int const a = v.Node("ore_green_a", rake, 6, 0, -1);
		int const b = v.Node("ore_green_b", rake, 6, 0, -1);
		int const blue = v.Node("ore_blue_a", rake, 6, 0, -1);
		int const blue_b = v.Node("ore_blue_b", rake, 6, 0, -1);
		v.Measure();
		VehiclePoseInput in;
		auto const rest = v.Pose(in);
		Check(v.Parts.HasConveyor && Near(rest[a].M[0], 0) && Near(rest[blue].M[0], 0), "no cargo on the idle rake");
		in.Harvest.Advance(150.0, true, false);
		Check(Near(in.Harvest.Reach, 0.5f), "halfway through lowering the intake");
		in.Harvest.Advance(200.0, true, false);
		auto const work = v.Pose(in);
		Check(work[rake].M[8] < rest[rake].M[8], "working rake drops toward the field");
		Mat34 const first = Multiply(Rigid_Inverse(work[rake]), work[a]);
		Mat34 const second = Multiply(Rigid_Inverse(work[rake]), work[b]);
		Check(Near(first.M[0], 1) && second.M[0] > 0.2f && (stock ? second.M[0] < 0.4f : Near(second.M[0], 1)) && Near(work[blue].M[0], 0) && Near(work[blue_b].M[0], 0), "green load alone is visible");
		Check(Near(first.M[3] - second.M[3], stock ? 3.45f : 2.85f) && Near(second.M[11] - first.M[11], stock ? 1.765f : 1.875f), "batches ride six links apart up the tray");
		float belt[2];
		Vehicle_Belt_Phases(v.Parts, in, belt);
		Check(Near(belt[0], 0.625f) && Near(belt[1], belt[0]), "the conveyor runs while parked");
		in.Harvest.Advance(100.0, true, true);
		in.Harvest.Advance(0.0, false, false);
		auto const changed = v.Pose(in);
		Check(Near(changed[a].M[0], 0) && Near(changed[b].M[0], 0) && changed[blue].M[0] > 0.9f && changed[blue_b].M[0] > 0.2f, "switch immediately to blue and hold on pause");
		float const stopped = in.Harvest.Belt();
		in.Harvest.Advance(350.0, false, false);
		in.Ground = { 21.0, 2.0 };
		Vehicle_Belt_Phases(v.Parts, in, belt);
		auto const travel = v.Pose(in);
		Check(Near(travel[rake].M[8], rest[rake].M[8]) && Near(travel[blue].M[0], 0) && Near(belt[0], stopped), "stow, empty, and lock the belt for travel");
	}
}

// A turret that hangs on another part than the hull stands and turns where the model has it.
void Test_Firehawk(void)
{
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const gear = v.Node("gear", hull, 0.0f, 0.0f, 0.0f);
	v.Vert(hull, 0.0f, 0.0f, 4.9f);
	v.Vert(gear, -4.0f, 3.0f, 0.0f);
	v.Measure();
	VehiclePoseInput in;
	in.Hull = Multiply(Mat34::Translation(2.0f, 1.0f, 8.0f), Mat34::RotY(-0.3f));
	auto const nodes = v.Pose(in);
	struct Sample { int Height; float Retraction; };
	constexpr Sample samples[] = { { -1, 0.0f }, { 0, 0.0f }, { 45, 0.15625f }, { 90, 0.5f }, { 179, 0.99991f } };
	for (Sample const & s : samples) {
		Mat34 leg = nodes[gear];
		Check(Pose_Firehawk_Gear(s.Height, leg), "Firehawk gear remains visible below 180 leptons");
		Point const wheel = Apply(leg, -4.0f, 3.0f, 0.0f);
		Point const expected = Apply(nodes[hull], -4.0f * (1.0f - s.Retraction), 3.0f * (1.0f - s.Retraction), 4.9f * s.Retraction);
		Check(Apart(wheel, expected) < 0.001f, "Firehawk gear retracts smoothly toward the pitched fuselage");
	}
	for (int height : { 180, 500 }) {
		Mat34 leg = nodes[gear];
		Check(!Pose_Firehawk_Gear(height, leg), "Firehawk gear is hidden at and above 180 leptons");
	}

	LampPlace const * lamps = Find_Lamps("FHAWK");
	Check(lamps && lamps->Head.One && Near(lamps->Head.X, 17.8f) && Near(lamps->Head.Y, 0.0f) && Near(lamps->Head.Z, 3.22f),
		"Firehawk landing light is centered under the nose");
	Check(lamps && lamps->Tail.One && Near(lamps->Tail.X, -17.3f) && Near(lamps->Tail.Y, 0.0f) && Near(lamps->Tail.Z, 7.10f),
		"Firehawk beacon sits above the tail");
	if (lamps) {
		float left[3], right[3], aim;
		Lamp_Points(lamps->Wing, hull, v.Parents.data(), v.Pivot_Table(), nodes.data(), left, right, aim);
		Check(Apart({ left[0], left[1], left[2] }, Apply(nodes[hull], -9.3f, 19.15f, 3.78f)) < 0.001f
			&& Apart({ right[0], right[1], right[2] }, Apply(nodes[hull], -9.3f, -19.15f, 3.78f)) < 0.001f,
			"Firehawk navigation lamps follow opposite wingtips");
	}
}


void Test_Turret_On_A_Base(void)
{
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const base = v.Node("base", hull, 8.0f, 0.0f, 8.0f);
	int const turret = v.Node("turret", base, 0.0f, 0.0f, 1.0f);
	int const barrel = v.Node("barrel", turret, 3.0f, 0.0f, 3.2f);
	v.Measure();
	VehiclePoseInput in;
	in.Hull = Multiply(Mat34::RotZ(0.6f), Mat34::RotY(0.2f));
	in.TurretX = 8.0f;		// art.ini TurretOffset=64.
	std::vector<Mat34> const bare = v.Pose(in);
	in.HasTurret = true;
	in.Turret = Multiply(in.Hull, Mat34::Translation(in.TurretX, 0.0f, 0.0f));
	std::vector<Mat34> const ahead = v.Pose(in);
	bool same = true;
	for (int n : { base, turret, barrel }) {
		for (int k = 0; k < 12; ++k) {
			same = same && Near(ahead[size_t(n)].M[k], bare[size_t(n)].M[k], 1.0e-4f);
		}
	}
	Check(same, "straight ahead, a turret on a base of its own is where the model has it");
	in.Turret = Multiply(in.Turret, Mat34::RotZ(0.7f));
	std::vector<Mat34> const aside = v.Pose(in);
	Check(Near(aside[size_t(turret)].M[3], bare[size_t(turret)].M[3], 1.0e-4f) && Near(aside[size_t(turret)].M[11], bare[size_t(turret)].M[11], 1.0e-4f)
		&& !Near(aside[size_t(barrel)].M[3], bare[size_t(barrel)].M[3], 0.1f), "and it turns on the spot there");
}

void Test_Drums(void)
{
	Check(Node_Role("drum_u") == ROLE_DRUM_UPPER && Node_Role("drum_l") == ROLE_DRUM_LOWER && Node_Role("drum_x") == ROLE_RIDE, "the drums go by their names");
	int const parents[3] = { -1, 0, 0 };
	float const pivots[3][3] = { { 0.0f, 0.0f, 0.0f }, { 18.0f, 0.0f, 9.0f }, { 18.0f, 0.0f, 4.0f } };
	VehicleParts parts;
	parts.Role[1] = ROLE_DRUM_UPPER;
	parts.Role[2] = ROLE_DRUM_LOWER;
	VehiclePoseInput in;
	in.Hull = Multiply(Mat34::RotZ(0.7f), Mat34::RotY(-0.4f));
	Mat34 rest[3];
	Mat34 turned[3];
	Evaluate_Vehicle_Nodes(parts, pivots, parents, 3, in, rest);
	in.DrumRad = 0.2f;
	Evaluate_Vehicle_Nodes(parts, pivots, parents, 3, in, turned);
	Mat34 const back = Rigid_Inverse(in.Hull);
	for (int n = 1; n < 3; ++n) {
		float a[3];
		float b[3];
		Multiply(back, rest[n]).Transform_Point(3.0f, 1.0f, 0.0f, a[0], a[1], a[2]);
		Multiply(back, turned[n]).Transform_Point(3.0f, 1.0f, 0.0f, b[0], b[1], b[2]);
		Check((n == 1) ? (b[2] < a[2] - 0.5f) : (b[2] > a[2] + 0.5f), "a drum's front goes toward the gap");
		Check(std::fabs(a[1] - b[1]) < 1.0e-4f, "and it stays on its axle");
	}
	Check(turned[0].M[0] == rest[0].M[0] && turned[0].M[11] == rest[0].M[11], "the hull stays as it is");
}

// Whose turn it is among a machine's tubes.
void Test_Muzzle_Turns(void)
{
	char const * const models[4] = { "TTNK", "BIKE", "STNK", "SUBTANK" };
	for (char const * model : models) {
		Check(Find_Muzzle(model, false) != nullptr && Find_Muzzle(model, true) == nullptr, "Nod's first four have their muzzles");
	}
	unsigned shot = 0;
	MuzzlePlace const * const bay = Find_Muzzle("ORCAB", false);
	MuzzlePlace const * const bay_2 = Find_Muzzle("ORCAB_2", false);
	Check(bay != nullptr && bay_2 != nullptr && bay != bay_2 && bay != Find_Muzzle("ORCA", false), "each look of the bomber has its own bay");
	Check(Muzzle_Side(*bay, 0, 0u, shot) != Muzzle_Side(*bay, 0, 1u, shot), "its bombs leave the two sides of the bay in turn");
	MuzzlePlace const & bike = *Find_Muzzle("BIKE", false);
	Check(Muzzle_Side(bike, 0, 0u, shot) == 0 && Muzzle_Side(bike, 0, 1u, shot) == 1 && Muzzle_Side(bike, 0, 2u, shot) == 0, "single missiles leave the two pods in turn");
	MuzzlePlace const & stealth = *Find_Muzzle("STNK", false);
	float seen[4] = {};
	for (unsigned fired = 0; fired < 4u; ++fired) {
		int const side = Muzzle_Side(stealth, int(fired & 1u), fired, shot);
		Check(side == int(fired & 1u), "a pair leaves on the left and on the right");
		float at[3];
		Muzzle_Point(stealth, side, shot, at);
		seen[fired] = at[1];
	}
	std::sort(seen, seen + 4);
	Check(seen[1] - seen[0] > 1.0f && seen[2] - seen[1] > 1.0f && seen[3] - seen[2] > 1.0f, "two pairs take the four tubes");
	MuzzlePlace const & tick = *Find_Muzzle("TTNK", false);
	float left[3];
	float right[3];
	Muzzle_Point(tick, 0, 0u, left);
	Muzzle_Point(tick, 1, 1u, right);
	Check(std::strcmp(tick.Node[0], "barrel") == 0 && std::strcmp(tick.Node[1], "barrel") == 0 && left[0] > 0.0f && std::equal(left, left + 3, right), "the Tick Tank has one gun, and that is its barrel");
	for (char const * model : { "BGGY", "APACHE", "SCRIN" }) {
		MuzzlePlace const * const place = Find_Muzzle(model, false);
		Check(place != nullptr && place->Singles && place->Y[0] > 0.0f && place->Y[1] == -place->Y[0], "the buggy's, the Harpy's and the Banshee's two guns take turns");
	}
}

// Which machines of a type are drawn as its second model.
void Test_Looks(void)
{
	int const COUNT = 3000;
	struct Case { char const * Model; double Share; };
	double worst = 0.0;
	double repeats = 0.0;
	int longest = 0;
	for (Case const & look : { Case{ "ORCA", 2.0 / 3.0 }, Case{ "ORCAB", 0.5 }, Case{ "HVR", 0.5 } }) {
		for (int first : { 1, 1000001, 1003777 }) {		// The game counts from a million.
			for (int step : { 1, 2, 3, 4, 8, 16 }) {
				std::vector<int> second;
				int count = 0;
				int run = 0;
				for (int k = 0; k < COUNT; ++k) {
					second.push_back(Second_Look(look.Model, first + step * k) ? 1 : 0);
					count += second.back();
					run = (k > 0 && second[size_t(k)] == second[size_t(k) - 1]) ? run + 1 : 1;
					longest = std::max(longest, run);
				}
				worst = std::max(worst, std::fabs(double(count) / double(COUNT) - look.Share));
				// As many are like the one so many places before them as chance has it: nothing comes round again.
				double const chance = look.Share * look.Share + (1.0 - look.Share) * (1.0 - look.Share);
				for (int lag = 1; lag <= 32; ++lag) {
					int same = 0;
					for (int k = lag; k < COUNT; ++k) {
						same += (second[size_t(k)] == second[size_t(k - lag)]) ? 1 : 0;
					}
					repeats = std::max(repeats, std::fabs(double(same) / double(COUNT - lag) - chance));
				}
			}
		}
	}
	Check(worst < 0.03, "the shares are those of the table");
	Check(longest < 32, "with no long run of one look");
	Check(repeats < 0.05, "and no pattern that repeats");
	bool same = true;
	for (int id = 1000000; id < 1000200; ++id) {
		bool const second = Second_Look("ORCA", id);
		same = same && Second_Look("ORCA", id) == second && Second_Look(std::string("ORCA").c_str(), id) == second;
	}
	Check(same, "a number has its look for good");
	std::printf("two looks: shares within %.4f, at most %d alike in a row\n", worst, longest);

	// What is known of a type holds for both its models, unless the second has a row of its own.
	Check(Find_Muzzle("ORCA_2", false) != nullptr && Find_Muzzle("ORCA_2", false) == Find_Muzzle("ORCA", false), "the second Orca fires from the same pods");
	Check(Find_Muzzle("ORCA_3", false) == nullptr && Find_Muzzle("ORCA2", false) == nullptr && Find_Muzzle("ORCATRAN", false) == nullptr && Find_Muzzle("OR", false) == nullptr,
		"a name that only begins alike is another machine's");
}

// Where the models have their lamps.
void Test_Lamps(void)
{
	for (LampPlace const & place : LAMP_PLACES) {
		Check(Find_Lamps(place.Model) == &place, "each machine's lamps are found by its name");
		Check(place.Head.Z > 0.0f || place.Tail.Z > 0.0f || place.Wing.Z > 0.0f, "and none is listed without any");
		Check(place.Head.Z == 0.0f || place.Head.X > 0.0f || std::strcmp(place.Model, "SMECH") == 0, "headlamps are in front");
		Check(place.Tail.Z == 0.0f || place.Tail.X < 0.0f || std::strcmp(place.Model, "ORCAB") == 0, "taillights are behind");
		for (LampSpot const & spot : { place.Head, place.Tail, place.Wing }) {
			Check(spot.Z == 0.0f || spot.One || spot.Y > 0.0f, "a pair is some way apart");
			Check(!spot.OnTurret || spot.Node == nullptr, "and on one part of the machine");
		}
	}
	Check(Find_Lamps("NONE") == nullptr, "a machine without a row keeps the voxel's places");
	Check(Find_Lamps("ORCA_2") != nullptr && Find_Lamps("ORCA_2") == Find_Lamps("ORCA"), "a second look has its type's lamps");
	Check(Find_Lamps("ORCAB_2") != nullptr && Find_Lamps("ORCAB") != nullptr && Find_Lamps("ORCAB_2") != Find_Lamps("ORCAB"), "or its own");

	// A lamp goes where its node goes.
	int const parents[2] = { -1, 0 };
	float const pivots[2][3] = { { 0.0f, 0.0f, 0.0f }, { -2.0f, 0.0f, 20.0f } };
	LampSpot const spot{ 8.0f, 6.0f, 25.0f, false, true };
	Mat34 nodes[2] = { Mat34::Identity(), Mat34::Translation(-2.0f, 0.0f, 20.0f) };
	float left[3];
	float right[3];
	float aim = 1.0f;
	Lamp_Points(spot, 1, parents, pivots, nodes, left, right, aim);
	Check(Near(left[0], 8.0f) && Near(left[1], 6.0f) && Near(left[2], 25.0f) && Near(right[0], 8.0f) && Near(right[1], -6.0f) && Near(aim, 0.0f), "at rest the lamps are where the table has them");
	nodes[1] = Multiply(nodes[1], Mat34::RotZ(0.5f * PI_F));
	Lamp_Points(spot, 1, parents, pivots, nodes, left, right, aim);
	Check(Near(left[0], -8.0f) && Near(left[1], 10.0f) && Near(right[0], 4.0f) && Near(right[1], 10.0f) && Near(aim, 0.5f * PI_F), "they go round with the turret");
	nodes[0] = Mat34::RotY(-0.5f);
	Lamp_Points({ 20.0f, 0.0f, 0.0f, true }, 0, parents, pivots, nodes, left, right, aim);
	Check(Near(left[0], 20.0f * std::cos(0.5f)) && Near(left[2], 20.0f * std::sin(0.5f)) && Near(right[2], left[2]) && Near(aim, 0.0f), "and rise with the nose of a hull on a slope");

	// Exact flare projection aligns with vs_gpumesh tactical coordinates minus the 0.5 pixel-center offset.
	float px[2] = {};
	float const origin[3] = { 0.0f, 0.0f, 0.0f };
	Project_Lamp_Px(100.0f, 200.0f, origin, px);
	Check(Near(px[0], 99.5f) && Near(px[1], 199.5f), "lamp projection centers on the draw point");
	float const off[3] = { 10.0f, 4.0f, 8.0f };
	Project_Lamp_Px(100.0f, 200.0f, off, px);
	float const expect_x = 100.0f + INV_SQRT2 * (off[0] + off[1]) - 0.5f;
	float const expect_y = 200.0f - (0.5f * INV_SQRT2 * (-off[0] + off[1]) + SIN_60 * off[2]) - 0.5f;
	Check(Near(px[0], expect_x) && Near(px[1], expect_y), "lamp projection matches the mesh isometric projection");
}

// A rotor in the open is no lift duct, and it is seen to turn the way it turns.
void Test_Rotor(void)
{
	TestVehicle tandem;
	int const body = tandem.Node("hull", -1, 0, 0, 0);
	int const front = tandem.Node("fan_fore3", body, 11, 0, 14);
	int const rear = tandem.Node("fan_aft3", body, -13, 0, 17);
	tandem.Vert(body, 0, 0, 0);
	for (int n : {front, rear}) {
		tandem.Vert(n, 16, 0, 0);
		tandem.Vert(n, -8, 13.86f, 0);
		tandem.Vert(n, -8, -13.86f, 0);
	}
	tandem.Measure();
	VehiclePoseInput flying;
	flying.FanRad = 0.4f;
	auto const pose = tandem.Pose(flying);
	Check(tandem.Parts.HasRotor && tandem.Parts.DuctCount == 0 && tandem.Parts.Blades == 3, "tandem rotors produce no jet");
	Check(Near(pose[front].M[3], 11) && Near(pose[rear].M[3], -13) && Near(pose[rear].M[11], 17), "the rear mast stands higher");
	Check(Near(pose[front].M[1], -pose[rear].M[1]) && std::abs(pose[front].M[1]) > .3f, "tandem rotors counter-rotate");
	tandem.Names[front] = "fan_main4";
	tandem.Names[rear] = "tailfan_port";
	tandem.Measure();
	Check(tandem.Parts.Blades == 4 && tandem.Parts.Role[rear] == ROLE_TAILFAN, "a tail rotor turns across the fuselage");
	tandem.Names[front] = "fan_main5";
	tandem.Vert(front, 0, -16, 0);
	tandem.Measure();
	Check(Near(tandem.Parts.Side[front], 0) && Near(tandem.Pose(flying)[front].M[1], pose[front].M[1]),
		"asymmetric blade extents do not reverse the main rotor");
	Check(tandem.Parts.Blades == 5, "the assault helicopter uses five blades");

	float const LOW = -0.45f;
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const rotor = v.Node("fan_main", hull, -1.0f, 0.0f, 14.5f);
	for (int blade = 0; blade < ROTOR_BLADES; ++blade) {
		float const a = 2.0f * PI_F * float(blade) / float(ROTOR_BLADES);
		v.Vert(rotor, 21.4f * std::cos(a), 21.4f * std::sin(a), 0.0f);
	}
	for (float x : { -28.0f, -20.0f, 0.0f, 18.0f }) {		// Nose and tail reach out as far as the blades.
		for (float y : { -2.0f, 2.0f }) {
			v.Vert(hull, x, y, LOW);
			v.Vert(hull, x, y, 9.0f);
		}
	}
	v.Measure();
	Check(v.Parts.HasFans && v.Parts.HasRotor && v.Parts.DuctCount == 0 && v.Parts.Blades == ROTOR_BLADES, "a fan with no ring round it is a rotor and blows no jet");
	Check(Near(v.Parts.Low, LOW), "the lowest point is the body's");

	double const blade = 2.0 * double(PI_F) / double(ROTOR_BLADES);
	double most = 0.0;
	for (double rate : { 24.0, 30.0, 60.0, 75.0, 144.0 }) {
		DriveMotion m;
		for (int i = 0; i < 2000; ++i) m.Advance(0.0, 0.0, 1000.0 / rate, 0.0f, double(Fan_Flight(v.Parts.Blades)), v.Parts.Blades);
		double const before = m.FanRad;
		m.Advance(0.0, 0.0, 1000.0 / rate, 0.0f, double(Fan_Flight(v.Parts.Blades)), v.Parts.Blades);
		double const step = std::remainder(m.FanRad - before, 2.0 * double(PI_F));
		most = std::max(most, step);
		Check(step / blade > 0.1 && step / blade < 0.45, "at any picture rate the rotor is seen to turn forward");
	}
	Check(most * 180.0 / double(PI_F) < 32.0, "and never by more than 32 degrees a picture");
	std::printf("rotor: at most %.1f degrees a picture\n", most * 180.0 / double(PI_F));
}

// A machine whose belly hangs under its draw point stands on the ground, and rises from it without a jump.
void Test_Stand(void)
{
	Check(Stand_Lift(-0.45f, 0.0f) == 0.0f && Stand_Lift(1.1f, 0.0f) == 0.0f, "one that stands on the ground stays where it is");
	Check(Near(Stand_Lift(-2.29f, 0.0f), 1.79f) && Stand_Lift(-2.29f, 40.0f) == 0.0f, "the Banshee is raised on its pad and not in the air");
	float before = -1.0e9f;
	for (int k = 0; k <= 100; ++k) {
		float const height = 0.05f * float(k);
		float const at = height + Stand_Lift(-2.29f, height);
		Check(at >= before - 1.0e-5f && at - before < ((k == 0) ? 1.0e10f : 0.051f), "it leaves the ground without a jump");
		Check(at - 2.29f >= -STAND_DEEP - 1.0e-5f, "and is never deeper in it");
		before = at;
	}
}

// The middle of a machine by which it is set on a helipad: that of its body, however far its rotor reaches.
void Test_Middle(void)
{
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const rotor = v.Node("fan_main", hull, 4.0f, 0.0f, 9.0f);
	v.Vert(hull, -20.0f, -6.0f, 0.0f);
	v.Vert(hull, 12.0f, 8.0f, 5.0f);
	v.Vert(rotor, 30.0f, 0.0f, 0.0f);
	v.Vert(rotor, -30.0f, 1.0f, 0.0f);
	v.Measure();
	Check(v.Parts.Role[rotor] == ROLE_FAN && Near(v.Parts.MidX, -4.0f) && Near(v.Parts.MidY, 1.0f), "the middle of an aircraft is that of its body without the rotor");
}

// One fan in the middle of a machine: one jet, and a trail on either side of it.
void Test_Middle_Duct(void)
{
	float const RADIUS = 6.1f, EDGE = 4.0f, HUB = 7.5f, X = -5.35f;
	TestVehicle v;
	int const hull = v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
	int const fan = v.Node("fan_main", hull, X, 0.0f, HUB);
	for (int i = 0; i < 32; ++i) {
		float const a = 2.0f * PI_F * float(i) / 32.0f;
		v.Vert(fan, RADIUS * std::cos(a), RADIUS * std::sin(a), 0.0f);
		v.Vert(hull, X + 1.06f * RADIUS * std::cos(a), 1.06f * RADIUS * std::sin(a), EDGE);
		v.Vert(hull, X + 1.06f * RADIUS * std::cos(a), 1.06f * RADIUS * std::sin(a), 9.0f);
	}
	v.Measure();
	Check(v.Parts.DuctCount == 1 && !v.Parts.HasRotor && v.Parts.Ducts[0].Node == fan && Near(v.Parts.Ducts[0].Down, HUB - EDGE), "one duct in the middle is a duct");
	if (v.Parts.DuctCount != 1) {
		return;
	}

	AirJet::Mouth const mouth = { 0.0f, 0.0f, -v.Parts.Ducts[0].Down, v.Parts.Ducts[0].Radius };
	float off = 0.0f;
	bool both = true;
	for (int heading = 0; heading < 16; ++heading) {
		for (float bank : { -0.35f, 0.0f, 0.35f }) {
			VehiclePoseInput in;
			in.Hull = Multiply(Mat34::Translation(2.0f, -1.0f, 1.5f), Multiply(Mat34::RotZ(PI_F * float(heading) / 8.0f), Multiply(Mat34::RotY(0.2f), Mat34::RotX(bank))));
			in.FanRad = 0.7f * float(heading);
			std::vector<Mat34> const nodes = v.Pose(in);
			AirJet::Body body;
			body.Hull = in.Hull;
			float start[2][3] = {};
			both = both && AirJet::Trail_Starts(body, 1, &nodes[size_t(fan)], &mouth, start) == 3;
			Mat34 const back = Rigid_Inverse(in.Hull);
			for (int side = 0; side < 2; ++side) {
				Point const at = Apply(back, start[side][0], start[side][1], start[side][2]);
				float const y = (side == 0) ? 0.6f * RADIUS : -0.6f * RADIUS;
				off = std::max(off, Apart(at, Point{ X - 0.8f * RADIUS, y, EDGE }));
			}
		}
	}
	Check(both && off < 1.0e-3f, "it leaves a trail on either side, from the edge of its ring");

	// Two ducts have a trail each, one alone on its side only that side's.
	AirJet::Body body;
	Mat34 const frames[2] = { Mat34::Identity(), Mat34::Identity() };
	AirJet::Mouth const pair[2] = { { -7.0f, 6.8f, 6.4f, 3.3f }, { -7.0f, -6.8f, 6.4f, 3.3f } };
	float start[2][3] = {};
	Check(AirJet::Trail_Starts(body, 2, frames, pair, start) == 3 && Near(start[0][1], 6.8f) && Near(start[1][1], -6.8f) && Near(start[0][0], -10.3f) && Near(start[1][0], -10.3f),
		"each of two sheds its own");
	float alone[2][3] = { { 1.0f, 2.0f, 3.0f }, { 4.0f, 5.0f, 6.0f } };
	Check(AirJet::Trail_Starts(body, 1, &frames[1], &pair[1], alone) == 2 && alone[0][0] == 1.0f && alone[0][2] == 3.0f && Near(alone[1][1], -6.8f), "a side without a mouth is left as it was");
	Check(AirJet::Trail_Starts(body, 0, nullptr, nullptr, alone) == 0, "and none has none");
}

// Machines shown as pictures: the ground cuts a digging one as it cuts a voxel's picture, and no two pictures share a place.
void Test_Cards(void)
{
	float const base = float(0x8000);
	float const bottom = 200.0f;
	int last = -1;
	for (int adjust = 0; adjust <= 45; adjust += 5) {
		int hidden = 0;
		for (int row = 200; row > 120; --row) {
			hidden += (Card_Key(base + float(adjust), bottom, float(row)) < base - float(row)) ? 0 : 1;
		}
		Check(hidden > last, "the deeper it is the more of it is hidden");
		Check(std::fabs(float(hidden) - (0.75f * float(adjust) + 0.5f)) <= 1.0f, "three rows for every four it is adjusted");
		last = hidden;
	}
	Check(Card_Key(base - CARD_NEARER, bottom, bottom) < base - bottom, "one that is not dug in keeps its lowest row");

	// The picture's last row lies four rows of margin under its box, whichever way the machine is pitched.
	Check(Picture_Last_Row(-20.0f, 20.0f) == 23, "the last row of a picture that lies even about its draw point");
	for (int k = 0; k < 60; ++k) {
		float const top = -45.0f + 0.83f * float(k);
		float const low = top + 17.0f + 0.41f * float(k);
		float const under = float(Picture_Last_Row(top, low)) - low;
		Check(under >= 1.5f && under <= 4.5f, "a picture ends just under its box");
	}

	// The box a node covers in the view: exact as it was made, never too small however it is turned.
	NodeSpan span;
	std::vector<std::array<float, 3>> corners;
	for (int k = 0; k < 50; ++k) {
		corners.push_back({ 9.0f * std::sin(1.7f * float(k)), 21.0f * std::sin(2.9f * float(k) + 1.0f), 4.0f + 6.0f * std::cos(4.1f * float(k)) });
		span.Take(corners.back().data());
	}
	for (int turn = 0; turn < 24; ++turn) {
		float const a = 0.2617994f * float(turn);
		float const row[3][4] = { { std::cos(a), -std::sin(a), 0.0f, 5.0f }, { std::sin(a), std::cos(a), 0.0f, -3.0f }, { 0.0f, 0.0f, 1.0f, 2.0f } };
		float box[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };
		float seen[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };
		span.Add_To(box, row);
		for (std::array<float, 3> const & p : corners) {
			NodeSpan::Widen(seen, row[0][0] * p[0] + row[0][1] * p[1] + row[0][3], row[1][0] * p[0] + row[1][1] * p[1] + row[1][3], p[2] + row[2][3]);
		}
		for (int side = 0; side < 4; ++side) {
			float const more = (side < 2) ? seen[side] - box[side] : box[side] - seen[side];
			Check(more > -1.0e-3f && (turn > 0 || more < 1.0e-3f), "a node lies inside its box in the view");
		}
	}
	float none[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
	float const still[3][4] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } };
	NodeSpan().Add_To(none, still);
	Check(none[0] == 1.0f && none[3] == 4.0f, "a node without corners takes no room");

	CardShelf shelf;
	shelf.Size = 100;
	std::vector<std::array<int, 4>> places;
	int x = 0;
	int y = 0;
	for (int k = 0; k < 40; ++k) {
		int const w = 11 + (k * 7) % 23;
		int const h = 30 - k / 2;
		if (shelf.Place(w, h, x, y)) {
			Check(x >= 0 && y >= 0 && x + w <= 100 && y + h <= 100, "a picture lies inside the texture");
			for (std::array<int, 4> const & p : places) {
				Check(x + w <= p[0] || p[2] <= x || y + h <= p[1] || p[3] <= y, "and over no other");
			}
			places.push_back({ x, y, x + w, y + h });
		}
	}
	Check(places.size() >= 10u && places.size() < 40u, "a full texture takes no more");
	Check(!CardShelf{ 50 }.Place(51, 3, x, y), "nor one that is too wide");
}

// The joints of tools/vehicle_3d/artillery/deploy.py and juggernaut/deploy.py. The Juggernaut's names and parents are in RIG_TABLE.
char const * const ARTILLERY_NODES[] = { "hull", "turret", "lift", "cradle", "barrel", "stay_l", "rod_l", "foot_l", "stay_r", "rod_r", "foot_r", "stay_flank", "flank_doors", "stay_rear" };
int const ARTILLERY_PARENTS[] = { -1, 0, 1, 2, 3, 0, 5, 6, 0, 8, 9, 0, 0, 0 };
float const ARTILLERY_PIVOTS[][3] = { { 0.0f, 0.0f, 0.0f }, { -6.5f, 0.0f, 7.0f }, { 0.0f, 0.0f, 1.47f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f },
	{ 0.075f, 9.0f, 1.8f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.2f, 0.0f }, { 0.075f, -9.0f, 1.8f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, -1.2f, 0.0f },
	{ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
int const ARTILLERY_COUNT = 14;
float const JUGGERNAUT_PIVOTS[][3] = { { -0.3f, 0.0f, 16.08f }, { 3.67f, 8.739f, 0.0f }, { -4.61f, 0.0f, -6.3f }, { 3.53f, 0.0f, -7.68f }, { 3.67f, -8.739f, 0.0f }, { -4.61f, 0.0f, -6.3f },
	{ 3.53f, 0.0f, -7.68f }, { 0.0f, 0.0f, 6.12f }, { 3.16f, 0.0f, 2.9f }, { 18.04f, 4.616f, 0.0f }, { 18.04f, 0.0f, 0.0f }, { 18.04f, -4.616f, 0.0f },
	{ -10.3f, 0.0f, 0.72f }, { -6.4f, 0.0f, 7.9f }, { 4.65f, 0.0f, 8.65f }, { 9.18f, 0.0f, -0.26f } };

// The place of every node of a machine that deploys, and of a point in the space of its first barrel.
Point Deployed_Point(DeployRow const & row, int const * node, float const (*pivots)[3], int const * parents, int count, int barrel, DeployPoseInput const & in, Mat34 const * base, Mat34 * world)
{
	Evaluate_Deployed_Nodes(row, node, pivots, parents, count, in, base, world);
	return Apply(world[barrel], row.Muzzle[0], row.Muzzle[1], row.Muzzle[2]);
}

// The machines that deploy: their rows and nodes, how far the build-up has come, and that nothing jumps where the building takes over.
void Test_Deploy(void)
{
	DeployRow const * const artillery = Find_Deploy("ART2");
	DeployRow const * const juggernaut = Find_Deploy("JUGGER");
	Check(artillery != nullptr && juggernaut != nullptr, "the Artillery and the Juggernaut deploy");
	if (artillery == nullptr || juggernaut == nullptr) {
		return;
	}
	Check(Find_Deploy("ART2_2") == artillery && Find_Deploy("ART") == nullptr && Find_Deploy("MMCH") == nullptr, "and no other machine");

	RigDesc const & walker = RIG_TABLE[RIG_JUGGERNAUT];
	auto const name = [](int n) { return ARTILLERY_NODES[n]; };
	auto const walker_name = [&walker](int n) { return walker.Nodes[n]; };

	int node[RIG_NODES_MAX];
	int walker_node[RIG_NODES_MAX];
	Check(!Find_Deploy_Nodes(*artillery, RIG_VEHICLE, 1, name, node), "an Artillery of one piece keeps the building's pictures");
	Check(!Find_Deploy_Nodes(*juggernaut, RIG_JUGGERNAUT, JN_COUNT, walker_name, walker_node), "and so does a Juggernaut that only walks");
	Check(!Find_Deploy_Nodes(*artillery, RIG_JUGGERNAUT, ARTILLERY_COUNT, name, node), "and a model of another rig");
	Check(Find_Deploy_Nodes(*juggernaut, RIG_JUGGERNAUT, JN_DEPLOY_COUNT, walker_name, walker_node), "a Juggernaut with all its nodes deploys");
	Check(Find_Deploy_Nodes(*artillery, RIG_VEHICLE, ARTILLERY_COUNT, name, node), "and so does the Artillery");
	Check(node[AN_TURRET] == 1 && node[AN_BARREL] == 4 && node[AN_FOOT_R] == 10 && node[AN_STAY_REAR] == 13, "whose nodes are found by their names");
	Check(Find_Rig(JN_COUNT, walker.Parents, walker_name) == RIG_JUGGERNAUT && Find_Rig(JN_DEPLOY_COUNT, walker.Parents, walker_name) == RIG_JUGGERNAUT, "either Juggernaut walks as one");
	Check(Find_Rig(JN_DEPLOY_COUNT - 1, walker.Parents, walker_name) == RIG_NONE, "but not one that lacks half a cylinder");

	// Sixteen pictures of three ticks each: the share goes on evenly with every tick.
	for (int tick = 0; tick <= 45; ++tick) {
		Check(Near(Build_Up_Share(tick / 3, 3 - tick % 3, 3, 0, 16), float(tick) / 45.0f), "the build-up unfolds evenly");
	}
	Check(Near(Build_Up_Share(20, 3, 3, 5, 16), 1.0f) && Near(Build_Up_Share(0, 1, 1, 0, 1), 1.0f), "and ends deployed");
	Check(Build_Up_Waits(true, false, 0) && Build_Up_Waits(true, false, 3), "a build-up that is only ordered has not begun");
	Check(Build_Up_Waits(false, true, 0) && !Build_Up_Waits(false, true, 1), "nor has one that has not taken its first step");
	Check(!Build_Up_Waits(false, false, 0), "and a building that stands is whole");

	DeployStep from;
	DeployStep to;
	from.Yaw = 3.0f;
	to.Yaw = -3.0f;
	to.Share = 0.0f;
	DeployStep const half = Step_Between(from, to, 0.5f);
	Check(Near(half.Yaw, PI_F) && Near(half.Share, 0.5f), "between two ticks the gun turns the short way");

	double const since[DEPLOY_BARRELS] = { 65.0, 1.0e6, 1.0e6 };
	for (DeployRow const * row : { artillery, juggernaut }) {
		DeployPoseInput in;
		Deploy_Recoil(*row, since, in);
		Check(in.Recoil[0] > 0.8f && in.Recoil[1] < 1.0e-3f && in.Recoil[2] < 1.0e-3f && in.Kick >= 0.0f, "a shot runs its own barrel back");
		Check(Aim_Share(*row, row->AimFrom) < 1.0e-3f && Near(Aim_Share(*row, 1.0f), 1.0f), "the gun aims when it is free");
	}

	// The machine as it stood and the building that has not begun to unfold, turned alike.
	Mat34 base[RIG_NODES_MAX];
	Mat34 stood[RIG_NODES_MAX];
	Mat34 world[RIG_NODES_MAX];
	for (int walks = 0; walks < 2; ++walks) {
		DeployRow const & row = (walks != 0) ? *juggernaut : *artillery;
		float const (*pivots)[3] = (walks != 0) ? JUGGERNAUT_PIVOTS : ARTILLERY_PIVOTS;
		int const * const parents = (walks != 0) ? walker.Parents : ARTILLERY_PARENTS;
		int const * const numbers = (walks != 0) ? walker_node : node;
		int const count = (walks != 0) ? int(JN_DEPLOY_COUNT) : ARTILLERY_COUNT;
		int const barrel = (walks != 0) ? int(JN_BARREL_L) : node[AN_BARREL];
		auto const stand = [&](float yaw) {
			for (int n = 0; n < count; ++n) {
				base[n] = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
			}
			if (walks != 0) {
				TitanPoseInput pose;
				pose.BodyYawRad = yaw;
				Pose_Rig(RIG_JUGGERNAUT, pivots, Gait_Style(GAIT_JUGGERNAUT), pose, base);
			} else {
				base[0] = Multiply(Mat34::RotZ(yaw), base[0]);
			}
		};
		stand(0.7f);
		To_World(base, parents, count, stood);
		DeployPoseInput in;
		in.Share = 0.0f;
		float const moved = Evaluate_Deployed_Nodes(row, numbers, pivots, parents, count, in, base, world);
		float worst = 0.0f;
		for (int n = 0; n < count; ++n) {
			for (int k = 0; k < 12; ++k) {
				worst = std::max(worst, std::fabs(world[n].M[k] - stood[n].M[k]));
			}
		}
		Check(worst < 0.01f && moved < 0.01f, "at the start of the build-up the machine stands as it stood");

		stand(0.0f);
		in.Share = 1.0f;
		in.YawRad = 0.5f * PI_F;
		Point const level = Deployed_Point(row, numbers, pivots, parents, count, barrel, in, base, world);
		in.PitchRad = 0.8f;
		Point const raised = Deployed_Point(row, numbers, pivots, parents, count, barrel, in, base, world);
		Check(level.Y > 15.0f && std::fabs(level.X) < 15.0f, "the gun turns to the left");
		Check(raised.Z > level.Z + 8.0f, "and rises");
	}
}

// The poses themselves (meshdeploy.h). The machine stands at heading 0, and nothing is left of its drive.
struct Deployer
{
	DeployRow const * Row;
	float const (*Pivots)[3];
	int const * Parents;
	int Count;
	int Node[RIG_NODES_MAX];
	Mat34 Base[RIG_NODES_MAX];
	Mat34 World[RIG_NODES_MAX];

	explicit Deployer(bool walks)
	{
		RigDesc const & walker = RIG_TABLE[RIG_JUGGERNAUT];
		Row = Find_Deploy(walks ? "JUGGER" : "ART2");
		Pivots = walks ? JUGGERNAUT_PIVOTS : ARTILLERY_PIVOTS;
		Parents = walks ? walker.Parents : ARTILLERY_PARENTS;
		Count = walks ? int(JN_DEPLOY_COUNT) : ARTILLERY_COUNT;
		char const * const * const names = walks ? walker.Nodes : ARTILLERY_NODES;
		Find_Deploy_Nodes(*Row, walks ? RIG_JUGGERNAUT : RIG_VEHICLE, Count, [names](int n) { return names[n]; }, Node);
		for (int n = 0; n < Count; ++n) {
			Base[n] = Mat34::Translation(Pivots[n][0], Pivots[n][1], Pivots[n][2]);
		}
	}

	void Pose(DeployPoseInput const & in)
	{
		Evaluate_Deployed_Nodes(*Row, Node, Pivots, Parents, Count, in, Base, World);
	}

	// At this share of the build-up, with the gun turned and raised as far as that share lets it (Deployed_Step of vehicle3d.cpp).
	void Pose(float share, float yaw, float pitch, float recoil, float kick)
	{
		float const aim = Aim_Share(*Row, share);
		Pose(DeployPoseInput{ share, yaw * aim, pitch * aim, { recoil, recoil, recoil }, kick });
	}

	Point At(int node, float const (&p)[3]) const
	{
		return Apply(World[node], p[0], p[1], p[2]);
	}
};

float Differ(Mat34 const & a, Mat34 const & b)
{
	float worst = 0.0f;
	for (int k = 0; k < 12; ++k) {
		worst = std::max(worst, std::fabs(a.M[k] - b.M[k]));
	}
	return worst;
}

// Points of either machine as deploy.py has them, whose numbers the engine's poses have to give.
struct DeployedPoints
{
	DeployPoseInput In;
	float At[4][3];
};

void Test_Deployed_Poses(void)
{
	if (Find_Deploy("ART2") == nullptr || Find_Deploy("JUGGER") == nullptr) {
		return;		// Test_Deploy has said so.
	}
	Deployer artillery(false);
	Deployer juggernaut(true);
	int const barrel = 4;
	int const foot_l = 7;
	int const foot_r = 10;
	int const stay_flank = 11;
	int const stay_rear = 13;

	// The mouth, the left sole, the post under the rear.
	float const POST[3] = { -17.2f, 2.2f, 1.5f };
	DeployedPoints const GUN[] = {
		{ { 1.0f, 0.0f, 0.0f, { 0.0f }, 0.0f }, { { 34.9f, 0.0f, 15.92f }, { 0.075f, 20.0f, -1.399f }, { -17.2f, 2.2f, -1.4f } } },
		{ { 1.0f, 0.0f, 0.0f, { 1.0f }, 0.0f }, { { 32.148f, 0.0f, 16.201f }, { 0.075f, 20.0f, -1.399f }, { -17.199f, 2.2f, -1.55f } } },
		{ { 1.0f, 0.9f, 0.7f, { 0.5f }, 0.0f }, { { 10.416f, 21.355f, 42.526f }, { 0.075f, 20.0f, -1.399f }, { -17.2f, 2.2f, -1.412f } } },
		{ { 1.0f, -2.4f, 1.3f, { 0.0f }, 0.0f }, { { -10.794f, -3.933f, 55.461f }, { 0.075f, 20.0f, -1.399f }, { -17.2f, 2.2f, -1.4f } } },
		{ { 0.8f, 0.0f, 0.0f, { 0.0f }, 0.0f }, { { 31.833f, 0.0f, 15.92f }, { 0.075f, 20.036f, -1.268f }, { -17.2f, 2.2f, 1.285f } } },
		{ { 0.4f, 0.0f, 0.0f, { 0.0f }, 0.0f }, { { 23.9f, 0.0f, 14.805f }, { 0.075f, 20.635f, 3.077f }, { -17.2f, 2.2f, 1.5f } } },
		{ { 0.2f, 0.0f, 0.0f, { 0.0f }, 0.0f }, { { 23.9f, 0.0f, 13.92f }, { 0.075f, 15.431f, 2.105f }, { -17.2f, 2.2f, 1.5f } } },
	};
	float const SOLE[3] = { 0.0f, 0.8f, 0.0f };
	for (DeployedPoints const & want : GUN) {
		artillery.Pose(want.In);
		Check(Apart(artillery.At(barrel, artillery.Row->Muzzle), { want.At[0][0], want.At[0][1], want.At[0][2] }) < 0.02f, "the Artillery's mouth is where deploy.py has it");
		Check(Apart(artillery.At(foot_l, SOLE), { want.At[1][0], want.At[1][1], want.At[1][2] }) < 0.02f, "and its left foot");
		Check(Apart(artillery.At(stay_rear, POST), { want.At[2][0], want.At[2][1], want.At[2][2] }) < 0.02f, "and the post under its rear");
	}

	// The left mouth, the rear support's foot, a point down the elevating cylinder, one down the left shin.
	float const SUPPORT[3] = { -1.96f, 0.0f, 0.4f };
	float const CYLINDER[3] = { -3.0f, 0.0f, 0.0f };
	float const SHIN[3] = { 0.0f, 0.0f, -3.0f };
	DeployedPoints const TRIPLE[] = {
		{ { 1.0f, 0.0f, 0.2f, { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 33.567f, 4.616f, 27.644f }, { -20.828f, 0.0f, 0.004f }, { 7.486f, 0.0f, 22.065f }, { -2.812f, 8.739f, 4.987f } } },
		{ { 1.0f, 0.0f, 0.6f, { 1.0f, 1.0f, 1.0f }, 1.0f }, { { 23.295f, 4.616f, 36.367f }, { -20.828f, 0.0f, 0.004f }, { 7.696f, 0.0f, 24.548f }, { -2.963f, 8.739f, 4.702f } } },
		{ { 1.0f, 2.0f, 1.2f, { 0.5f, 0.5f, 0.5f }, 0.6f }, { { -14.705f, 11.233f, 47.863f }, { -20.828f, 0.0f, 0.004f }, { -6.128f, 7.726f, 26.992f }, { -2.812f, 8.739f, 4.987f } } },
		{ { 1.0f, -1.1f, 0.0f, { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 18.383f, -30.079f, 22.631f }, { -20.828f, 0.0f, 0.004f }, { 2.218f, -8.324f, 20.923f }, { -2.812f, 8.739f, 4.987f } } },
		{ { 0.8f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 31.855f, 4.616f, 23.838f }, { -20.828f, 0.0f, 0.004f }, { 7.302f, 0.0f, 21.378f }, { -2.812f, 8.739f, 4.987f } } },
		{ { 0.5f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 29.505f, 4.616f, 24.021f }, { -18.653f, 0.0f, 3.62f }, { 7.806f, 0.0f, 22.375f }, { -2.477f, 8.739f, 5.511f } } },
		{ { 0.3f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 30.783f, 4.616f, 25.085f }, { -22.351f, 0.0f, 17.706f }, { 9.023f, 0.0f, 24.806f }, { -1.263f, 8.739f, 6.762f } } },
	};
	for (DeployedPoints const & want : TRIPLE) {
		juggernaut.Pose(want.In);
		Check(Apart(juggernaut.At(JN_BARREL_L, juggernaut.Row->Muzzle), { want.At[0][0], want.At[0][1], want.At[0][2] }) < 0.02f, "the Juggernaut's left mouth is where deploy.py has it");
		Check(Apart(juggernaut.At(JN_PYLON_FOOT, SUPPORT), { want.At[1][0], want.At[1][1], want.At[1][2] }) < 0.02f, "and the foot of its rear support");
		Check(Apart(juggernaut.At(JN_ELEV_ROD, CYLINDER), { want.At[2][0], want.At[2][1], want.At[2][2] }) < 0.02f, "and its elevating cylinders");
		Check(Apart(juggernaut.At(TN_SHIN_L, SHIN), { want.At[3][0], want.At[3][1], want.At[3][2] }) < 0.02f, "and its left shin");
	}

	// Deployed, the Artillery stands on its belts, two feet, four jacks and two posts, all on one ground.
	float const GROUND = -1.4f;
	artillery.Pose(1.0f, 2.0f, 1.0f, 0.0f, 0.0f);
	for (float side : { 1.0f, -1.0f }) {
		int const foot = (side > 0.0f) ? foot_l : foot_r;
		for (float rim : { -1.8f, 1.8f }) {
			Check(Near(Apply(artillery.World[foot], rim, 0.8f * side, 0.0f).Z, GROUND, 0.02f) && Near(Apply(artillery.World[foot], 0.0f, 0.8f * side, rim).Z, GROUND, 0.02f), "the Artillery's feet lie flat on the ground");
		}
		Check(Near(Apply(artillery.World[stay_flank], -10.14f, 10.52f * side, 0.24f).Z, GROUND, 0.06f), "its jacks reach it");
		Check(Near(Apply(artillery.World[stay_rear], -17.2f, 2.2f * side, 1.5f).Z, GROUND, 0.02f), "and so do its posts");
	}

	// So does the Juggernaut on its feet and its rear support.
	juggernaut.Pose(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	Mat34 const stands[2] = { juggernaut.World[TN_FOOT_L], juggernaut.World[TN_FOOT_R] };
	juggernaut.Pose(1.0f, 2.0f, 1.0f, 0.0f, 0.0f);
	Check(Near(Apply(juggernaut.World[TN_FOOT_L], 2.0f, -2.2f, -2.07f).Z, 0.03f, 0.02f) && Near(Apply(juggernaut.World[TN_FOOT_R], 2.0f, 2.2f, -2.07f).Z, 0.03f, 0.02f), "the Juggernaut's soles are on the ground");
	Check(Near(juggernaut.At(JN_PYLON_FOOT, SUPPORT).Z, 0.0f, 0.02f), "and its rear support");

	/*
	 * The whole way there, whatever the gun does: no number that is none, the same pose from the same input, nothing under the
	 * ground, the gun over the deck. The shares run past both ends, as do the elevations.
	 */
	Deployer other[2] = { Deployer(false), Deployer(true) };
	float const LOW[][3] = { { -14.81f, 0.0f, 0.295f }, { -10.32f, 1.17f, -0.87f }, { -10.32f, -1.17f, -0.87f }, { -2.0f, 0.0f, -0.62f }, { 25.76f, 1.25f, 3.09f } };	// Under the gun, from its rear end on.
	float const DECK = 7.8f;		// The top of the Artillery's hull.
	float const EYE_TO_FORK[3] = { JUGGERNAUT_PIVOTS[JN_CRADLE][0] + JUGGERNAUT_PIVOTS[JN_ELEV_ROD][0] - JUGGERNAUT_PIVOTS[JN_ELEV_SLEEVE][0], 0.0f,
		JUGGERNAUT_PIVOTS[JN_CRADLE][2] + JUGGERNAUT_PIVOTS[JN_ELEV_ROD][2] - JUGGERNAUT_PIVOTS[JN_ELEV_SLEEVE][2] };
	bool finite = true;
	bool same = true;
	bool above = true;
	bool planted = true;
	bool clear = true;
	bool joined = true;
	for (int s = -2; s <= 22; ++s) {
		float const share = float(s) / 20.0f;
		for (int y = -6; y <= 6; ++y) {
			for (int p = -1; p <= 8; ++p) {
				for (float shot : { 0.0f, 1.0f }) {
					float const yaw = float(y) * PI_F / 6.0f;
					float const pitch = 0.2f * float(p);
					artillery.Pose(share, yaw, pitch, shot, shot);
					juggernaut.Pose(share, yaw, pitch, shot, shot);
					other[0].Pose(share, yaw, pitch, shot, shot);
					other[1].Pose(share, yaw, pitch, shot, shot);
					for (int walks = 0; walks < 2; ++walks) {
						Deployer const & machine = (walks != 0) ? juggernaut : artillery;
						for (int n = 0; n < machine.Count; ++n) {
							for (float v : machine.World[n].M) {
								finite = finite && std::isfinite(v);
							}
							same = same && std::memcmp(&machine.World[n], &other[walks].World[n], sizeof(Mat34)) == 0;
						}
					}
					if (shot == 0.0f) {		// A shot tips the hull with everything on it.
						for (float rim : { -1.8f, 1.8f }) {
							above = above && Apply(artillery.World[foot_l], 0.0f, 0.8f, rim).Z > GROUND - 0.02f && Apply(artillery.World[foot_r], 0.0f, -0.8f, rim).Z > GROUND - 0.02f;
						}
					}
					above = above && juggernaut.At(JN_PYLON_FOOT, SUPPORT).Z > -0.02f;
					planted = planted && Differ(juggernaut.World[TN_FOOT_L], stands[0]) < 0.01f && Differ(juggernaut.World[TN_FOOT_R], stands[1]) < 0.01f;
					// Before the gun is free it lies as low as on the drive, a little under the edge of the hull.
					bool const risen = share > artillery.Row->AimFrom;
					if (shot == 0.0f || share >= 1.0f) {
						for (float const (&low)[3] : LOW) {
							clear = clear && artillery.At(barrel, low).Z > (risen ? DECK : 7.5f);
						}
					}
					joined = joined && Apart(juggernaut.At(JN_ELEV_SLEEVE, EYE_TO_FORK), Apply(juggernaut.World[JN_ELEV_ROD], 0.0f, 0.0f, 0.0f)) < 0.01f;
				}
			}
		}
	}
	Check(finite, "every pose is made of numbers");
	Check(same, "the same input gives the same pose");
	Check(above, "no foot goes under the ground on its way");
	Check(planted, "the Juggernaut's feet stay where they stand, also at a shot");
	Check(clear, "the Artillery's gun stays over its deck");
	Check(joined, "the Juggernaut's cylinders reach from the house to the mount");

	// The Artillery's gun runs back in 70 ms and is home after 1750.
	Check(Artillery_Run_Back(-5.0) == 0.0f && Artillery_Run_Back(0.0) == 0.0f && Near(Artillery_Run_Back(35.0), 0.5f) && Artillery_Run_Back(100.0) == 1.0f, "the Artillery's gun runs back at once");
	Check(Near(Artillery_Run_Back(950.0), 0.5f) && Near(Artillery_Run_Back(1749.0), 0.0f) && Artillery_Run_Back(1.0e6) == 0.0f, "and comes home slowly");
}

// Both as they get about: the nodes they deploy with lie still.
void Test_Deployers_Move(void)
{
	// The driving Artillery has no turret for the game, so its drawer turns and raises nothing on it (Unit_Draw_Voxel, idleanim.cpp).
	TestVehicle v;
	for (int n = 0; n < ARTILLERY_COUNT; ++n) {
		v.Node(ARTILLERY_NODES[n], ARTILLERY_PARENTS[n], ARTILLERY_PIVOTS[n][0], ARTILLERY_PIVOTS[n][1], ARTILLERY_PIVOTS[n][2]);
	}
	v.Vert(0, 0.0f, 0.0f, -1.4f);
	v.Measure();
	VehiclePoseInput drive;
	drive.Hull = Multiply(Mat34::RotX(0.15f), Mat34::RotZ(0.7f));
	drive.Turret = Mat34::RotZ(2.0f);
	drive.Ground.Dist = 37.0;
	drive.Ground.Turned = 1.5;
	drive.SteerRad = 0.3f;
	drive.FanRad = 1.0f;
	std::vector<Mat34> const driven = v.Pose(drive);
	float worst = 0.0f;
	for (int n = 0; n < ARTILLERY_COUNT; ++n) {
		Mat34 const joint = Mat34::Translation(ARTILLERY_PIVOTS[n][0], ARTILLERY_PIVOTS[n][1], ARTILLERY_PIVOTS[n][2]);
		worst = std::max(worst, Differ(driven[size_t(n)], Multiply((n > 0) ? driven[size_t(ARTILLERY_PARENTS[n])] : drive.Hull, joint)));
	}
	Check(worst < 1.0e-4f, "nothing moves on the driving Artillery");

	// The walking Juggernaut: what a deploying one has besides rides on its parent, and the walk is the one of the model without it.
	if (Find_Deploy("JUGGER") == nullptr) {
		return;
	}
	Deployer juggernaut(true);
	GaitStyleDesc const & gait = Gait_Style(GAIT_JUGGERNAUT);
	bool walks = true;
	bool rides = true;
	for (int k = 0; k < 64; ++k) {
		TitanPoseInput pose;
		pose.BodyYawRad = 0.1f * float(k);
		pose.WalkPhase = float(k % 16) / 16.0f;
		pose.WalkWeight = float(k / 16) / 3.0f;
		pose.StridePx = 18.0f;
		pose.TurretRelRad = 0.05f * float(k % 5);		// As an idle animation has them, and a leap.
		pose.BodyPitchRad = 0.02f * float(k % 3);
		pose.BodyRollRad = 0.02f * float(k % 4);
		pose.Crouch = 0.1f * float(k % 3);
		Mat34 walked[RIG_NODES_MAX];
		Evaluate_Rig_Nodes(RIG_JUGGERNAUT, JUGGERNAUT_PIVOTS, RIG_TABLE[RIG_JUGGERNAUT].Parents, gait, pose, walked);
		Pose_Rig(RIG_JUGGERNAUT, JUGGERNAUT_PIVOTS, gait, pose, juggernaut.Base);
		juggernaut.Pose(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
		for (int n = 0; n < JN_COUNT; ++n) {
			walks = walks && Differ(juggernaut.World[n], walked[n]) < 0.01f;
		}
		for (int n = JN_COUNT; n < JN_DEPLOY_COUNT; ++n) {
			Mat34 const joint = Mat34::Translation(JUGGERNAUT_PIVOTS[n][0], JUGGERNAUT_PIVOTS[n][1], JUGGERNAUT_PIVOTS[n][2]);
			rides = rides && Differ(juggernaut.World[n], Multiply(walked[RIG_TABLE[RIG_JUGGERNAUT].Parents[n]], joint)) < 0.01f;
		}
	}
	Check(walks, "a Juggernaut that begins to deploy goes on from any step it stopped in");
	Check(rides, "with its support and its cylinders folded");
}

void Test_Deployed_More(void)
{
	auto is_finite_mat = [](Mat34 const & m) {
		for (float v : m.M) {
			if (!std::isfinite(v)) return false;
		}
		return true;
	};
	auto check_row_identity = [&](char const * name, int count, int const * parents, char const * const * names, float const (*pivots)[3], RigKind rig, bool wheel_test = false) {
		DeployRow const * row = Find_Deploy(name);
		Check(row != nullptr, "Find_Deploy finds row");
		if (row == nullptr) return;
		int dnode[RIG_NODES_MAX];
		auto name_at = [names](int n) { return names[n]; };
		Check(Find_Deploy_Nodes(*row, rig, count, name_at, dnode), "Find_Deploy_Nodes matches all nodes");
		Check(Find_Rig(count, parents, name_at) == rig, "Find_Rig matches expected rig");
		Mat34 base[RIG_NODES_MAX];
		Mat34 world[RIG_NODES_MAX];
		for (int n = 0; n < count; ++n) {
			base[n] = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
		}
		// At share 0, all matrices must be finite and match rest pose (except Limpet with StartHeight).
		for (float s : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) {
			DeployPoseInput in;
			in.Share = s;
			in.TimeSec = 1.25f;
			in.StartHeight = 0.0f;
			Evaluate_Deployed_Nodes(*row, dnode, pivots, parents, count, in, base, world);
			bool ok = true;
			for (int n = 0; n < count; ++n) ok = ok && is_finite_mat(world[n]);
			Check(ok, "deployed pose is finite");
		}
		if (wheel_test) {
			// Ensure wheel vertical/fore-aft shifts are NOT rotated by initial wheel roll.
			VehicleParts vp;
			for (int n = 0; n < count; ++n) vp.Role[n] = Node_Role(names[n]);
			for (int n = 0; n < count; ++n) {
				base[n] = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
				if (vp.Role[n] == ROLE_WHEEL) {
					base[n] = Multiply(base[n], Mat34::RotY(1.23f));
				}
			}
			DeployPoseInput in;
			in.Share = 0.5f;
			Evaluate_Deployed_Nodes(*row, dnode, pivots, parents, count, in, base, world, &vp);
			bool ok = true;
			for (int n = 0; n < count; ++n) ok = ok && is_finite_mat(world[n]);
			Check(ok, "wheel-roll preserved deploy pose is finite");
		}
	};

	// Sensor Array (LPST / NLPST)
	{
		static constexpr char const * N[14] = { "hull", "wheel_1", "wheel_2", "wheel_3", "wheel_4", "wheel_5", "cover", "boom", "ram", "rams_thin", "head", "dish", "legs_l", "legs_r" };
		static constexpr int P[14] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7, 10, 0, 0 };
		static constexpr float V[14][3] = {
			{0,0,0},{13.35f,0,2.9f},{7,0,2.9f},{-4.95f,0,2.9f},{-10.9f,0,2.9f},{-16.85f,0,2.9f},
			{18.135f,0,9.9245f},{-16.986f,0,13.1905f},{2.5f,0,7.3f},{-1.4f,0,8.4f},
			{29.049f,0,-1.426f},{2.553f,-3.1625f,3.611f},{0,5.6f,0},{0,-5.6f,0}
		};
		check_row_identity("LPST", 14, P, N, V, RIG_VEHICLE, true);
		check_row_identity("NLPST", 14, P, N, V, RIG_VEHICLE, true);
		Check(Near(Find_Deploy("LPST")->AimFrom, SA_HEAD_FROM), "LPST AimFrom matches SA_HEAD_FROM");
		Check(Find_Deploy("LPST")->TallNode != nullptr && std::strcmp(Find_Deploy("LPST")->TallNode, "head") == 0, "LPST TallNode is head");
	}
	// Limpet Drone (LIMPED)
	{
		static constexpr char const * N[12] = { "hull", "leg_1", "leg_2", "leg_3", "leg_4", "egg_1", "egg_2", "egg_3", "lamp", "strobe", "eye_w", "eye_g" };
		static constexpr int P[12] = { -1, 0, 0, 0, 0, 0, 5, 6, 5, 6, 7, 7 };
		static constexpr float V[12][3] = {
			{0,0,0},{5.15f,0,12.85f},{0,5.15f,12.85f},{-5.15f,0,12.85f},{0,-5.15f,12.85f},
			{0,0,14.6f},{0,0,4.2f},{0,0,3.0f},{0,0,2.15f},{0,0,1.45f},{0,0,3.2f},{0,0,3.2f}
		};
		check_row_identity("LIMPED", 12, P, N, V, RIG_VEHICLE, false);
		DeployRow const * row = Find_Deploy("LIMPED");
		int dn[RIG_NODES_MAX];
		Find_Deploy_Nodes(*row, RIG_VEHICLE, 12, [](int i) { return N[i]; }, dn);
		Mat34 base[RIG_NODES_MAX], w0[RIG_NODES_MAX], w1[RIG_NODES_MAX];
		for (int n = 0; n < 12; ++n) base[n] = Mat34::Translation(V[n][0], V[n][1], V[n][2]);
		DeployPoseInput in;
		in.Share = 0.0f; in.StartHeight = 16.0f; in.TimeSec = 0.0f;
		Evaluate_Deployed_Nodes(*row, dn, V, P, 12, in, base, w0);
		Check(Near(w0[0].M[11], 16.0f, 0.01f), "LIMPED share 0 honours StartHeight");
		in.Share = 1.0f; in.TimeSec = 0.0f;
		Evaluate_Deployed_Nodes(*row, dn, V, P, 12, in, base, w1);
		float const ew0 = w1[10].M[11];
		in.TimeSec = 0.5f;
		Evaluate_Deployed_Nodes(*row, dn, V, P, 12, in, base, w1);
		float const ew1 = w1[10].M[11];
		Check(ew0 > ew1 + 1.0f, "LIMPED eye_w rises on blink cycle");
	}
	// Tick Tank (TTNK) dual root + CutGround + BeltWay
	{
		static constexpr char const * N[13] = { "hull", "base", "turret", "barrel", "mast", "rod", "roller", "cover_l", "cover_r", "leaf_l", "leaf_r", "hatch", "earth" };
		static constexpr int P[13] = { -1, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, -1 };
		static constexpr float V[13][3] = {
			{0,0,0},{8,0,8},{0,0,1},{3,0,3.16f},{7.6f,0,3.7f},{11.2f,0,7.5f},{12.6f,0,5.05f},
			{0,0,0},{0,0,0},{-15.94f,4.72f,12.49f},{-15.94f,-4.72f,12.49f},{-11.82f,0,9.9f},{0,0,-2.4f}
		};
		check_row_identity("TTNK", 13, P, N, V, RIG_VEHICLE, false);
		DeployRow const * row = Find_Deploy("TTNK");
		Check(row->CutGround && Near(row->AimFrom, 0.80f), "TTNK sets CutGround and AimFrom 0.80");
		Check(row->BeltWay != nullptr && Near(row->BeltWay(0.70f), 34.0f, 0.01f), "TTNK BeltWay reaches 34 at 0.70");
		int dn[RIG_NODES_MAX];
		Find_Deploy_Nodes(*row, RIG_VEHICLE, 13, [](int i) { return N[i]; }, dn);
		Mat34 base[RIG_NODES_MAX], world[RIG_NODES_MAX];
		Mat34 const hull = Mat34::RotZ(0.5f * PI_F);
		for (int n = 0; n < 13; ++n) {
			base[n] = Mat34::Translation(V[n][0], V[n][1], V[n][2]);
			if (P[n] < 0) base[n] = Multiply(hull, base[n]);
		}
		DeployPoseInput in; in.Share = 1.0f;
		Evaluate_Deployed_Nodes(*row, dn, V, P, 13, in, base, world);
		Check(Near(world[12].M[11], 0.0f, 0.01f), "TTNK earth rises to z=0 when deployed");
		Check(Near(world[12].M[0], hull.M[0], 1.0e-4f), "TTNK earth root inherits hull yaw");
	}
	// Missile Launcher (ICBM) wheel-roll vertical drop + TallNode
	{
		static constexpr char const * N[16] = { "hull", "wheel_1", "wheel_2", "wheel_3", "wheel_4", "wheel_5", "wheel_6", "wheel_7", "wheel_8", "frame", "missile", "claws", "ram_cyl", "ram_rod", "arms", "feet" };
		static constexpr int P[16] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 9, 9, 0, 0, 14 };
		static constexpr float V[16][3] = {
			{0,0,0},{23.8126f,0,2.86f},{17.9872f,0,2.86f},{12.1618f,0,2.86f},{1.4308f,0,2.86f},{-4.5479f,0,2.86f},{-10.5266f,0,2.86f},{-16.4031f,0,2.86f},{-22.3307f,0,2.86f},
			{-29.2292f,0,8.815f},{-5.621f,0,5.6975f},{0,0,0},{22.6884f,0,-0.69875f},{-20.3889f,0,8.11625f},{0,0,0},{0,0,0}
		};
		check_row_identity("ICBM", 16, P, N, V, RIG_VEHICLE, true);
		DeployRow const * row = Find_Deploy("ICBM");
		Check(row->TallNode != nullptr && std::strcmp(row->TallNode, "missile") == 0, "ICBM TallNode is missile");
		VehicleParts vp;
		for (int n = 0; n < 16; ++n) vp.Role[n] = Node_Role(N[n]);
		int dn[RIG_NODES_MAX];
		Find_Deploy_Nodes(*row, RIG_VEHICLE, 16, [](int i) { return N[i]; }, dn);
		Mat34 base[RIG_NODES_MAX], world[RIG_NODES_MAX];
		for (int n = 0; n < 16; ++n) {
			base[n] = Mat34::Translation(V[n][0], V[n][1], V[n][2]);
			if (vp.Role[n] == ROLE_WHEEL) base[n] = Multiply(base[n], Mat34::RotY(0.5f * PI_F));
		}
		DeployPoseInput in; in.Share = 1.0f;
		Evaluate_Deployed_Nodes(*row, dn, V, P, 16, in, base, world, &vp);
		// Wheel center stays at exact AXLE x and ground height z=2.86 even after hull lifted 0.35 and wheel rolled 90 deg.
		Check(Near(world[1].M[3], 23.8126f, 0.01f) && Near(world[1].M[11], 2.86f, 0.01f), "ICBM wheel_1 stays planted without rotating drop");
	}
	// Stealth Generator (SGEN)
	{
		static constexpr char const * N[16] = { "hull", "drum", "cab", "shell_1", "shell_2", "wheel_1", "wheel_2l", "wheel_2r", "wheel_3l", "wheel_3r", "wheel_4", "wheel_5", "cover_l", "cover_r", "apron_1", "apron_2" };
		static constexpr int P[16] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 14 };
		static constexpr float V[16][3] = {
			{0,0,0},{-14.9008f,-0.8f,12.373f},{14.1f,-0.8f,3.26f},{5.36f,-0.8f,8.4f},{-2.79f,-0.8f,8.4f},
			{14.1f,-0.8f,3.26f},{5.2f,7.525f,3.26f},{5.2f,-9.125f,3.26f},{-2.95f,7.525f,3.26f},{-2.95f,-9.125f,3.26f},
			{-12.2f,-0.8f,3.26f},{-17.98f,-0.8f,3.26f},{1.12f,4.71f,6.64f},{1.12f,-6.31f,6.64f},{-14.1f,1.0f,4.12f},{0.7f,0.19f,-0.23f}
		};
		check_row_identity("SGEN", 16, P, N, V, RIG_VEHICLE, true);
		Check(Near(StealthGen_Glow(0.0f, 0.0f), 0.0f) && Near(StealthGen_Glow(0.86f, 0.0f), 1.0f), "StealthGen_Glow ramps on");
		Check(Near(StealthGen_Glow(1.0f, 0.0f), 0.55f) && Near(StealthGen_Glow(1.0f, 0.7f), 1.0f), "StealthGen_Glow pulses 0.55..1.0");
	}
	// Core Defender (DEFENDER)
	{
		Check(Find_Deploy("DEFENDER") != nullptr, "Find_Deploy finds DEFENDER");
		Check(Find_Rig(CDN_COUNT, CORE_DEFENDER_PARENTS, [](int i) { return CORE_DEFENDER_NODES[i]; }) == RIG_CORE_DEFENDER, "Find_Rig finds RIG_CORE_DEFENDER");
		Mat34 w0[CDN_COUNT], w1[CDN_COUNT];
		CoreDefender::Evaluate_Fold(0.0f, Mat34::Identity(), w0);
		CoreDefender::Evaluate_Fold(1.0f, Mat34::Identity(), w1);
		Check(std::fabs(w0[CDN_GUN].M[0]) < 1.0e-5f && std::fabs(w0[CDN_SHELL_L].M[0]) < 1.0e-5f, "DEFENDER fold-only parts hidden at share 0");
		Check(std::hypot(w1[CDN_GUN].M[0], w1[CDN_GUN].M[4]) > 0.99f || std::fabs(w1[CDN_GUN].M[0]) > 0.99f, "DEFENDER gun scaled to 1 at share 1");
		Check(std::hypot(w1[CDN_SHELL_L].M[0], w1[CDN_SHELL_L].M[4]) > 0.99f, "DEFENDER shell_l scaled to 1 at share 1");
		Check(std::hypot(w1[CDN_SHELL_R].M[0], w1[CDN_SHELL_R].M[4]) > 0.99f, "DEFENDER shell_r scaled to 1 at share 1");
	}
}

void Test_Special_Models(void)
{
	// Repair Vehicle articulated crane: responsiveness, 3D surface contact, pre-aim, and claw cycle
	{
		float j0[RepairArm::J_COUNT] = {};
		float v0[RepairArm::J_COUNT] = {};
		float goal[RepairArm::J_COUNT] = {};
		RepairArm::Compute_Joints(1.0f, 30.0f, 30.0f, 10.0f, 1.5f, goal);
		for (int i = 0; i < 60; ++i) {
			RepairArm::Follow(j0, v0, goal, 0.05f);
		}
		Mat34 mats[RepairArm::N_COUNT];
		RepairArm::Matrices(j0, mats);
		float tip[3];
		RepairArm::Tip_Point(mats, tip);
		bool ok = true;
		for (float c : tip) ok = ok && std::isfinite(c);
		Check(ok && RepairArm::Burns(1.0f, 1.5f) > 0.9f && RepairArm::Burns(0.5f, 1.5f) == 0.0f, "RepairArm solves, follows, and burns during weld");
		Check(RepairArm::Burns(1.0f, 0.0f) == 0.0f && RepairArm::Burns(1.0f, 0.25f) > 0.9f, "RepairArm ignites immediately after arrival, never at t=0");
		Check(RepairArm::Burns(1.0f, 6.6f) == 0.0f, "RepairArm lamp stays dark during mid-cycle claw grip");
		Check(RepairArm::Cycle_Seconds(90.0f) < 1.0f, "RepairArm broadside unfold cycle is responsive");

		// Solid hull heightfield for a Tick Tank parked broadside 1 cell left of Repair.
		RepairArm::SurfaceGrid tank_surf;
		tank_surf.Valid = true;
		tank_surf.Lo[0] = -18.0f; tank_surf.Hi[0] = 18.0f;
		tank_surf.Lo[1] = -12.0f; tank_surf.Hi[1] = 12.0f;
		std::fill(tank_surf.Z, tank_surf.Z + RepairArm::SurfaceGrid::DIM * RepairArm::SurfaceGrid::DIM, 13.0f);

		RepairArm::ContactTarget const c_near = RepairArm::Resolve_Surface_Contact(0.0f, 34.0f, 0.0f, 0.0f, &tank_surf, 12.0f, 10.0f, 0.5f);
		Check(c_near.Touching && c_near.ShortGap < 0.01f && c_near.Z > 12.5f && c_near.Z < 14.5f,
			"RepairArm resolves physical armor contact on broadside patient surface");

		// Full unfold + follow arrives quickly and places the lamp tip right on the tank's armor.
		float jc[RepairArm::J_COUNT] = {};
		float vc[RepairArm::J_COUNT] = {};
		float work = 0.0f;
		float const rate = RepairArm::Cycle_Seconds(90.0f);
		float elapsed = 0.0f;
		bool arrived = false;
		for (int step = 0; step < 120; ++step) {
			float const dt = 1.0f / 60.0f;
			elapsed += dt;
			work = std::min(1.0f, work + dt / rate);
			RepairArm::Compute_Contact_Joints(work, c_near, 0.5f, goal);
			RepairArm::Follow(jc, vc, goal, dt);
			if (work >= 1.0f && RepairArm::Arrived(jc, goal)) {
				arrived = true;
				break;
			}
		}
		Check(arrived && elapsed < 1.25f, "RepairArm unfolds and arrives at broadside contact within 1.25s");
		RepairArm::Matrices(jc, mats);
		RepairArm::Tip_Point(mats, tip);
		float const tip_err = std::sqrt((tip[0] - c_near.X) * (tip[0] - c_near.X)
			+ (tip[1] - c_near.Y) * (tip[1] - c_near.Y) + (tip[2] - c_near.Z) * (tip[2] - c_near.Z));
		Check(tip_err < 1.5f, "RepairArm lamp tip physically meets the resolved armor contact point");

		// Narrow Recon Bike: lateral weld offset W1 stays clamped on solid bike metal.
		RepairArm::SurfaceGrid bike_surf;
		bike_surf.Valid = true;
		bike_surf.Lo[0] = -14.0f; bike_surf.Hi[0] = 14.0f;
		bike_surf.Lo[1] = -6.0f; bike_surf.Hi[1] = 6.0f;
		std::fill(bike_surf.Z, bike_surf.Z + RepairArm::SurfaceGrid::DIM * RepairArm::SurfaceGrid::DIM, 9.0f);
		RepairArm::ContactTarget const c_bike = RepairArm::Resolve_Surface_Contact(0.0f, 34.0f, 0.5f * PI_F, 0.0f, &bike_surf, 8.0f, 8.0f, 3.5f);
		Check(c_bike.Touching && std::fabs(c_bike.X) <= 7.0f, "RepairArm clamps lateral weld spots onto narrow bike hull");

		// Tall walker (Titan Z=48): welds reachable flank instead of sky.
		RepairArm::SurfaceGrid tall_surf = tank_surf;
		std::fill(tall_surf.Z, tall_surf.Z + RepairArm::SurfaceGrid::DIM * RepairArm::SurfaceGrid::DIM, 48.0f);
		RepairArm::ContactTarget const c_tall = RepairArm::Resolve_Surface_Contact(0.0f, 34.0f, 0.0f, 0.0f, &tall_surf, 12.0f, 10.0f, 0.5f);
		Check(c_tall.Touching && c_tall.Z <= 19.5f && c_tall.Z >= 12.0f, "RepairArm contacts reachable side armor on tall walkers");

		// 2-cell patient reports out-of-contact cleanly and extends arm clearly past front bumper within RAM_MAX.
		RepairArm::ContactTarget const c_far = RepairArm::Resolve_Surface_Contact(0.0f, 68.0f, 0.0f, 0.0f, &tank_surf, 12.0f, 10.0f, 0.5f);
		Check(!c_far.Touching && c_far.ShortGap > 2.0f, "RepairArm reports non-contact for 2-cell fallback patient");
		RepairArm::ContactTarget const c_far_fwd = RepairArm::Resolve_Surface_Contact(68.0f, 0.0f, 0.0f, 0.0f, &tank_surf, 12.0f, 10.0f, 0.5f);
		float far_goal[RepairArm::J_COUNT] = {};
		RepairArm::Compute_Contact_Joints(1.0f, c_far_fwd, 0.5f, far_goal);
		RepairArm::Matrices(far_goal, mats);
		RepairArm::Tip_Point(mats, tip);
		Check(far_goal[RepairArm::J_RAM] <= RepairArm::RAM_MAX + 1e-4f && tip[0] > 19.0f && tip[2] > 13.5f,
			"RepairArm 2-cell fallback extends clearly past front nose inside IK envelope");

		// Pre-aim poised stance keeps boom stowed while lifting and turning turntable.
		float ready[RepairArm::J_COUNT] = {};
		RepairArm::Compute_Ready_Joints(0.0f, 34.0f, ready);
		Check(Near(ready[RepairArm::J_LIFT], 1.0f, 1e-4f) && ready[RepairArm::J_TURN] > 60.0f && Near(ready[RepairArm::J_BOOM], 0.0f, 1e-4f),
			"RepairArm pre-aim lifts and slews turntable while keeping upper arm stowed");

		// Sub-stepped Follow remains finite and converges even with large 0.2s frame dt.
		float jl[RepairArm::J_COUNT] = {};
		float vl[RepairArm::J_COUNT] = {};
		for (int i = 0; i < 15; ++i) {
			RepairArm::Follow(jl, vl, goal, 0.2f);
		}
		bool finite_large_dt = true;
		for (float x : jl) finite_large_dt = finite_large_dt && std::isfinite(x);
		Check(finite_large_dt && RepairArm::Arrived(jl, goal), "RepairArm sub-stepped Follow stays stable at large dt");
	}
	// Dropship & Montauk
	Check(Near(Dropship_Engine_Pitch(0.0f), 0.0f) && Near(Dropship_Engine_Pitch(1.0f), -0.5f * PI_F), "Dropship engine tilts -90 deg");
	Check(Near(Dropship_Door_Lift(0.0f), 0.0f) && Near(Dropship_Door_Lift(1.0f), 4.85f), "Dropship door lifts 4.85");
	Check(Near(Montauk_Mouth_Rad(0.0f), 14.0f * PI_F / 180.0f) && Near(Montauk_Mouth_Rad(1.0f), 0.0f), "Montauk hood closes/opens 14 deg");
	Check(Near(Montauk_Ramp_Rad(0.0f), 0.0f) && Near(Montauk_Ramp_Rad(1.0f), -121.0f * PI_F / 180.0f), "Montauk ramp drops 121 deg");
	// Hunter-Seeker
	{
		HunterSeeker::Sway sw;
		for (int i = 0; i < 30; ++i) sw.Step(0.033f, 1.0f, 90.0f);
		Mat34 hm[HunterSeeker::N_COUNT];
		HunterSeeker::Pose(1.2f, 1.0f, sw, 0.25f, false, hm);
		bool ok = true;
		for (int n = 0; n < HunterSeeker::N_COUNT; ++n) {
			for (float c : hm[n].M) ok = ok && std::isfinite(c);
		}
		Check(ok && sw.Bank > 0.0f, "HunterSeeker sway and pose are valid");
	}
	// Drop Pod
	{
		Mat34 pf[DropPod::N_COUNT], po[DropPod::N_COUNT];
		DropPod::Fall(0, 1000.0f, pf);
		DropPod::Open(1.0f, 0, po);
		Check(Near(DropPod::Slam(0.0f), 0.0f) && Near(DropPod::Slam(1.0f), 1.0f), "DropPod slam bounds");
		Check(std::isfinite(pf[0].M[0]) && Near(po[0].M[11], DropPod::HIGH, 0.01f), "DropPod fall and open poses");
	}
	// Core Defender walk/fire
	{
		Mat34 dm[CDN_COUNT];
		CoreDefender::PoseInput in;
		in.Phase = 0.25f; in.Moving = 1.0f;
		CoreDefender::Evaluate_Nodes(in, dm);
		Check(std::isfinite(dm[CDN_FOOT_L].M[11]) && std::isfinite(dm[CDN_FORE_R].M[3]), "CoreDefender walk evaluates");
		in.Moving = 0.0f; in.Firing = true; in.FireTick = 8.0f;
		CoreDefender::Evaluate_Nodes(in, dm);
		Check(std::isfinite(dm[CDN_FORE_R].M[3]), "CoreDefender fire evaluates");
	}
	// Barrel recoil scaling and muzzle/lamp table entries
	Check(Near(Barrel_Recoil_Scale("TDJEEP"), 0.4f) && Near(Barrel_Recoil_Scale("TDM113"), 0.4f), "MG barrel recoil scale 0.4");
	Check(Near(Barrel_Recoil_Scale("BGGY"), 0.4f), "the buggy's guns kick as little as the Humvee's");
	{
		// The buggy's guns turn on their stand, though the voxel has no axis for them, and their mouths go round with them.
		float const pivots[3][3] = { { 0.0f, 0.0f, 0.0f }, { BGGY_STAND, 0.0f, 15.87f }, { BGGY_PIN - BGGY_STAND, 0.0f, 0.73f } };
		int const parents[3] = { -1, 0, 1 };
		VehicleParts parts;
		parts.Role[1] = ROLE_TURRET;
		parts.Role[2] = ROLE_BARREL;
		parts.HasTurret = parts.HasBarrel = true;
		VehiclePoseInput in;
		in.HasTurret = true;
		in.TurretX = Turret_Axis("BGGY", 0.0f);
		MuzzlePlace const & guns = *Find_Muzzle("BGGY", false);
		bool stands = true;
		bool reaches = true;
		for (int k = 0; k < 8; k++) {
			float const turned = float(k) * PI_F / 4.0f;
			in.Turret = Multiply(Mat34::Translation(in.TurretX, 0.0f, 0.0f), Mat34::RotZ(turned));
			Mat34 world[RIG_NODES_MAX];
			Evaluate_Vehicle_Nodes(parts, pivots, parents, 3, in, world);
			stands = stands && Near(world[1].M[3], BGGY_STAND) && Near(world[1].M[7], 0.0f);
			float mouth[2][3];
			for (int side = 0; side < 2; side++) {
				float local[3];
				Muzzle_Point(guns, side, 0u, local);
				world[2].Transform_Point(local[0], local[1], local[2], mouth[side][0], mouth[side][1], mouth[side][2]);
			}
			float const x = 0.5f * (mouth[0][0] + mouth[1][0]) - BGGY_STAND;
			float const y = 0.5f * (mouth[0][1] + mouth[1][1]);
			reaches = reaches && Near(x, 7.23f * std::cos(turned)) && Near(y, 7.23f * std::sin(turned)) && Near(mouth[0][2], 17.0f);
		}
		Check(stands, "the buggy's turret stays on its stand, whichever way it turns");
		Check(reaches, "and the shots leave where its guns point");
		Check(Turret_Axis("HVR", -8.0f) == -8.0f && Turret_Axis(nullptr, 1.0f) == 1.0f, "every other turret turns where art.ini has it");
	}
	Check(Near(Barrel_Recoil_Scale("TDMLRS"), 0.5f) && Near(Barrel_Recoil_Scale("HVR"), 0.5f), "MLRS/HVR barrel recoil scale 0.5");
	Check(Near(Barrel_Recoil_Scale("TD1TNK"), 2.0f) && Near(Barrel_Recoil_Scale("TTNK"), 2.0f), "Light tank/TTNK recoil scale 2.0");
	Check(Near(Barrel_Recoil_Scale("TD2TNK"), 2.5f) && Near(Barrel_Recoil_Scale("TD4TNK"), 2.5f) && Near(Barrel_Recoil_Scale("4TNK"), 2.5f), "Medium/Mammoth recoil scale 2.5");
	Check(Near(Barrel_Recoil_Scale("TDARTY"), 2.6f), "TDARTY recoil scale 2.6");
	for (char const * m : { "TD1TNK", "TD2TNK", "TD4TNK", "4TNK", "TDJEEP", "TDM113", "TDMLRS", "TDARTY", "TDFTNK", "FTNK", "DEFENDER" }) {
		Check(Find_Muzzle(m, false, 0) != nullptr, "MUZZLE_PLACES entry present");
	}
	Check(Find_Muzzle("TD4TNK", false, 1) != nullptr && Find_Muzzle("4TNK", false, 1) != nullptr, "Mammoth secondary muzzle present");
	for (char const * m : { "TD1TNK", "TD2TNK", "TD4TNK", "4TNK", "TDJEEP", "TDM113", "TDMLRS", "TDARTY", "TDFTNK", "FTNK", "MNTK",
			"BGGY", "SGEN", "DEFENDER", "REAPER", "MMCH", "SMECH", "DSHP", "SCRIN", "ORCA", "ORCAB", "ORCAB_2", "ORCATRAN", "HVR", "LPST", "NLPST" }) {
		Check(Find_Lamps(m) != nullptr, "LAMP_PLACES entry present");
	}
	Check(Find_Lamps("MMCH") != nullptr && Find_Lamps("MMCH")->Head.OnTurret && Find_Lamps("MMCH")->Tail.OnTurret, "MMCH lamps ride turret");
	Check(Find_Lamps("ORCATRAN") != nullptr && !Find_Lamps("ORCATRAN")->Head.One && Find_Lamps("ORCATRAN")->Head.Y > 3.0f, "ORCATRAN has paired nose lights");
	Check(Find_Lamps("MNTK") != nullptr && Find_Lamps("MNTK")->Head.X > 20.0f && Find_Lamps("MNTK")->Tail.X < -35.0f, "MNTK hood and tail lamps");
	Check(Find_Exhaust("TRUCKA") != nullptr && Find_Exhaust("TRUCKA")->Style == EXHAUST_STACK, "TRUCKA vertical stack exhaust");
	Check(Find_Exhaust("TDARTY") != nullptr && Find_Exhaust("TDARTY")->Style == EXHAUST_SIDE, "TDARTY side exhaust");
	Check(Find_Exhaust("BUS") != nullptr && Find_Exhaust("BUS")->Style == EXHAUST_REAR, "BUS rear exhaust");
	for (char const * m : { "MONOENG", "MONOCAR", "CARGOCAR", "HVR", "LIMPED", "GGHUNT", "LANDMINE", "APCW" }) {
		Check(Find_Exhaust(m) != nullptr && Find_Exhaust(m)->Style == EXHAUST_NONE, "non-combustion vehicle exhaust suppressed");
	}
	MuzzlePlace const * rep = Find_Muzzle("REPAIR", false, 0);
	Check(rep != nullptr && std::strcmp(rep->Node[0], "lamp") == 0 && Near(rep->X, 0.510f, 0.002f), "REPAIR muzzle moved to lamp tip");

	// Cradle + recoil + tracking equilibrator cylinders (TDARTY v2 rig)
	{
		TestVehicle arty;
		int const hull = arty.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		int const cradle = arty.Node("cradle", hull, -8.6f, 0.0f, 11.4f);
		int const barrel = arty.Node("barrel", cradle, 0.0f, 0.0f, 0.0f);
		int const flash = arty.Node("flash", barrel, 36.0f, 0.0f, 0.0f);
		int const sleeve = arty.Node("elev_sleeve", hull, -10.45f, 0.0f, 13.95f);
		int const rod = arty.Node("elev_rod", cradle, 10.2f, 0.0f, 0.25f);
		arty.Vert(hull, 0.0f, 0.0f, 0.0f);
		arty.Measure();
		Check(arty.Parts.HasCradle && arty.Parts.CradleNode == cradle && arty.Parts.ElevSleeveNode == sleeve && arty.Parts.ElevRodNode == rod, "cradle and equilibrator roles detected");
		for (float deg : { 0.0f, 15.0f, 30.0f, 45.0f }) {
			VehiclePoseInput in;
			float const rad = deg * PI_F / 180.0f;
			in.BarrelPitchRad = rad;
			in.BarrelBack = 2.2f;
			std::vector<Mat34> const w = arty.Pose(in);
			Point const f = Apply(w[flash], 0.0f, 0.0f, 0.0f);
			// Barrel recoils straight along cradle axis without double-pitching.
			float const len = 36.0f - 2.2f;
			Check(Near(f.X, -8.6f + len * std::cos(rad), 0.01f) && Near(f.Z, 11.4f + len * std::sin(rad), 0.01f), "cradle barrel elevates once and recoils along bore");
			// Sleeve far tip (at rest vector fork+cradle-sleeve) reaches the elevated cradle fork pivot.
			float const ex = -8.6f + 10.2f - (-10.45f);
			float const ez = 11.4f + 0.25f - 13.95f;
			Point const tip = Apply(w[sleeve], ex, 0.0f, ez);
			Point const fork_w = Apply(w[cradle], 10.2f, 0.0f, 0.25f);
			Check(Apart(tip, fork_w) < 0.01f, "elev_sleeve tracks cradle fork pivot");
			Point const rod_eye = Apply(w[rod], -ex, 0.0f, -ez);
			Check(Apart(rod_eye, Point{ -10.45f, 0.0f, 13.95f }) < 0.01f, "elev_rod tracks hull horn pivot");
		}
	}

	// Ground-contact footprint measurement: twin-belt, twin-wheel axle pair, and single-track bike
	{
		TestVehicle belt_v;
		int const h = belt_v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		belt_v.Pitch = 1.2f;
		belt_v.Vert(h, -12.0f, 6.0f, 0.0f, -1.2f);
		belt_v.Vert(h, 10.0f, 9.0f, 0.0f, -1.2f);
		belt_v.Vert(h, -12.0f, -6.0f, 0.0f, -1.2f);
		belt_v.Vert(h, 10.0f, -9.0f, 0.0f, -1.2f);
		belt_v.Measure();
		Check(belt_v.Parts.HasContact && Near(belt_v.Parts.ContactRearX, -12.0f) && Near(belt_v.Parts.ContactFrontX, 10.0f)
			&& Near(belt_v.Parts.ContactLeftY, 7.5f) && Near(belt_v.Parts.ContactRightY, -7.5f) && Near(belt_v.Parts.ContactWidth, 3.0f), "twin-belt contact footprint");

		TestVehicle axle_v;
		int const ah = axle_v.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		int const wf = axle_v.Node("wheel_1", ah, 11.0f, 0.0f, 3.0f);
		int const wr = axle_v.Node("wheel_2", ah, -11.0f, 0.0f, 3.0f);
		for (int n : { wf, wr }) {
			for (float side : { -7.0f, -5.0f, 5.0f, 7.0f }) {
				axle_v.Vert(n, 0.0f, side, -3.0f);
				axle_v.Vert(n, 0.0f, side, 3.0f);
			}
		}
		axle_v.Measure();
		Check(axle_v.Parts.HasContact && Near(axle_v.Parts.ContactLeftY, 6.0f) && Near(axle_v.Parts.ContactRightY, -6.0f) && Near(axle_v.Parts.ContactWidth, 2.0f), "axle-pair wheel contact footprint");

		TestVehicle bike;
		int const bh = bike.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		int const bw1 = bike.Node("wheel_f", bh, 10.0f, 0.0f, 3.0f);
		int const bw2 = bike.Node("wheel_r", bh, -10.0f, 0.0f, 3.0f);
		for (int n : { bw1, bw2 }) {
			for (float side : { -1.2f, 1.2f }) {
				bike.Vert(n, 0.0f, side, -3.0f);
				bike.Vert(n, 0.0f, side, 3.0f);
			}
		}
		bike.Measure();
		Check(bike.Parts.HasContact && bike.Parts.ContactLeftY == 0.0f && bike.Parts.ContactRightY == 0.0f && Near(bike.Parts.ContactWidth, 2.4f), "single-track bike contact footprint");
	}
}

void Test_Transport_Doors(void)
{
	// Case-insensitive rear and front ramp / door node detection and unrelated node exclusion.
	for (char const * match : { "ramp", "RAMP", "Ramp", "rear_door", "REAR_DOOR", "Rear_Door", "door", "DOOR", "hatch", "HATCH", "rear_ramp", "Rear_Hatch", "front_ramp", "FRONT_DOOR", "bow_ramp" }) {
		Check(Is_Transport_Door_Node(match), "transport ramp/door node name matched case-insensitively");
	}
	for (char const * unrelated : { "", "hull", "turret", "barrel", "wheel_rl", "drill", "flank_doors", "door_l", "door_r", "fan_l" }) {
		Check(!Is_Transport_Door_Node(unrelated), "unrelated vehicle node name excluded from transport door hinge");
	}
	Check(!Is_Transport_Door_Node(nullptr), "null node name excluded from transport door hinge");

	// Hinge rotation at TransportDoor = 0.0, 0.5, 1.0 across all supported rear door node names,
	// verifying hull, turret, barrel, cupola hatch on turret, wheel_rl, and drill never hinge.
	for (char const * door_name : { "ramp", "Rear_Door", "DOOR", "Hatch" }) {
		TestVehicle apc;
		int const hull = apc.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		int const turret = apc.Node("turret", hull, 0.0f, 0.0f, 14.9f);
		int const barrel = apc.Node("barrel", turret, 2.6f, 0.0f, 3.0f);
		int const cupola = apc.Node("hatch", turret, 0.0f, 1.5f, 2.0f);
		int const wheel_rl = apc.Node("wheel_rl", hull, -11.0f, 8.0f, 3.2f);
		int const drill = apc.Node("drill", hull, 17.0f, 0.0f, 7.6f);
		int const rear_door = apc.Node(door_name, hull, -19.43f, 0.0f, 4.30f);
		apc.Vert(hull, 0.0f, 0.0f, 0.0f);
		apc.Vert(wheel_rl, 3.0f, 0.0f, 0.0f);
		apc.Vert(rear_door, 0.0f, 0.0f, 9.90f);
		apc.Measure();

		Check(apc.Parts.HasTransportDoor, "hull-mounted rear door node detected");
		Check((apc.Parts.TransportDoorNodes & (1u << unsigned(rear_door))) != 0u, "rear door node bit set");
		for (int other : { hull, turret, barrel, cupola, wheel_rl, drill }) {
			Check((apc.Parts.TransportDoorNodes & (1u << unsigned(other))) == 0u, "unrelated or turret-parented node not marked as transport door");
		}

		VehiclePoseInput in0, in_half, in_full;
		in0.HasTurret = in_half.HasTurret = in_full.HasTurret = true;
		in0.TransportDoor = 0.0f;
		in_half.TransportDoor = 0.5f;
		in_full.TransportDoor = 1.0f;

		std::vector<Mat34> const w0 = apc.Pose(in0);
		std::vector<Mat34> const wh = apc.Pose(in_half);
		std::vector<Mat34> const wf = apc.Pose(in_full);

		// Hinge pivot stays pinned while upper door tip swings backward (-X) and downward (-Z) onto the ground.
		Check(Apart(Apply(w0[rear_door], 0.0f, 0.0f, 0.0f), Point{ -19.43f, 0.0f, 4.30f }) < 1.0e-4f, "closed door hinge at pivot");
		Check(Apart(Apply(wh[rear_door], 0.0f, 0.0f, 0.0f), Point{ -19.43f, 0.0f, 4.30f }) < 1.0e-4f, "half-open door hinge stays pinned");
		Check(Apart(Apply(wf[rear_door], 0.0f, 0.0f, 0.0f), Point{ -19.43f, 0.0f, 4.30f }) < 1.0e-4f, "open door hinge stays pinned");

		Point const tip0 = Apply(w0[rear_door], 0.0f, 0.0f, 9.90f);
		Point const tiph = Apply(wh[rear_door], 0.0f, 0.0f, 9.90f);
		Point const tipf = Apply(wf[rear_door], 0.0f, 0.0f, 9.90f);
		Check(Near(tip0.X, -19.43f) && Near(tip0.Z, 14.20f), "closed door tip stands upright at lintel");
		Check(tiph.X < -27.0f && tiph.Z < 11.0f && tiph.Z > 5.0f, "half-open door tip swings aft and midway down");
		Check(tipf.X < -28.5f && tipf.Z < 1.5f, "fully open door tip lowers onto ground behind hull");
		Check(Near(tiph.X, -19.43f + 9.90f * std::sin(Transport_Door_Rad(0.5f)), 1.0e-3f)
			&& Near(tiph.Z, 4.30f + 9.90f * std::cos(Transport_Door_Rad(0.5f)), 1.0e-3f), "half-open hinge matches RotY");
		Check(Near(tipf.X, -19.43f + 9.90f * std::sin(Transport_Door_Rad(1.0f)), 1.0e-3f)
			&& Near(tipf.Z, 4.30f + 9.90f * std::cos(Transport_Door_Rad(1.0f)), 1.0e-3f), "full-open hinge matches RotY");

		float worst_other = 0.0f;
		for (int other : { hull, turret, barrel, cupola, wheel_rl, drill }) {
			for (int k = 0; k < 12; ++k) {
				worst_other = std::max(worst_other, std::fabs(w0[size_t(other)].M[k] - wh[size_t(other)].M[k]));
				worst_other = std::max(worst_other, std::fabs(w0[size_t(other)].M[k] - wf[size_t(other)].M[k]));
			}
		}
		Check(worst_other < 1.0e-6f, "hull, turret, barrel, cupola hatch, wheels, and drill are untouched by TransportDoor");
	}

	// Measured TSM hull doorway table entries & ground-aware rigged ramp opening angle (bow for APC/APCW, stern for others).
	Check(Near(Transport_Door_Rad(1.0f), -TRANSPORT_DOOR_OPEN_RAD, 1.0e-5f), "default Transport_Door_Rad(-108 deg) preserved when unspecified");
	Check(Near(Transport_Door_Rad(1.0f, static_cast<TransportDoorPlace const *>(nullptr)), -TRANSPORT_DOOR_OPEN_RAD, 1.0e-5f), "null TransportDoorPlace falls back to -108 deg");
	for (char const * model : { "APC", "APC_2", "APCW" }) {
		TransportDoorPlace const * const place = Find_Transport_Door(model);
		Check(place != nullptr && place->Front && place->HingeX > 13.0f && place->LeanX > 0.0f && place->HalfWidth >= 3.5f
			&& place->TopZ > place->HingeZ && place->HingeZ >= place->GroundZ, "front bow TRANSPORT_DOOR_PLACES entry valid");
		if (place != nullptr) {
			float const full_rad = Transport_Door_Full_Open_Rad(*place);
			Check(full_rad >= TRANSPORT_DOOR_FRONT_MIN_OPEN_RAD - 1.0e-5f && full_rad <= TRANSPORT_DOOR_FRONT_MAX_OPEN_RAD + 1.0e-5f && full_rad > 0.0f,
				"bow ramp full-open angle has positive RotY sign within [+25 deg, +125 deg]");
			Check(Near(Transport_Door_Rad(1.0f, *place), full_rad, 1.0e-5f)
				&& Near(Transport_Door_Rad(0.5f, place), 0.5f * full_rad, 1.0e-5f),
				"Transport_Door_Rad preserves positive bow ramp opening angle");
		}
	}
	for (char const * model : { "SAPC", "TDM113", "MNTK" }) {
		TransportDoorPlace const * const place = Find_Transport_Door(model);
		Check(place != nullptr && !place->Front && place->HingeX < -13.0f && place->HalfWidth > 3.5f
			&& place->TopZ > place->HingeZ && place->HingeZ >= place->GroundZ, "stern TRANSPORT_DOOR_PLACES entry valid");
		if (place != nullptr) {
			float const full_rad = Transport_Door_Full_Open_Rad(*place);
			Check(full_rad <= TRANSPORT_DOOR_MAX_OPEN_RAD + 1.0e-5f && full_rad >= TRANSPORT_DOOR_MIN_OPEN_RAD - 1.0e-5f && full_rad < 0.0f,
				"stern ground-aware full-open angle clamped within [-125 deg, -85 deg] with negative RotY sign");
			Check(Near(Transport_Door_Rad(1.0f, *place), full_rad, 1.0e-5f)
				&& Near(Transport_Door_Rad(0.5f, place), 0.5f * full_rad, 1.0e-5f),
				"Transport_Door_Rad scales stern hull-specific ground-contact angle cleanly");
		}
	}

	// Ground-contact accuracy of rigged front bow ramp (APC, APCW) and stern ramp (SAPC, TDM113, MNTK).
	for (char const * model : { "APC", "APCW", "SAPC", "TDM113", "MNTK" }) {
		TransportDoorPlace const * const place = Find_Transport_Door(model);
		Check(place != nullptr, "transport place lookup succeeds for ground-contact test");
		if (place == nullptr) {
			continue;
		}
		float const dz = place->TopZ - place->HingeZ;
		float const ramp_len = std::hypot(place->LeanX, dz);
		TestVehicle hull_rig;
		int const hull = hull_rig.Node("hull", -1, 0.0f, 0.0f, 0.0f);
		int const ramp = hull_rig.Node("ramp", hull, place->HingeX, 0.0f, place->HingeZ);
		hull_rig.Vert(hull, 0.0f, 0.0f, place->GroundZ);
		hull_rig.Vert(ramp, place->LeanX, 0.0f, dz);
		hull_rig.Measure();

		VehiclePoseInput in_closed, in_open;
		in_closed.TransportDoor = 0.0f;
		in_open.TransportDoor = 1.0f;
		in_open.TransportDoorOpenRad = Transport_Door_Full_Open_Rad(*place);
		std::vector<Mat34> const closed = hull_rig.Pose(in_closed);
		std::vector<Mat34> const posed = hull_rig.Pose(in_open);

		Point const hng = Apply(posed[ramp], 0.0f, 0.0f, 0.0f);
		Point const tip0 = Apply(closed[ramp], place->LeanX, 0.0f, dz);
		Point const tip = Apply(posed[ramp], place->LeanX, 0.0f, dz);
		Check(Apart(hng, Point{ place->HingeX, 0.0f, place->HingeZ }) < 1.0e-4f, "ground-aware ramp hinge stays pinned");
		Check(Near(tip0.X, place->HingeX + place->LeanX, 1.0e-3f) && Near(tip0.Z, place->TopZ, 1.0e-3f), "closed ramp tip sits on bow/stern lip");
		if (place->Front) {
			Check(tip.X > place->HingeX + 0.70f * ramp_len && tip.X > tip0.X, "bow ramp tip folds forward ahead of hull");
			Check(Near(tip.Z, place->GroundZ + 0.25f, 0.05f) && tip.Z >= place->GroundZ, "bow ramp tip reaches ground/waterline cleanly without plunging");
		} else {
			Check(tip.X < place->HingeX - 0.80f * ramp_len, "stern ramp tip folds aft behind hull");
			Check(Near(tip.Z, place->GroundZ + 0.25f, 0.05f), "stern ramp tip touches ground lip cleanly without floating or plunging");
		}
	}

	// Straight fallback exit slide stays strictly on the door side and never slides soldiers across the hull.
	{
		TransportDoorPlace const * const apc = Find_Transport_Door("APC");
		TransportDoorPlace const * const sapc = Find_Transport_Door("SAPC");
		Check(apc != nullptr && sapc != nullptr, "APC and SAPC places found for slide check");
		if (apc != nullptr && sapc != nullptr) {
			Check(Transport_Exit_Slide_Clear(*apc, 34.0f, 0.0f), "APC front cell allows bow exit slide");
			Check(Transport_Exit_Slide_Clear(*apc, 24.0f, 24.0f) && Transport_Exit_Slide_Clear(*apc, 24.0f, -24.0f), "APC front flanks allow bow exit slide");
			Check(!Transport_Exit_Slide_Clear(*apc, 0.0f, 34.0f) && !Transport_Exit_Slide_Clear(*apc, 0.0f, -34.0f), "APC side cells block cross-hull slide");
			Check(!Transport_Exit_Slide_Clear(*apc, -24.0f, 24.0f) && !Transport_Exit_Slide_Clear(*apc, -34.0f, 0.0f), "APC rear cells block cross-hull slide");

			Check(Transport_Exit_Slide_Clear(*sapc, -34.0f, 0.0f) && Transport_Exit_Slide_Clear(*sapc, -24.0f, 24.0f), "SAPC rear cells allow stern exit slide");
			Check(!Transport_Exit_Slide_Clear(*sapc, 0.0f, 34.0f) && !Transport_Exit_Slide_Clear(*sapc, 34.0f, 0.0f), "SAPC side/front cells block cross-hull slide");
		}
	}

	// CarrierWalkMath: APC boards and exits over bow ramp and routes around hull when placed beside/behind; SAPC stays aft.
	{
		CarrierWalkMath::Carrier apc_c, sapc_c;
		Check(CarrierWalkMath::Find("APC", apc_c) && apc_c.Front && apc_c.SillX > 0.0f && apc_c.Foot > apc_c.BoxFront && apc_c.TipX > apc_c.SillX,
			"CarrierWalkMath configures APC at the bow");
		Check(CarrierWalkMath::Find("SAPC", sapc_c) && !sapc_c.Front && sapc_c.SillX < 0.0f && sapc_c.Foot < sapc_c.BoxRear && sapc_c.TipX < sapc_c.SillX,
			"CarrierWalkMath keeps SAPC at the stern");

		auto const Inside_Solid_Apc = [](CarrierWalkMath::Place const & p) {
			return p.X > -19.5f && p.X < 19.5f && std::fabs(p.Y) < 11.0f;
		};

		// Boarding APC from behind the stern walks around the hull to the bow ramp and climbs aboard.
		{
			CarrierWalkMath::Man man;
			man.At = { -34.0f, 0.5f, 0.0f };
			man.Aboard = true;
			bool door_opened = false;
			bool clipped_hull = false;
			for (int step = 0; step < 240 && man.Way != CarrierWalkMath::Leg::ABOARD; ++step) {
				CarrierWalkMath::Advance(man, apc_c, man.At, 0.02f);
				if (man.Way == CarrierWalkMath::Leg::TO_RAMP && Inside_Solid_Apc(man.At)) clipped_hull = true;
				if (CarrierWalkMath::Needs_Door(man, apc_c)) door_opened = true;
			}
			Check(man.Way == CarrierWalkMath::Leg::ABOARD && door_opened && !clipped_hull,
				"APC boarding from stern walks around hull, opens bow ramp, and climbs aboard cleanly");
		}

		// Leaving APC to front, side, and behind (e.g. blocked front / Classic rules) exits bow ramp and never cuts through hull.
		for (CarrierWalkMath::Place target : {
			CarrierWalkMath::Place{ 34.0f, 0.0f, 0.0f },
			CarrierWalkMath::Place{ 0.0f, 34.0f, 0.0f },
			CarrierWalkMath::Place{ -34.0f, 0.0f, 0.0f },
			CarrierWalkMath::Place{ -6.0f, 13.5f, 0.0f } }) {
			CarrierWalkMath::Man man;
			man.At = { apc_c.SillX - CarrierWalkMath::WITHIN, 0.0f, apc_c.Sill };
			man.Way = CarrierWalkMath::Leg::OUTSIDE;
			man.Heads = 0.0f;
			bool clipped = false;
			bool saw_bow_foot = false;
			for (int step = 0; step < 300 && man.Way != CarrierWalkMath::Leg::THERE; ++step) {
				CarrierWalkMath::Advance(man, apc_c, target, 0.02f);
				if (man.Way == CarrierWalkMath::Leg::HOME) {
					if (man.At.X > apc_c.BoxFront) saw_bow_foot = true;
					if (Inside_Solid_Apc(man.At)) clipped = true;
				}
			}
			Check(man.Way == CarrierWalkMath::Leg::THERE && saw_bow_foot && !clipped,
				"APC exit walks down bow ramp and reaches target around hull without cutting through it");
		}
	}

	// TransportExit: front-first symmetric ring order vs stock rear-first sweep, and bow-facing Desired_Load_Dir scoring.
	{
		for (int hull = 0; hull < 8; ++hull) {
			int seen_front[8] = {};
			int seen_rear[8] = {};
			int const stock_rear = (hull + 4) & 7;
			int const expected_front[8] = {
				hull, (hull + 1) & 7, (hull + 7) & 7, (hull + 2) & 7,
				(hull + 6) & 7, (hull + 3) & 7, (hull + 5) & 7, (hull + 4) & 7
			};
			for (int k = 0; k < 8; ++k) {
				int const f = TransportExit::Exit_Facing_At(hull, stock_rear, true, k);
				int const r = TransportExit::Exit_Facing_At(hull, stock_rear, false, k);
				Check(f == expected_front[k], "front unload tries bow first then symmetric neighbours round to stern");
				Check(r == ((stock_rear + k) & 7), "rear unload preserves stock clockwise sweep starting behind hull");
				seen_front[f]++;
				seen_rear[r]++;
			}
			for (int d = 0; d < 8; ++d) {
				Check(seen_front[d] == 1 && seen_rear[d] == 1, "exit order covers all 8 cells once so blocked front never blocks unload");
			}

			// Desired_Load_Dir front scoring: open front cell always wins (including FACING_S = 128) with bow facing exit.
			int const bow_dir256 = hull << 5;
			int best_dir = -1;
			int best_val = -1000;
			for (int c = 0; c < 8; ++c) {
				int const v = TransportExit::Front_Load_Score(true, c, bow_dir256);
				if (v > best_val) { best_val = v; best_dir = c; }
			}
			Check(best_dir == hull && TransportExit::Unload_Hull_Facing(best_dir, true) == hull,
				"open front cell wins Desired_Load_Dir for every bow facing including south without turning around");

			// Blocked front selects nearest flanking neighbour (+1 or -1) and turns bow toward it; rear turns stern toward it.
			int blk_dir = -1;
			int blk_val = -1000;
			for (int c = 0; c < 8; ++c) {
				bool const passable = (c != hull);
				int const v = TransportExit::Front_Load_Score(passable, c, bow_dir256);
				if (v > blk_val) { blk_val = v; blk_dir = c; }
			}
			Check((blk_dir == ((hull + 1) & 7) || blk_dir == ((hull + 7) & 7)) && blk_val > 0,
				"blocked front picks nearest passable front neighbour");
			Check(TransportExit::Unload_Hull_Facing(blk_dir, true) == blk_dir
				&& TransportExit::Unload_Hull_Facing(blk_dir, false) == ((blk_dir + 4) & 7),
				"front unload turns bow toward exit cell while rear unload turns stern toward it");
		}
	}

	// Timing curve math: open 0.14s ease-out, hold 0.55s, close 0.26s stationary / 0.16s moving, snap-free reopen mid-close (H2).
	{
		TransportDoorMotion idle_door;
		Check(!idle_door.Active() && idle_door.Open == 0.0f, "door starts closed and inactive");
		idle_door.Trigger();
		Check(idle_door.Active() && idle_door.State == TransportDoorMotion::PHASE_OPENING && idle_door.Open == 0.0f, "trigger enters opening at 0");

		float prev = 0.0f;
		for (int step = 1; step <= 14; ++step) {
			idle_door.Advance(0.01f, false);
			Check(idle_door.Open >= prev - 1.0e-5f, "door opens monotonically");
			prev = idle_door.Open;
			if (step == 7) {
				Check(idle_door.Open > 0.80f && idle_door.Open < 0.96f, "0.07s midpoint shows fast cubic ease-out (>0.80)");
			}
			if (step == 13) {
				Check(idle_door.State == TransportDoorMotion::PHASE_OPENING, "door still opening at 13 * 0.01s");
			}
		}
		Check(idle_door.Open == 1.0f && idle_door.State == TransportDoorMotion::PHASE_HOLDING, "14 * 0.01f reaches PHASE_HOLDING deterministically without IEEE-754 undershoot");

		// Hold for 0.55s stationary.
		idle_door.Advance(0.54f, false);
		Check(idle_door.Open == 1.0f && idle_door.State == TransportDoorMotion::PHASE_HOLDING, "door still holding open at 0.54s of hold");
		idle_door.Advance(0.01f, false);
		Check(idle_door.State == TransportDoorMotion::PHASE_CLOSING && Near(idle_door.Open, 1.0f, 1.0e-3f), "door begins closing after 0.55s hold");

		// Stationary close over exact 0.26s (0.13 + 0.12 + 0.01).
		idle_door.Advance(0.13f, false);
		Check(Near(idle_door.Open, 0.5f, 0.02f) && idle_door.Active(), "stationary close is halfway shut at 0.13s");
		idle_door.Advance(0.12f, false);
		Check(idle_door.Open > 0.0f && idle_door.Open < 0.05f && idle_door.Active(), "stationary close nearly shut at 0.25s");
		idle_door.Advance(0.01f, false);
		Check(idle_door.Open == 0.0f && !idle_door.Active() && idle_door.State == TransportDoorMotion::PHASE_CLOSED, "stationary close finishes at exact 0.26s");

		// Exact single-step phase durations (0.14f, 0.55f, 0.26f / 0.16f) and full single-jump consumption.
		{
			TransportDoorMotion single_idle;
			single_idle.Trigger();
			single_idle.Advance(0.14f, false);
			Check(single_idle.Open == 1.0f && single_idle.State == TransportDoorMotion::PHASE_HOLDING, "single-step 0.14f enters PHASE_HOLDING");
			single_idle.Advance(0.55f, false);
			Check(single_idle.Open == 1.0f && single_idle.State == TransportDoorMotion::PHASE_CLOSING, "single-step 0.55f enters PHASE_CLOSING");
			single_idle.Advance(0.26f, false);
			Check(single_idle.Open == 0.0f && !single_idle.Active() && single_idle.State == TransportDoorMotion::PHASE_CLOSED, "single-step 0.26f enters PHASE_CLOSED");

			TransportDoorMotion single_jump;
			single_jump.Trigger();
			single_jump.Advance(0.14f + 0.55f + 0.26f, false);
			Check(single_jump.Open == 0.0f && !single_jump.Active() && single_jump.State == TransportDoorMotion::PHASE_CLOSED, "large single-step jump consumes all phases cleanly");
		}

		// Multi-step 0.01f transitions across OPENING (14) -> HOLDING (55) -> CLOSING (26 idle / 16 moving) -> CLOSED.
		for (bool moving_case : { false, true }) {
			TransportDoorMotion step_door;
			step_door.Trigger();
			for (int i = 0; i < 14; ++i) {
				step_door.Advance(0.01f, moving_case);
			}
			Check(step_door.State == TransportDoorMotion::PHASE_HOLDING && step_door.Open == 1.0f, "multi-step 0.01f reaches PHASE_HOLDING at step 14");
			for (int i = 0; i < 54; ++i) {
				step_door.Advance(0.01f, moving_case);
			}
			Check(step_door.State == TransportDoorMotion::PHASE_HOLDING && step_door.Open == 1.0f, "multi-step 0.01f remains in PHASE_HOLDING through step 54");
			step_door.Advance(0.01f, moving_case);
			Check(step_door.State == TransportDoorMotion::PHASE_CLOSING && Near(step_door.Open, 1.0f, 1.0e-3f), "multi-step 0.01f transitions HOLDING -> CLOSING at step 55");

			int const close_steps = moving_case ? 16 : 26;
			for (int i = 0; i < close_steps - 1; ++i) {
				step_door.Advance(0.01f, moving_case);
			}
			Check(step_door.State == TransportDoorMotion::PHASE_CLOSING && step_door.Open > 0.0f, "multi-step 0.01f still closing one step before end");
			step_door.Advance(0.01f, moving_case);
			Check(step_door.State == TransportDoorMotion::PHASE_CLOSED && step_door.Open == 0.0f && !step_door.Active(), "multi-step 0.01f transitions CLOSING -> CLOSED on exact final step");
		}

		// Moving close over 0.16s + hold reset on re-trigger.
		TransportDoorMotion move_door;
		move_door.Trigger();
		move_door.Advance(0.14f, true);
		move_door.Advance(0.30f, true);
		move_door.Trigger();	// Second passenger boards 0.30s into hold -> resets full 0.55s hold!
		move_door.Advance(0.40f, true);
		Check(move_door.Open == 1.0f && move_door.State == TransportDoorMotion::PHASE_HOLDING, "re-trigger during hold extends hold to 0.55s from last event");
		move_door.Advance(0.15f, true);
		Check(move_door.State == TransportDoorMotion::PHASE_CLOSING, "moving door enters close after extended 0.55s hold");
		move_door.Advance(0.08f, true);
		Check(Near(move_door.Open, 0.5f, 0.02f), "moving close is halfway shut at 0.08s");
		move_door.Advance(0.08f, true);
		Check(move_door.Open == 0.0f && !move_door.Active() && move_door.State == TransportDoorMotion::PHASE_CLOSED, "moving close finishes briskly at exact 0.16s");

		// Re-trigger while closing reopens smoothly without snapping.
		TransportDoorMotion reopen_door;
		reopen_door.Trigger();
		reopen_door.Advance(0.14f + 0.55f + 0.14f, false);
		Check(reopen_door.State == TransportDoorMotion::PHASE_CLOSING && reopen_door.Open > 0.35f && reopen_door.Open < 0.55f, "mid-close before re-trigger");
		float const before_trigger = reopen_door.Open;
		reopen_door.Trigger();
		Check(Near(reopen_door.Open, before_trigger, 1.0e-6f) && reopen_door.State == TransportDoorMotion::PHASE_OPENING, "re-trigger mid-close has zero position snap");
		float last_open = reopen_door.Open;
		for (int i = 0; i < 16; ++i) {
			reopen_door.Advance(0.01f, false);
			Check(reopen_door.Open >= last_open - 1.0e-5f, "re-triggered door reopens smoothly without drop");
			last_open = reopen_door.Open;
		}
		Check(reopen_door.Open == 1.0f && reopen_door.State == TransportDoorMotion::PHASE_HOLDING, "re-triggered door reaches full open and holds");
	}
}

}	// namespace

int Vehicle_Tests(void)
{
	Test_Used_Texels();
	Test_Track_Format();
	Test_Vehicle_Rig();
	Test_Wheels_And_Belts();
	Test_Mammoth();
	Test_Reaper();
	Test_Muzzles();
	Test_Harvesters();
	Test_Turret_On_A_Base();
	Test_Firehawk();
	Test_Drums();
	Test_Muzzle_Turns();
	Test_Looks();
	Test_Lamps();
	Test_Rotor();
	Test_Stand();
	Test_Middle();
	Test_Cards();
	Test_Zoom_Depth();
	Test_Stacked();
	Test_Wreck();
	Test_Lift_Jets();
	Test_Middle_Duct();
	Test_Deploy();
	Test_Deployed_Poses();
	Test_Deployers_Move();
	Test_Deployed_More();
	Test_Special_Models();
	Test_Transport_Doors();
	return g_vehicle_fails;
}
