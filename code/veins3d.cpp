// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "veins3d.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "ccini.h"
#include "cell.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "ion.h"
#include "map.h"
#include "meshclip.h"
#include "overlay.h"
#include "renderinterp.h"
#include "scenario.h"
#include "spritefx.h"
#include "tc_engine_glue.h"
#include "vein.h"
#include "veinlight.h"
#include "veinramp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Veins3D {
namespace {

bool _Enabled = false;


bool Active(void)
{
	return _Enabled && Options.Building3D && Options.HdArtwork && GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& GpuTerrain_True_Colour_Frame() && Tc32_Is_Shown();
}


// Only the step the stage timer is already taking. Never predict a change of state or start the idle loop.
int Following(VeinholeMonsterClass const & hole, int frame)
{
	static constexpr int poses[][13] = {
		{ 0, 6, 5, 4, 3, 2, 1, 0 },
		{ 3, 2, 1, 0 },
		{ 0, 7, 8, 9, 10, 10, 10, 10, 10, 9, 8, 7, 0 },
		{ 11, 10, 9, 8, 7, 0 }
	};
	static constexpr int count[] = { 8, 4, 13, 6 };
	int const state = hole.CurrentState;
	int const step = hole.Control.Fetch_Step();
	int const next = hole.Control.Fetch_Stage() + step;
	if (step == 0 || unsigned(state) >= VeinholeMonsterClass::STATE_COUNT || next < 0 || next >= count[state]) {
		return frame;
	}
	return poses[state][next];
}


// The light of the ground they grow on. Veins are no crystals: nothing of them shines in the dark.
void Ground_Share(CellClass const & cell, int brightness, int const (&tint)[3], float (&share)[3])
{
	if (Scen == nullptr) {
		share[0] = share[1] = share[2] = 1.0f;
		return;
	}
	VeinLight::Share(brightness, tint, IonStormClass::Render_Noon_Ambient(), cell.Height, Scen->LevelLight, Scen->GroundLight, share);
}


void Ground_Share(CellClass const & cell, float (&share)[3])
{
	int tint[3];
	cell.Display_Tint(tint[0], tint[1], tint[2]);
	Ground_Share(cell, cell.Display_Tile_Brightness(), tint, share);
}


void Light(GpuMeshInstance & inst, CellClass const & cell, bool fog)
{
	GpuSpriteOverlay over;
	GpuSprite_Get_Overlay(over);
	Ground_Share(cell, inst.Light);
	inst.GroundLit = true;
	inst.FixtureScale = fog ? 0.0f : std::min(0.299f * inst.Light[0] + 0.587f * inst.Light[1] + 0.114f * inst.Light[2], 1.0f);
	inst.NightWindow = fog ? 0.0f : over.Night;
}


int Patch(int frame, int ramp, CellClass const & cell)
{
	if (frame >= VeinRampLook::FIRST_RAMP && frame <= VeinRampLook::LAST_RAMP) {
		return 51 + ((ramp + cell.CellID.X + cell.CellID.Y) & 1);
	}
	return frame;
}


void Submit(CellClass const & cell, Point2D point, Rect const & clip, int z, int ramp, int frame, Motion const & motion, float const (&light)[3])
{
	Rect const viewport(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
	// Undo Overlay_Draw_Offset's lift of the carrier and its extra row. The model stands on the actual soil.
	point += Point2D(viewport.X, viewport.Y + 13);
	TibModels::Add_Vein(cell, point, viewport, z + 12, ramp & ~VeinRampLook::WARP_FLAG, frame, motion, light);
}

}


void Preload(bool present)
{
	// Options forces the old switch on. Honour the saved preference here without changing other models.
	_Enabled = ConfigINI.Get_Bool("Video", "Building3D", true);
	if (_Enabled && present) {
		TibModels::Preload_Veins();
		GpuMesh_Has_Animal("VEINHOLE");
		GpuMesh_Has_Animal("GRIP_HULL");
		GpuMesh_Has_Animal("GRIP_FOOT");
	}
}


bool Draw_Hole(VeinholeMonsterClass const & hole, Point2D point, int height)
{
	if (!Active() || !GpuMesh_Has_Room() || !TibModels::Veins_Ready() || !GpuMesh_Has_Animal("VEINHOLE")) {
		return false;
	}
	// Draw_All visits every hole, even those several screens away.
	if (point.X < -96 || point.X > TacticalRect.Width + 96 || point.Y < -136 || point.Y > TacticalRect.Height + 64
		|| Map.Is_Shrouded_Apparent(hole.CellID.As_Coord())) {
		return true;
	}
	auto const * set = GpuMesh_Animal_Clips("VEINHOLE");
	auto const * clip = set ? set->Find("FORM") : nullptr;
	if (!clip || clip->Count != VeinholeMonsterClass::FRAME_COUNT) {
		return false;
	}
	bool const fog = Map[hole.CellID].IsFogged;
	int const frame = fog ? 0 : std::clamp(hole.ShapeFrame, 0, 11);
	int const next = fog ? frame : Following(hole, frame);
	float const rate = float(std::max(1, hole.Control.Fetch_Rate()));
	float const at = std::clamp(1.0f - (float(hole.Control.Fetch_Timer()) - RenderInterp::Alpha()) / rate, 0.0f, 1.0f);
	CreatureClip::Pose pose;
	if (std::abs(next - frame) <= 1) {
		CreatureClip::Sample(*set, *clip, (float(frame) + float(next - frame) * at) / 11.0f, pose);
	} else {
		CreatureClip::Pose before;
		CreatureClip::Sample(*set, *clip, float(frame) / 11.0f, before);
		CreatureClip::Sample(*set, *clip, float(next) / 11.0f, pose);
		CreatureClip::Blend(before, at, pose);
	}
	float phase, excitement;
	if (!fog && Breath(hole, phase, excitement)) {
		float const breath = GpuVeinLook::BREATH_AMOUNT * std::sin(phase) * (1.0f + excitement * (GpuVeinLook::EXCITE_AMOUNT - 1.0f));
		for (auto & p : pose.Points) {
			float const r2 = p.Pos[0] * p.Pos[0] + p.Pos[1] * p.Pos[1];
			float const move = breath * std::clamp((1610.0f - r2) / 1300.0f, 0.0f, 1.0f);
			p.Pos[0] *= 1.0f + move;
			p.Pos[1] *= 1.0f + move;
			p.Pos[2] += move * 15.0f;
		}
	}

	GpuMeshInstance inst;
	std::snprintf(inst.Name, sizeof(inst.Name), "ANI_VEINHOLE");
	inst.IsBuilding = inst.Opening = true;
	inst.CastShadow = false;
	inst.DrawX = float(point.X);
	inst.DrawY = float(point.Y + 36);		// The approved camera placed the ground 36 rows below the picture's centre.
	inst.ZAdjust = -2 - height - 13;
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - inst.DrawY;
	inst.Floor[3] = -44.0f;				// Radius of the lip, in mesh units (Mesh_Buried).
	Set_Mesh_Clip(inst, TacticalRect);
	Light(inst, Map[hole.CellID], fog);
	// Only the hole takes the local soil tint. All fields use the original amber.
	bool const pacific = Scen && Scen->Theater == THEATER_PACIFICNW;
	inst.Light[0] *= pacific ? 0.95f : 1.02f;
	inst.Light[1] *= pacific ? 0.96f : 1.02f;
	inst.Light[2] *= pacific ? 1.02f : 0.90f;
	auto const root = GpuMeshPose::Mat34::RotZ(0.0f);
	inst.Parts = &root;
	inst.PartCount = 1;
	inst.Body = &pose;
	return GpuMesh_Add_Instance(inst);
}


bool Draw_Cell(CellClass const & cell, Point2D point, Rect const & clip, int z, int brightness, int const (&tint)[3], int ramp, int frame)
{
	if (!Active() || !cell.IsMapped || !TibModels::Veins_Ready()) {
		return false;
	}
	if (Map.Is_Shrouded_Apparent(cell.CellID.As_Coord())) {
		return true;
	}
	frame = Patch(frame, ramp, cell);
	if (frame < 0 || frame >= PATCHES) {
		return false;
	}
	Motion motion;
	if (cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
		auto const * clips = GpuMesh_Animal_Clips("VEINHOLE");
		auto const * form = clips ? clips->Find("FORM") : nullptr;
		if (!form || form->Count != VeinholeMonsterClass::FRAME_COUNT) {
			return false;
		}
		for (int dy = -1; dy <= 1 && !motion.Rim; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				Cell const c = cell.CellID + Cell(dx, dy);
				if (Map.Is_Valid(c) && Map[c].Overlay == OVERLAY_VEINHOLE) {
					motion.Rim = 5 - dx - 3 * dy;
					break;
				}
			}
		}
	}
	if (!cell.IsFogged) {
		if (!Read_Motion(cell, point.X, point.Y, z, brightness, ramp, frame, motion)) {
			return false;
		}
	} else {
		motion.Agitation = -1.0f;	// A still memory: no new clock, no look at its owner or the attacking unit.
	}
	float light[3];
	Ground_Share(cell, brightness, tint, light);
	Submit(cell, point, clip, z, ramp, frame, motion, light);
	return true;
}


