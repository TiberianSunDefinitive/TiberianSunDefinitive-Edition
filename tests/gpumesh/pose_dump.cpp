/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Writes a machine's node matrices for its walk or drive, for previews outside the game. Not part of the test suite. Build from a Visual Studio x64 prompt:
 *   cl /nologo /std:c++20 /EHsc /O2 /I code tests\gpumesh\pose_dump.cpp /Fe:pose_dump.exe
 * Run: pose_dump <mesh.json> <out.json> [frames per cycle = 60] [stride = 20, 0 = each style's own] [scale of the pivots = 1] [Field=value ...]
 * The rig (Titan, Wolverine, Juggernaut) is taken from the node names. "styles" holds the Titan's walking styles, or the rig's own row and,
 * to compare, V2Heavy; "stand" the standing pose; "shot" one frame every 25 ms: the Titan's cannon shot, or the Wolverine's burst of
 * SHOT_BURST_MS and what follows it. The Juggernaut does not fire on its legs: its "shot" is one standing frame.
 *
 * Gait numbers without a rebuild: Field=value after the scale, or the same list in the environment variable POSE_GAIT, separated by commas or
 * blanks; the arguments win. They change the rig's own row (the Titan's: V2Heavy), or another one named in front: Heavy:Roll=0.05.
 * The fields are those of GaitStyleDesc. The row walked is written to "gait", ready to be copied into GAITS.
 * The Mammoth Mk. II (its 16 nodes) and the vehicles (first node "hull") take only the mesh, the output and the frames; their lists:
 *   Mammoth: "styles" one entry "Mammoth", a cycle at Westwood's pace seen from the machine, "stand", "turn" (a cycle on the spot, to the
 *   left), "stop" (from the walk to the stand, 25 ms a frame) and "shot" (the left railgun, 25 ms a frame).
 *   Vehicle: "styles" one entry "drive", over "stride" mesh units (the stride argument, else one turn of its largest wheel or 12 links),
 *   "stand", "turn" (once round on the spot, wheels and belts against each other), "turret" (once round) and "shot". Each of these lists
 *   has a twin with "_belts" behind its name: the phase of the left and the right belt, frame by frame, which the shader multiplies the
 *   ways of the links with ("drive": "belts" in its entry).
 *   Harvesters add "harvest", a four-second clip with two conveyor cycles and a return to the travel pose.
 * TURSET=<turret>,<elevation> (radians, environment) aims the gun. The reach of the soles is measured from <STEM>_verts.bin beside the
 * mesh.json when it is there (not for the Titan, which keeps its own).
 */

#include "meshformat.h"
#include "meshvehicle.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace GpuMeshPose;