bool Draw_Ghost(CellClass const & cell, SpriteFxVeinGhost const & ghost)
{
	if (!Active() || !TibModels::Veins_Ready()) {
		return false;
	}
	int const frame = Patch(ghost.Data, ghost.Ramp, cell);
	if (frame < 0 || frame >= PATCHES) {
		return false;
	}
	if (Map.Is_Shrouded_Apparent(cell.CellID.As_Coord())) {
		return true;
	}
	Motion motion;
	// When a junction changes, keep the old forks until the new ones have reached them.
	motion.Feed = ghost.Feed;
	float const left = 1.0f - ghost.Progress;
	float const retreat = 1.0f - GpuVeinLook::GROW_SECONDS / GpuVeinLook::GHOST_SECONDS;
	motion.Growth = ghost.Growth * (ghost.Wither < 0.0f ? left : std::min(1.0f, left / retreat));
	motion.Extra = ghost.Phase.Extra;
	motion.Flow = ghost.Phase.Flow;
	motion.Agitation = ghost.Phase.Agitation;
	motion.Wither = ghost.Phase.Wither;
	if (ghost.Wither < 0.0f) {
		motion.Wither += (1.0f - motion.Wither) * ghost.Progress;
	}
	float light[3];
	Ground_Share(cell, light);
	Submit(cell, Point2D(ghost.PointX, ghost.PointY), TacticalRect, ghost.ZAdjust, ghost.Ramp, frame, motion, light);
	return true;
}


namespace {

struct V3 {
	float X, Y, Z;

	V3 operator + (V3 b) const { return { X + b.X, Y + b.Y, Z + b.Z }; }
	V3 operator - (V3 b) const { return { X - b.X, Y - b.Y, Z - b.Z }; }
	V3 operator * (float w) const { return { X * w, Y * w, Z * w }; }
	float Dot(V3 b) const { return X * b.X + Y * b.Y + Z * b.Z; }
	V3 Cross(V3 b) const { return { Y * b.Z - Z * b.Y, Z * b.X - X * b.Z, X * b.Y - Y * b.X }; }
	V3 Unit(V3 fallback) const { return Dot(*this) > 1.e-7f ? *this * (1.0f / std::sqrt(Dot(*this))) : fallback; }
};


// Sweep rings perpendicular to the path. Carry their axes from one ring to the next so a vertical section cannot turn over.
void Sweep(Knot const * cord, int segments, float x, float y, float sec, float seed, bool foot, CreatureClip::Point * out)
{
	constexpr int last = 8;
	V3 centre[last + 1];
	float radius[last + 1];
	float distance[last + 1];
	for (int i = 0; i <= last; ++i) {
		float const at = float(i * segments) / float(last);
		int const j = std::min(int(at), segments - 1);
		auto const between = [=](float a, float b) { return a + (b - a) * (at - float(j)); };
		Knot const & a = cord[j];
		Knot const & b = cord[j + 1];
		float const right = between(a.X, b.X) - x;
		float const height = between(a.Up, b.Up);
		float const toward = 2.0f * (between(a.Y, b.Y) - y + height);
		// Around the braid the near and far strands separate along the eye ray.
		float const round = between(a.Front, b.Front);
		centre[i] = { 0.70710678f * (right + toward) + 0.61237244f * round,
			0.70710678f * (right - toward) - 0.61237244f * round, 1.15470054f * height + 0.5f * round };
		radius[i] = between(a.Radius, b.Radius);
		distance[i] = between(a.Along, b.Along);
	}

	static constexpr float cs[8] = { 1, 0.70710678f, 0, -0.70710678f, -1, -0.70710678f, 0, 0.70710678f };
	V3 axis = { 0.0f, 0.0f, 1.0f };
	V3 tangent = { 1.0f, 0.0f, 0.0f };
	for (int i = 0; i <= last; ++i) {
		tangent = (centre[std::min(i + 1, last)] - centre[std::max(0, i - 1)]).Unit(tangent);
		V3 const alt = std::abs(tangent.X) < 0.8f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 };
		V3 const side = tangent.Cross(axis).Unit(tangent.Cross(alt).Unit({ 0, 1, 0 }));
		axis = side.Cross(tangent);
		float const wave = std::cos(distance[i] * 0.18f - sec * 5.0f + seed * 6.2831853f);
		float const surge = std::clamp((wave - 0.35f) / 0.65f, 0.0f, 1.0f);
		for (int j = 0; j < 8; ++j) {
			V3 const n = axis * cs[j] + side * cs[(j + 6) & 7];
			V3 const p = centre[i] + n * radius[i];
			float const ridge = 0.5f + 0.5f * n.Z;
			float const copper = foot ? 0.0f : (0.12f + 0.58f * surge * surge * (3.0f - 2.0f * surge)) * ridge * ridge;
			out[8 * i + j] = { { p.X, p.Y, p.Z }, { n.X, n.Y, n.Z }, copper };
		}
	}
}

}