namespace {

struct Model
{
	RigKind Rig = RIG_NONE;
	float Pivots[RIG_NODES_MAX][3] = {};
	int Parents[RIG_NODES_MAX] = {};
	int Count = 0;
	std::vector<std::string> Names;
	TitanPoseInput Base;		// Carries the soles and the aim.
};

GaitStyleDesc g_gaits[GAIT_COUNT];

struct GaitField
{
	char const * Name;
	float GaitStyleDesc::* Value;
};

constexpr GaitField FIELDS[] = {
	{ "Duty", &GaitStyleDesc::Duty }, { "Lift", &GaitStyleDesc::Lift }, { "LiftPeak", &GaitStyleDesc::LiftPeak }, { "Crisp", &GaitStyleDesc::Crisp },
	{ "ToeOff", &GaitStyleDesc::ToeOff }, { "ToeUp", &GaitStyleDesc::ToeUp }, { "Crouch", &GaitStyleDesc::Crouch }, { "Bob", &GaitStyleDesc::Bob },
	{ "Settle", &GaitStyleDesc::Settle }, { "Sway", &GaitStyleDesc::Sway }, { "Roll", &GaitStyleDesc::Roll }, { "Surge", &GaitStyleDesc::Surge },
	{ "Lean", &GaitStyleDesc::Lean }, { "Twist", &GaitStyleDesc::Twist }, { "TorsoRock", &GaitStyleDesc::TorsoRock }, { "Counter", &GaitStyleDesc::Counter },
	{ "Stride", &GaitStyleDesc::Stride }, { "Drop", &GaitStyleDesc::Drop }, { "Low", &GaitStyleDesc::Low }, { "RollLead", &GaitStyleDesc::RollLead },
	{ "Dip", &GaitStyleDesc::Dip }, { "Carry", &GaitStyleDesc::Carry }, { "Lag", &GaitStyleDesc::Lag }, { "Give", &GaitStyleDesc::Give },
	{ "Steady", &GaitStyleDesc::Steady }, { "Push", &GaitStyleDesc::Push }, { "PushStart", &GaitStyleDesc::PushStart }, { "Trail", &GaitStyleDesc::Trail },
	{ "Zig", &GaitStyleDesc::Zig }, { "Slap", &GaitStyleDesc::Slap }, { "Ride", &GaitStyleDesc::Ride }, { "FeetOn", &GaitStyleDesc::FeetOn },
	{ "HullBack", &GaitStyleDesc::HullBack }, { "Wide", &GaitStyleDesc::Wide }, { "Sit", &GaitStyleDesc::Sit },
};

// Applies one [Row:]Field=value to the rows; own is the row without a name in front.
bool Set_Gait(std::string const & item, int own)
{
	size_t const equals = item.find('=');
	if (equals == std::string::npos) {
		return false;
	}
	std::string field = item.substr(0, equals);
	int row = own;
	size_t const colon = field.find(':');
	if (colon != std::string::npos) {
		row = -1;
		for (int i = 0; i < GAIT_COUNT; ++i) {
			row = (field.substr(0, colon) == GAITS[i].Name) ? i : row;
		}
		field = field.substr(colon + 1);
	}
	char * end = nullptr;
	float const value = std::strtof(item.c_str() + equals + 1, &end);
	if (row < 0 || end == item.c_str() + equals + 1 || *end != '\0' || !std::isfinite(value)) {
		return false;
	}
	for (GaitField const & f : FIELDS) {
		if (field == f.Name) {
			g_gaits[row].*f.Value = value;
			return true;
		}
	}
	return false;
}

bool Set_Gait_List(std::string const & list, int own)
{
	size_t at = 0;
	while ((at = list.find_first_not_of(", \t;", at)) != std::string::npos) {
		size_t const end = std::min(list.find_first_of(", \t;", at), list.size());
		if (!Set_Gait(list.substr(at, end - at), own)) {
			std::fprintf(stderr, "not a gait setting: %s\n", list.substr(at, end - at).c_str());
			return false;
		}
		at = end;
	}
	return true;
}

// Start of the value of "key" at or after from, npos when absent.
size_t Find_Value(std::string const & text, char const * key, size_t from)
{
	std::string const quoted = std::string("\"") + key + "\"";
	size_t const at = text.find(quoted, from);
	if (at == std::string::npos) {
		return at;
	}
	size_t const colon = text.find(':', at + quoted.size());
	return colon == std::string::npos ? colon : text.find_first_not_of(" \t\r\n", colon + 1);
}

bool Read_Nodes(std::string const & text, Model & model)
{
	size_t at = Find_Value(text, "nodes", 0);
	std::vector<std::string> names;
	if (at == std::string::npos || text[at] != '[') {
		return false;
	}
	// The list ends at the bracket that closes it.
	size_t list_end = at;
	for (int depth = 0; list_end < text.size(); ++list_end) {
		depth += (text[list_end] == '[') - (text[list_end] == ']');
		if (depth == 0) {
			break;
		}
	}
	while (names.size() < size_t(RIG_NODES_MAX) + 1u) {
		// One node: its keys may stand in any order inside its braces.
		size_t const open = text.find('{', at);
		if (open == std::string::npos || open > list_end) {
			break;
		}
		size_t const close = text.find('}', open);
		if (close == std::string::npos || names.size() == size_t(RIG_NODES_MAX)) {
			return false;
		}
		std::string const node = text.substr(open, close - open);
		size_t const name = Find_Value(node, "name", 0);
		size_t const parent = Find_Value(node, "parent", 0);
		size_t const pivot = Find_Value(node, "pivot", 0);
		if (name == std::string::npos || parent == std::string::npos || pivot == std::string::npos || node[pivot] != '[') {
			return false;
		}
		int const n = int(names.size());
		names.push_back(node.substr(name + 1, node.find('"', name + 1) - name - 1));
		model.Parents[n] = std::atoi(node.c_str() + parent);
		char const * p = node.c_str() + pivot + 1;
		for (int k = 0; k < 3; ++k) {
			char * end = nullptr;
			model.Pivots[n][k] = std::strtof(p, &end);
			if (end == p) {
				return false;
			}
			p = end + std::strspn(end, ", \t\r\n");
		}
		at = close;
	}
	model.Rig = Find_Rig(int(names.size()), model.Parents, [&](int n) { return names[size_t(n)].c_str(); });
	if (model.Rig == RIG_NONE) {
		std::fprintf(stderr, "the %d nodes are no known rig:", int(names.size()));
		for (size_t n = 0; n < names.size(); ++n) {
			std::fprintf(stderr, " %s(%d)", names[n].c_str(), model.Parents[n]);
		}
		std::fputc('\n', stderr);
		return false;
	}
	model.Count = int(names.size());
	model.Names = names;
	return true;
}

// <STEM>_<what>.bin beside <STEM>_mesh.json, empty when there is none.
template<class Entry>
std::vector<Entry> Read_Entries(std::string path, char const * what)
{
	std::vector<Entry> entries;
	size_t const tail = path.rfind("_mesh.json");
	if (tail == std::string::npos) {
		return entries;
	}
	std::ifstream file(path.replace(tail, std::string::npos, std::string("_") + what + ".bin"), std::ios::binary);
	std::string const bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	entries.resize(bytes.size() / sizeof(Entry));
	std::memcpy(static_cast<void *>(entries.data()), bytes.data(), entries.size() * sizeof(Entry));
	return entries;
}

std::vector<GpuMeshFormat::Vertex> Read_Verts(std::string const & path)
{
	return Read_Entries<GpuMeshFormat::Vertex>(path, "verts");
}

void Write_Nodes(std::FILE * out, Mat34 const * m, int count)
{
	std::fputc('[', out);
	for (int n = 0; n < count; ++n) {
		std::fputs(n ? ",[" : "[", out);
		for (int k = 0; k < 12; ++k) {
			std::fprintf(out, "%s%.6g", k ? "," : "", double(m[n].M[k]));
		}
		std::fputc(']', out);
	}
	std::fputc(']', out);
}

void Write_Pose(std::FILE * out, Model const & model, GaitStyleDesc const & g, TitanPoseInput const & in)
{
	Mat34 m[RIG_NODES_MAX];
	Evaluate_Rig_Nodes(model.Rig, model.Pivots, model.Parents, g, in, m);
	Write_Nodes(out, m, RIG_TABLE[model.Rig].NodeCount);
}

constexpr double SHOT_STEP_MS = 25.0;
constexpr double SHOT_TICK_MS = 1000.0 / 15.0;		// A game tick at the nominal speed.
constexpr double SHOT_BURST_MS = 8.0 * SHOT_TICK_MS;	// The Wolverine's four firing frames of two ticks.

// The firing pose this long after the trigger, from the stand.
TitanPoseInput Shot_Pose(RigKind rig, TitanPoseInput in, double ms, float & spin, float & speed)
{
	if (rig == RIG_TITAN) {
		in.Recoil = Recoil_Curve(ms);
		in.Kick = Kick_Curve(ms);
		return in;
	}
	// As unit.cpp drives it from UnitClass::FiringSyncDelay, 7 at the shot and one less each tick.
	int const delay = 7 - int(ms / SHOT_TICK_MS + 1.0e-6);
	int const shape = (delay >= 0) ? Flash_Shape(delay / 2) : -1;
	if (ms > 0.0) {
		spin += Run_Spin(speed, delay >= 0, SHOT_STEP_MS);
	}
	in.SpinRad = spin;
	in.Flash = (shape >= 0) ? 1.0f : 0.0f;
	in.FlashTurnRad = (shape == 1) ? 0.5f * PI_F : 0.0f;
	in.Shake = Fire_Shake(std::min(ms, SHOT_BURST_MS), std::max(ms - SHOT_BURST_MS, 0.0));
	return in;
}

void Write_Mammoth_Pose(std::FILE * out, Model const & model, MammothWalk const & walk, double shot_ms, bool first)
{
	MammothPoseInput in;
	walk.Pose(in);
	in.Recoil[0] = Recoil_Curve(shot_ms);
	in.Kick = Kick_Curve(shot_ms);
	Mat34 m[MN_COUNT];
	Evaluate_Mammoth_Nodes(model.Pivots, model.Parents, in, m);
	std::fputs(first ? "\n" : ",\n", out);
	Write_Nodes(out, m, MN_COUNT);
}

// The Mammoth's lists: it is walked through the world and drawn where it stands, so the pictures show the feet going back under it.
void Write_Mammoth(std::FILE * out, Model const & model, int frames)
{
	double const pace = 7.0 * 15.0 * 33.9411255 / 256.0 / 1000.0;		// Rules: 7 leptons a tick.
	double const stride = double(MAMMOTH_STRIDE) * double(Mammoth_Scale(model.Pivots));
	double const cycle = stride / pace;
	int const fine = std::max(1, int(std::ceil(cycle / double(frames) / 10.0)));
	double const dt = cycle / double(frames * fine);
	MammothWalk walk;
	walk.Reset(model.Pivots, 0.0, 0.0, 0.0);
	double x = 0.0;
	auto go = [&](double forward) {
		x += forward * dt;
		if (x > 1000.0) {
			// Back to the start with the ground it stands on, so that it never counts as set down elsewhere.
			for (MammothWalk::Foot & foot : walk.Feet) foot.X -= x;
			walk.X -= x;
			x = 0.0;
		}
		walk.Advance(model.Pivots, x, 0.0, 0.0, dt, 0.0, false);
	};
	for (int i = 0; i < 4 * frames * fine; ++i) go(pace);
	std::fprintf(out, "{\"scale\":1,\"rig\":\"%s\",\"cycle_ms\":%g,\"styles\":[\n{\"name\":\"Mammoth\",\"stride\":%g,\"frames\":[", Rig_Name(model.Rig), cycle, stride);
	for (int f = 0; f < frames; ++f) {
		Write_Mammoth_Pose(out, model, walk, -1.0, f == 0);
		for (int k = 0; k < fine; ++k) go(pace);
	}
	std::fputs("]}],\n\"stop\":[", out);
	for (int i = 0; i < 60; ++i) {
		walk.Advance(model.Pivots, x, 0.0, 0.0, SHOT_STEP_MS, 0.0, false);
		Write_Mammoth_Pose(out, model, walk, -1.0, i == 0);
	}
	std::fputs("],\n\"stand\":", out);
	walk.Reset(model.Pivots, 0.0, 0.0, 0.0);
	{
		MammothPoseInput in;
		walk.Pose(in);
		Mat34 m[MN_COUNT];
		Evaluate_Mammoth_Nodes(model.Pivots, model.Parents, in, m);
		Write_Nodes(out, m, MN_COUNT);
	}
	std::fputs(",\n\"shot\":[", out);
	for (double ms = 0.0; ms <= 800.0; ms += SHOT_STEP_MS) {
		Write_Mammoth_Pose(out, model, walk, ms, ms == 0.0);
	}
	std::fputs("],\n\"turn\":[", out);
	double yaw = 0.0;
	double const turn = 0.0011;
	for (int f = 0; f < 9 * frames; ++f) {
		// Eight cycles to settle, then one: the farthest foot covers one of its shorter strides in it.
		double const radius = std::hypot(double(walk.Stand[3][0]), double(walk.Stand[3][1]));
		double const step = stride * walk.Reach / radius / double(frames);
		yaw += step;
		walk.Advance(model.Pivots, 0.0, 0.0, yaw, step / turn, 0.0, false);
		if (f >= 8 * frames) {
			Write_Mammoth_Pose(out, model, walk, -1.0, f == 8 * frames);
		}
	}
	std::fputs("]}\n", out);
}

// A vehicle's lists, with the belts' phases beside them.
void Write_Vehicle(std::FILE * out, Model const & model, int frames, float stride, VehicleParts const & parts)
{
	float wheel = 0.0f;
	float turret_x = 0.0f;
	for (int n = 0; n < model.Count; ++n) {
		wheel = std::max(wheel, (parts.Role[n] == ROLE_WHEEL) ? parts.Radius[n] : 0.0f);
		for (int k = n; parts.Role[n] == ROLE_TURRET && k >= 0; k = model.Parents[k]) {
			turret_x += model.Pivots[k][0];
		}
	}
	double const way = (stride > 0.0f) ? double(stride) : ((wheel > 0.0f) ? 2.0 * double(PI_F) * double(wheel) : ((parts.BeltPitch > 0.0f) ? 12.0 * double(parts.BeltPitch) : 20.0));
	std::string belts;
	auto pose = [&](GroundCovered const & ground, float steer, float fan, float turret, float back, bool first) {
		VehiclePoseInput in;
		in.Ground = ground;
		in.SteerRad = steer;
		in.FanRad = fan;
		in.HasTurret = true;
		in.TurretX = turret_x;
		in.Turret = Multiply(Multiply(Mat34::Translation(turret_x, 0.0f, 0.0f), Mat34::RotZ(model.Base.TurretRelRad + turret)), Mat34::Translation(-back, 0.0f, 0.0f));
		in.BarrelPitchRad = model.Base.BarrelPitchRad;
		Mat34 m[RIG_NODES_MAX];
		Evaluate_Vehicle_Nodes(parts, model.Pivots, model.Parents, model.Count, in, m);
		if (!first) {
			std::fputs(",\n", out);
		}
		Write_Nodes(out, m, model.Count);
		float phase[2];
		Vehicle_Belt_Phases(parts, in, phase);
		char text[64];
		std::snprintf(text, sizeof(text), "%s[%.4f,%.4f]", first ? "" : ",", double(phase[0]), double(phase[1]));
		belts = first ? text : belts + text;
	};
	std::fprintf(out, "{\"scale\":1,\"rig\":\"%s\",\"track_pitch\":%g,\"styles\":[\n{\"name\":\"drive\",\"stride\":%g,\"frames\":[\n", Rig_Name(model.Rig), double(parts.BeltPitch), way);
	for (int f = 0; f < frames; ++f) {
		pose({ way * double(f) / double(frames), 0.0 }, 0.0f, 2.0f * PI_F * float(f) / float(frames), 0.0f, 0.0f, f == 0);
	}
	std::fprintf(out, "],\"belts\":[%s]}],\n\"stand\":", belts.c_str());
	pose({}, 0.0f, 0.0f, 0.0f, 0.0f, true);
	std::fputs(",\n\"turn\":[\n", out);
	for (int f = 0; f < frames; ++f) {
		pose({ 0.0, 2.0 * double(PI_F) * double(f) / double(frames) }, STEER_MOST, 0.0f, 0.0f, 0.0f, f == 0);
	}
	std::fprintf(out, "],\n\"turn_belts\":[%s],\n\"turret\":[\n", belts.c_str());
	for (int f = 0; f < frames; ++f) {
		pose({}, 0.0f, 0.0f, 2.0f * PI_F * float(f) / float(frames), 0.0f, f == 0);
	}
	std::fputs("],\n\"shot\":[\n", out);
	for (double ms = 0.0; ms <= 600.0; ms += SHOT_STEP_MS) {
		pose({}, 0.0f, 0.0f, 0.0f, 2.0f * Recoil_Curve(ms), ms == 0.0);
	}
	if (parts.HasConveyor) {
		std::string links;
		for (bool blue : { false, true }) {
			std::fputs(blue ? "],\n\"harvest_blue\":[\n" : "],\n\"harvest\":[\n", out);
			VehiclePoseInput in;
			Mat34 m[RIG_NODES_MAX];
			for (int f = 0; f < frames; ++f) {
				if (f != 0) {
					std::fputs(",\n", out);
				}
				Evaluate_Vehicle_Nodes(parts, model.Pivots, model.Parents, model.Count, in, m);
				Write_Nodes(out, m, model.Count);
				if (!blue) {
					links += (f ? "," : "") + std::to_string(in.Harvest.Belt());
				}
				double const from = 4000.0 * double(f) / frames;
				double const to = 4000.0 * double(f + 1) / frames;
				double const active = std::clamp(to, 200.0, 3400.0) - std::clamp(from, 200.0, 3400.0);
				in.Harvest.Advance(active, true, blue);
				in.Harvest.Advance(to - from - active, false, false);
			}
		}
		std::fprintf(out, "],\n\"harvest_belts\":[%s", links.c_str());
	}
	std::fputs("]}\n", out);
}

}	// namespace