bool Draw_Grip(CellClass const & cell, Braid const & braid, int cords, int segments, float const * seeds, bool foot, float x, float y, float ground, float sec, float alpha)
{
	if (!Active() || !GpuMesh_Has_Room()) {
		return false;
	}
	char const * name = foot ? "GRIP_FOOT" : "GRIP_HULL";
	if (!GpuMesh_Has_Animal(name)) {
		return false;
	}
	auto const * set = GpuMesh_Animal_Clips(name);
	int const count = foot ? 3 : 4;
	if (!set || int(set->Head.Points) != count * 72 || cords > count || segments < 1 || segments > 8) {
		return false;
	}
	CreatureClip::Pose pose;
	pose.Points.resize(count * 72);		// A missing cord at the low budget has all its vertices in one place.
	for (int k = 0; k < cords; ++k) {
		Sweep(braid.Cord[k], segments, x, y, sec, seeds[k], foot, &pose.Points[k * 72]);
	}
	GpuMeshInstance inst;
	std::snprintf(inst.Name, sizeof(inst.Name), "ANI_%s", name);
	inst.DrawX = x;
	inst.DrawY = y;
	inst.ZAdjust = int(std::round(ground)) - 1;
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - y;
	inst.CastShadow = false;
	inst.Gone = 1.0f - alpha;
	inst.HouseRamp[0][0] = 0.98f;
	inst.HouseRamp[0][1] = 0.52f;
	inst.HouseRamp[0][2] = 0.23f;
	Set_Mesh_Clip(inst, TacticalRect);
	Light(inst, cell, false);
	auto const root = GpuMeshPose::Mat34::RotZ(0.0f);
	inst.Parts = &root;
	inst.PartCount = 1;
	inst.Body = &pose;
	return GpuMesh_Add_Instance(inst);
}


}