int main(int argc, char ** argv)
{
	if (argc < 3) {
		std::fprintf(stderr, "usage: pose_dump <mesh.json> <out.json> [frames per cycle] [stride] [scale] [Field=value ...]\n");
		return 2;
	}
	// The numbers come first, gait settings may follow from any place on.
	std::vector<std::string> numbers, settings;
	for (int i = 3; i < argc; ++i) {
		(std::strchr(argv[i], '=') != nullptr ? settings : numbers).push_back(argv[i]);
	}
	int const frames = numbers.size() > 0 ? std::atoi(numbers[0].c_str()) : 60;
	float const stride = numbers.size() > 1 ? float(std::atof(numbers[1].c_str())) : 20.0f;
	float const scale = numbers.size() > 2 ? float(std::atof(numbers[2].c_str())) : 1.0f;
	if (!(scale > 0.0f)) {
		std::fprintf(stderr, "scale must be above 0\n");
		return 2;
	}
	if (frames < 1 || frames > 10000) {
		std::fprintf(stderr, "frames per cycle must be 1..10000\n");
		return 2;
	}

	std::ifstream file(argv[1], std::ios::binary);
	std::string const text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	Model model;
	if (!Read_Nodes(text, model)) {
		std::fprintf(stderr, "cannot read a machine's nodes from %s\n", argv[1]);
		return 1;
	}
	if (char const * const t = std::getenv("TURSET")) {
		(void)std::sscanf(t, "%f,%f", &model.Base.TurretRelRad, &model.Base.BarrelPitchRad);
	}
	if (!Is_Walker(model.Rig)) {
		std::FILE * out = std::fopen(argv[2], "wb");
		if (out == nullptr) {
			std::fprintf(stderr, "cannot write %s\n", argv[2]);
			return 1;
		}
		if (model.Rig == RIG_MAMMOTH) {
			Write_Mammoth(out, model, frames);
		} else {
			std::vector<GpuMeshFormat::Vertex> const verts = Read_Verts(argv[1]);
			std::vector<float> const ways = Read_Entries<float>(argv[1], "way");
			size_t const pitch_at = Find_Value(text, "track_pitch", 0);
			float const pitch = (pitch_at != std::string::npos && ways.size() == verts.size() * 3u) ? std::strtof(text.c_str() + pitch_at, nullptr) : 0.0f;
			VehicleParts parts;
			Measure_Vehicle(model.Count, model.Parents, model.Pivots, [&model](int n) { return model.Names[size_t(n)].c_str(); }, verts.data(), verts.size(),
				(pitch > 0.0f) ? ways.data() : nullptr, pitch, parts);
			Write_Vehicle(out, model, frames, numbers.size() > 1 ? stride : 0.0f, parts);
			std::fprintf(stderr, "vehicle: %d nodes, belts %s\n", model.Count, parts.BeltPitch > 0.0f ? "measured" : "none (no _way.bin or track_pitch)");
		}
		bool const ok = std::ferror(out) == 0;
		return (std::fclose(out) == 0 && ok) ? 0 : 1;
	}
	if (model.Rig != RIG_TITAN) {
		std::vector<GpuMeshFormat::Vertex> const verts = Read_Verts(argv[1]);
		model.Base.SoleToe = RIG_TABLE[model.Rig].SoleToe;
		model.Base.SoleHeel = RIG_TABLE[model.Rig].SoleHeel;
		Measure_Sole(verts.data(), verts.size(), model.Pivots, model.Base.SoleToe, model.Base.SoleHeel);
		std::fprintf(stderr, "%s: soles %s, %.2f ahead of and %.2f behind the ankle for a leg of %.2f\n", RIG_TABLE[model.Rig].Name,
			verts.empty() ? "not measured (no _verts.bin)" : "measured", double(model.Base.SoleToe), double(model.Base.SoleHeel), double(TITAN_LEG_PX));
	}
	for (auto & pivot : model.Pivots) {
		for (float & v : pivot) {
			v *= scale;
		}
	}

	std::copy(GAITS, GAITS + GAIT_COUNT, g_gaits);
	int const own = RIG_TABLE[model.Rig].Gait;
	char const * const env = std::getenv("POSE_GAIT");
	if (env != nullptr && !Set_Gait_List(env, own)) {
		return 2;
	}
	for (std::string const & s : settings) {
		if (!Set_Gait_List(s, own)) {
			return 2;
		}
	}

	std::FILE * out = std::fopen(argv[2], "wb");
	if (out == nullptr) {
		std::fprintf(stderr, "cannot write %s\n", argv[2]);
		return 1;
	}
	std::vector<int> styles;
	if (model.Rig == RIG_TITAN) {
		for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
			styles.push_back(style);
		}
	} else {
		styles = { own, int(GAIT_V2HEAVY) };
	}
	std::fprintf(out, "{\"scale\":%g,\"rig\":\"%s\",\"styles\":[", double(scale), RIG_TABLE[model.Rig].Name);
	for (size_t i = 0; i < styles.size(); ++i) {
		int const style = styles[i];
		GaitStyleDesc const & g = g_gaits[style];
		float const step = stride > 0.0f ? stride : Stride_Limit(model.Pivots, g);
		std::fprintf(out, "%s\n{\"name\":\"%s\",\"stride\":%g,\"frames\":[", i ? "," : "", g.Name, double(step));
		for (int f = 0; f < frames; ++f) {
			TitanPoseInput in = model.Base;
			in.WalkWeight = 1.0f;
			in.WalkPhase = float(f) / float(frames);
			in.StridePx = step;
			std::fputs(f ? ",\n" : "\n", out);
			Write_Pose(out, model, g, in);
		}
		std::fputs("]}", out);
	}
	std::fputs("],\n\"stand\":", out);
	Write_Pose(out, model, g_gaits[model.Rig == RIG_TITAN ? int(GAIT_CLASSIC) : own], (model.Rig == RIG_TITAN) ? TitanPoseInput() : model.Base);
	if (model.Rig == RIG_TITAN) {
		std::fputs(",\n\"stand_v2heavy\":", out);
		Write_Pose(out, model, g_gaits[GAIT_V2HEAVY], TitanPoseInput());
	}
	std::fputs(",\n\"shot\":[", out);
	double const shot_end = (model.Rig == RIG_TITAN) ? 800.0 : ((model.Rig == RIG_WOLVERINE) ? 1600.0 : 0.0);
	float spin = 0.0f, speed = 0.0f;
	for (double ms = 0.0; ms <= shot_end; ms += SHOT_STEP_MS) {
		TitanPoseInput const in = Shot_Pose(model.Rig, model.Base, ms, spin, speed);
		std::fputs(ms > 0.0 ? ",\n" : "\n", out);
		Write_Pose(out, model, g_gaits[model.Rig == RIG_TITAN ? int(GAIT_HEAVY) : own], in);
	}
	std::fprintf(out, "],\n\"gait\":{\"name\":\"%s\"", g_gaits[own].Name);
	for (GaitField const & f : FIELDS) {
		double const val = double(g_gaits[own].*f.Value);
		std::fprintf(out, ",\"%s\":%g", f.Name, val);
	}
	std::fputs("}}\n", out);
	bool const ok = std::ferror(out) == 0;
	return (std::fclose(out) == 0 && ok) ? 0 : 1;
}
