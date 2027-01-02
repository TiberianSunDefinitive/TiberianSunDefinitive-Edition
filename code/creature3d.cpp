/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "creature3d.h"

#include "_rect.h"
#include "_rules.h"
#include "accessoptions.h"
#include "actionspot.h"
#include "cloak.h"
#include "creatureclip.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "horde.h"
#include "infantry.h"
#include "infantryframes.h"
#include "infatype.h"
#include "meshclip.h"
#include "observerzoom.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "shaderfx.h"
#include "spritefx.h"
#include "tactical.h"
#include "tc32/tc_look.hpp"
#include "tc_engine_glue.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"
#include "voxel.h"
#include "wildframes.h"
#include "wildlight.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace {

float const TURN = 6.28318531f;
double const LEPTON_TO_MESH = 33.9411255 / 256.0;
double const STEP_MAX = 0.5 * CELL_LEPTON;	// Farther than this between two pictures it was put there, and did not walk.
float const BLEND_SECONDS = 0.14f;		// From one action into the next, game seconds as everything here.
float const JUMP = 0.12f;				// A clip that is this much of its length off its course has begun anew.
float const GROW_SECONDS = 0.6f;		// Two small visceroids have become a large one, that begins
float const GROW_FROM = 0.62f;			// at this share of its size, as large as they were.
float const TURN_RATE = 14.0f;			// How fast a soldier-like animal's heading is followed, a second: the simulation turns it at once.
float const FAR_ZOOM = 1.68f;			// Below this magnification the far model is drawn, as with trees.
unsigned const FORGET = 120;			// Pictures without it.
unsigned const NEW_TO_SIGHT = 8;

struct Motion
{
	TechnoClass const * Owner = nullptr;
	unsigned Last = 0;			// The picture it was last drawn in,
	double Clock = 0.0;			// and when.
	Coord At = Coord(0, 0, 0);
	std::string Model;
	float Yaw = 0.0f;
	double Round = 0.0;			// Rounds of its walk since it set out.
	float Hidden = 0.0f;		// UnitClass::HideDepth, without its steps.
	float Grown = 1.0f;
	char const * Role = nullptr;
	float Share = 0.0f;
	float Blend = 0.0f;			// Seconds left of the way from Before.
	unsigned Burnt = 0;			// The picture its flames were last drawn in.
	CreatureClip::Pose Before;
	CreatureClip::Pose Shown;
};

std::unordered_map<std::uint64_t, Motion> _Motions;


// What it does now: the clip and the place in it, 0 .. 1.
struct Act
{
	char const * Role = "stand";
	float Share = 0.0f;
	bool Walks = false;			// The place is that of its walk.
	double Rounds = -1.0;		// Of the walk by the simulation's count of its pictures; below 0 it has none.
};


bool Is_Animal(UnitTypeClass const & type)
{
	return(type.IsJellyfish || type.IsSmallVisceroid || type.IsLargeVisceroid || type.HabitatTerms.IsLocked);
}


bool Is_Animal(InfantryTypeClass const & type)
{
	return(type.IsDoggie || type.HabitatTerms.IsLocked);
}


bool Enabled(void)
{
	return(Options.HdArtwork && Tc32_Is_Shown() && GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame() && GpuTerrain_World_View_Active() && GpuMesh_Available());
}


int Look_Count(TechnoTypeClass const & type)
{
	bool const is_original = (type.RTTI == RTTI_UNITTYPE && static_cast<UnitTypeClass const &>(type).IsJellyfish)
		|| (type.RTTI == RTTI_INFANTRYTYPE && static_cast<InfantryTypeClass const &>(type).IsDoggie);
	return(is_original ? 3 : 1);
}


std::string Model_Name(char const * image, int look, bool far_view)
{
	std::string name = image;
	if (look > 0) {
		name += "_" + std::to_string(look + 1);
	}
	return(far_view ? name + "_LO" : name);
}


void Request(TechnoTypeClass const & type)
{
	for (int look = 0; look < Look_Count(type); look++) {
		GpuMesh_Has_Animal(Model_Name(type.Graphic_Name(), look, true).c_str());
		GpuMesh_Has_Animal(Model_Name(type.Graphic_Name(), look, false).c_str());
	}
}


// The model for this magnification, the other one while it is not loaded, or an empty name. The same look its picture has.
std::string Pick_Model(TechnoTypeClass const & type, int id)
{
	int const look = tc32::LookOf(std::uint32_t(id), Look_Count(type));
	bool const is_far = Camera_Zoom() < FAR_ZOOM;
	for (bool const far_view : { is_far, !is_far }) {
		std::string const name = Model_Name(type.Graphic_Name(), look, far_view);
		if (GpuMesh_Has_Animal(name.c_str())) {
			return(name);
		}
	}
	return(std::string());
}


Motion & State(TechnoClass const & animal)
{
	static unsigned _swept = 0;
	unsigned const picture = GpuMesh_Picture();
	if (picture - _swept >= 64) {
		std::erase_if(_Motions, [picture](auto const & item) { return(picture - item.second.Last > FORGET); });
		_swept = picture;
	}
	Motion & state = _Motions[(std::uint64_t(animal.RTTI) << 32) | std::uint32_t(animal.Fetch_ID())];
	if (state.Owner != &animal) {
		state = Motion();
		state.Owner = &animal;
	}
	return(state);
}


float Stage_Of(StageClass const & stage)
{
	return(float(stage.Fetch_Stage()) + InfantryFrames::Stage_Share(stage.Fetch_Rate(), stage.Fetch_Timer(), RenderInterp::Alpha()));
}


// Its clip from the fields that pick the picture (UnitClass::Creature_Shape, Wild_Shape and Unit_Draw_Shape).
Act Act_Of(UnitClass const & animal, float hidden)
{
	UnitTypeClass const & type = *animal.Class;
	float const alpha = RenderInterp::Alpha();
	Act act;
	if (type.IsSmallVisceroid || type.IsLargeVisceroid) {
		// 90 pictures lying there, then five of an arm for each of eight ways (Visceroid_AI).
		float const stage = Stage_Of(animal);
		if (animal.Fetch_Stage() >= 90) {
			static char const * const _arms[8] = { "fire0", "fire1", "fire2", "fire3", "fire4", "fire5", "fire6", "fire7" };
			int const arm = std::clamp((animal.Fetch_Stage() - 90) / 5, 0, 7);
			act.Role = _arms[arm];
			act.Share = (stage - 90.0f - 5.0f * float(arm)) / 4.0f;
		} else {
			act.Share = stage / 90.0f;
		}
		return(act);
	}
	if (type.IsJellyfish) {
		// 16 pictures of drifting, then 16 of a discharge (Jellyfish_AI).
		float const stage = Stage_Of(animal);
		bool const strikes = animal.Fetch_Stage() >= 16;
		act.Role = strikes ? "fire" : "walk";
		act.Share = strikes ? (stage - 16.0f) / 15.0f : stage / 16.0f;
		return(act);
	}
	if (animal.DeathCounter >= 0) {
		act.Role = "death";
		act.Share = (float(animal.DeathCounter) + alpha) / float(std::max(type.DeathFrameRate * (type.DeathFrames - 1), 1));
	} else if (animal.HideDepth > 0 || (hidden > 0.02f && animal.FiringSyncDelay < 0)) {
		act.Role = "hide";
		act.Share = (hidden - 1.0f) / float(std::max(int(type.HideFrames) - 1, 1));
	} else if (animal.FiringSyncDelay >= 0) {
		act.Role = "fire";
		act.Share = (float(2 * type.FiringFrames - 1 - animal.FiringSyncDelay) + alpha) / float(std::max(2 * (type.FiringFrames - 1), 1));
	} else if (animal.Locomotion != NULL && const_cast<UnitClass &>(animal).Locomotion->Is_Moving()) {
		act.Role = "walk";
		act.Walks = true;
		act.Rounds = double(animal.TotalFramesWalked) / double(std::max(int(type.WalkFrames), 1));
	} else {
		double const pictures = (double(Frame) + double(alpha)) / double(WildFrames::STAND_TICKS) + double(std::uint32_t(animal.Fetch_ID()));
		act.Share = float(std::fmod(pictures / double(std::max(int(type.StandingFrames), 1)), 1.0));
	}
	return(act);
}


Act Act_Of(InfantryClass const & animal)
{
	InfantryFrames::Moment moment;
	float share = 0.0f;
	bool const is_synced = RenderInterp::Soldier_Pose(animal, moment, share);
	DoType doing = is_synced ? moment.Doing : animal.Doing;
	if (doing < DO_FIRST || doing >= DO_COUNT) {
		doing = DO_STAND_READY;
	}
	DoInfoStruct const * const controls = animal.Class->DoControls;
	float const count = float(std::max(controls[doing].Count, 1));
	float const stage = is_synced
		? float(moment.Stage) + InfantryFrames::Stage_Share(moment.Rate, moment.Timer, share)
		: Stage_Of(animal);
	float const once = stage / std::max(count - 1.0f, 1.0f);
	bool const is_fiend = animal.Class->IsDoggie;

	Act act;
	switch (doing) {
		case DO_WALK:
		case DO_CRAWL:
			act.Role = "walk";
			act.Walks = true;
			if (is_fiend) act.Share = InfantryFrames::Own_Place(animal.Fetch_ID());
			break;

		case DO_FIRE_WEAPON:
		case DO_FIRE_PRONE:
			act.Role = "fire";
			act.Share = once;
			break;

		case DO_STAND_GUARD:
			act.Role = is_fiend ? "stand" : "guard";
			break;

		// Only a Fiend lies down. Its idle clip looks round from there, over and over.
		case DO_LIE_DOWN:
			act.Role = is_fiend ? "down" : "stand";
			act.Share = is_fiend ? once : 0.0f;
			break;

		case DO_PRONE:
			act.Role = is_fiend ? "down" : "stand";
			act.Share = is_fiend ? 1.0f : 0.0f;
			break;

		case DO_GET_UP:
			act.Role = is_fiend ? "down" : "stand";
			act.Share = is_fiend ? 1.0f - stage / count : 0.0f;
			break;

		case DO_IDLE1:
		case DO_IDLE2:
			act.Role = (is_fiend || doing == DO_IDLE1) ? "idle" : "idle2";
			act.Share = is_fiend ? stage / count : once;
			break;

		case DO_GUN_DEATH:
		case DO_EXPLOSION_DEATH:
		case DO_EXPLOSION2_DEATH:
		case DO_GRENADE_DEATH:
		case DO_FIRE_DEATH:
			// The sheet says which of them are one and the same.
			act.Role = "death";
			if (controls[doing].Frame != controls[DO_GUN_DEATH].Frame) {
				act.Role = is_fiend ? "burn" : "death2";
			}
			act.Share = once;
			break;

		default:
			break;
	}
	return(act);
}


/// <summary>
/// Brings the animal's body to where it is in this picture.
/// </summary>
/// <param name="at">Where it is drawn.</param>
/// <param name="yaw">Its heading, radians.</param>
/// <param name="yaw_rate">How fast the drawn heading follows that one, a second; 0: at once.</param>
/// <returns>bool; has the model a clip for what it does?</returns>
bool Move_On(Motion & state, std::string const & model, CreatureClip::Set const & clips, Act const & act, Coord const & at, float yaw, float yaw_rate)
{
	CreatureClip::ClipEntry const * const clip = clips.Find(act.Role);
	if (clip == nullptr) {
		return(false);
	}
	unsigned const picture = GpuMesh_Picture();
	double const now = RenderInterp::Game_Seconds();
	bool const is_new = state.Role == nullptr || picture - state.Last > NEW_TO_SIGHT;
	if (!is_new && picture == state.Last && state.Model == model) {
		return(true);
	}
	float const dt = is_new ? 0.0f : float(std::clamp(now - state.Clock, 0.0, 0.25));

	if (act.Walks) {
		bool const sets_out = is_new || std::strcmp(state.Role, act.Role) != 0;
		if (sets_out) {
			state.Round = act.Rounds >= 0.0 ? std::fmod(act.Rounds, 1.0) : act.Share;
		} else if (clip->Travel > 0.0f) {
			// The feet stand still on the ground while the body passes over them.
			double const covered = std::hypot(double(at.X - state.At.X), double(at.Y - state.At.Y));
			if (covered < STEP_MAX) {
				state.Round += covered * LEPTON_TO_MESH / double(clip->Travel);
			}
		} else {
			state.Round += double(dt) / std::max(double(clip->Seconds), 0.05);
			if (act.Rounds >= 0.0) {
				// Never more than one of the old pictures off the simulation's count.
				double const off = std::remainder(act.Rounds - state.Round, 1.0);
				state.Round += off - std::clamp(off, -0.125, 0.125);
			}
		}
		state.Round -= std::floor(state.Round);
	}
	float const share = act.Walks ? float(state.Round) : act.Share;

	bool const is_changed = !is_new && std::strcmp(state.Role, act.Role) != 0;
	bool is_jump = false;
	if (!is_new && !is_changed && !act.Walks && clip->Seconds > 0.0f
		&& std::strcmp(act.Role, "down") != 0 && std::strcmp(act.Role, "hide") != 0) {
		float const course = share - state.Share - dt / clip->Seconds;
		is_jump = std::fabs(clip->Loops != 0 ? std::remainder(course, 1.0f) : std::min(course, 0.0f)) > JUMP;
	}
	if (is_changed || is_jump) {
		std::swap(state.Before, state.Shown);
		state.Blend = BLEND_SECONDS;
	} else if (is_new) {
		state.Blend = 0.0f;
		state.Yaw = yaw;
	}
	CreatureClip::Sample(clips, *clip, share, state.Shown);
	if (state.Blend > 0.0f) {
		float const way = 1.0f - state.Blend / BLEND_SECONDS;
		CreatureClip::Blend(state.Before, way * way * (3.0f - 2.0f * way), state.Shown);
		state.Blend -= dt;
	}
	float const follows = yaw_rate > 0.0f ? 1.0f - std::exp(-yaw_rate * dt) : 1.0f;
	state.Yaw = std::remainder(state.Yaw + follows * std::remainder(yaw - state.Yaw, TURN), TURN);
	state.Grown = std::min(state.Grown + dt / GROW_SECONDS, 1.0f);
	state.Role = act.Role;
	state.Share = share;
	state.Model = model;
	state.At = at;
	state.Clock = now;
	state.Last = picture;
	return(true);
}


// The instance's light, its own glow, what stealth makes of it, and its body; its place is the caller's.
bool Show(TechnoClass const & animal, int brightness, Motion & state, CreatureClip::Set const & clips, GpuMeshInstance & inst)
{
	CreatureClip::Pose const & pose = state.Shown;
	if (pose.Shows <= 0.004f) {
		return(true);
	}
	std::snprintf(inst.Name, sizeof(inst.Name), "ANI_%s", state.Model.c_str());
	inst.DrawY += clips.Head.Down;
	inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - inst.DrawY;
	Vehicle3D::Set_Light(animal, animal.Apparent_Brightness(brightness), inst);
	for (int c = 0; c < 3; c++) {
		inst.Light[c] *= pose.Tint[c];
	}
	if (clips.FleshAt != 0u) {
		std::copy(clips.Head.Flesh, clips.Head.Flesh + 3, inst.HouseRamp[0]);
	}
	WildLight::Glow glow;
	if (WildLight::Glow_Of(animal, glow)) {
		inst.FixtureScale = pose.Glow * glow.Factor;
		inst.NightWindow = pose.Glow * glow.Factor * glow.Darkness;
	}
	float stretch = 1.0f;
	float snow_day = 0.0f;
	GpuSprite_Get_Painted_Shadow(inst.ShadowDark, stretch, snow_day);
	inst.ShadowDark *= std::max(2.0f * pose.Shows - 1.0f, 0.0f);		// Sooner than the body, or it would darken what shines through.
	StealthEngineClass::Model_Look(animal, inst);
	inst.CastShadow = !inst.Ghost && !inst.Card;
	if (pose.Shows < 0.996f) {
		(inst.Card ? inst.Share : inst.Gone) = inst.Card ? inst.Share * pose.Shows : 1.0f - pose.Shows;
	}

	float const grown = state.Grown * state.Grown * (3.0f - 2.0f * state.Grown);
	float const size = GROW_FROM + (1.0f - GROW_FROM) * grown;
	GpuMeshPose::Mat34 root = GpuMeshPose::Mat34::RotZ(state.Yaw);
	for (int row = 0; row < 3; row++) {
		for (int column = 0; column < 3; column++) {
			root.M[row * 4 + column] *= size;
		}
	}
	inst.Parts = &root;
	inst.PartCount = 1;
	inst.Body = &pose;
	if (!GpuMesh_Add_Instance(inst)) {
		return(false);
	}
	if (!inst.Ghost) {
		Action_Spot_Note(animal, inst);
	}
	return(true);
}


// The flames on the back of a burning animal: three of the shader's (ShaderFX::Flame_Anim) along its body, up and down again over its death.
void Draw_Flames(InfantryClass const & animal, Motion & state, CreatureClip::Set const & clips, GpuMeshInstance const & inst)
{
	if (state.Burnt == GpuMesh_Picture() || inst.Card || !GpuCfx_Recording()) {
		return;
	}
	state.Burnt = GpuMesh_Picture();
	static float const _course[6][2] = { { 0.0f, 0.70f }, { 0.15f, 0.88f }, { 0.55f, 0.92f }, { 0.75f, 0.66f }, { 0.90f, 0.40f }, { 1.0f, 0.0f } };
	float const share = std::clamp(state.Share, 0.0f, 1.0f);
	float amount = 0.0f;
	for (int i = 1; i < 6; i++) {
		if (share <= _course[i][0]) {
			amount = std::lerp(_course[i - 1][1], _course[i][1], (share - _course[i - 1][0]) / (_course[i][0] - _course[i - 1][0]));
			break;
		}
	}
	if (amount <= 0.01f) {
		return;
	}
	float mid[3] = {};
	float back = 1.0e9f;
	float front = -1.0e9f;
	int count = 0;
	for (std::size_t i = 0; i < state.Shown.Points.size(); i++) {
		if (clips.PartOf[i] != CreatureClip::NO_PART) {
			float const (&pos)[3] = state.Shown.Points[i].Pos;
			for (int c = 0; c < 3; c++) {
				mid[c] += pos[c];
			}
			back = std::min(back, pos[0]);
			front = std::max(front, pos[0]);
			count++;
		}
	}
	if (count == 0) {
		return;
	}
	float const now = float(std::fmod(RenderInterp::Game_Seconds(), 10000.0));
	float const flicker = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? ShaderFxLook::Blast::REDUCED_FLASH : 1.0f;
	float const across = GpuMeshPose::INV_SQRT2 * (std::cos(state.Yaw) + std::sin(state.Yaw));
	float const down = 0.5f * GpuMeshPose::INV_SQRT2 * (std::cos(state.Yaw) - std::sin(state.Yaw));
	float const x = inst.DrawX + GpuMeshPose::INV_SQRT2 * (mid[0] * std::cos(state.Yaw) + mid[0] * std::sin(state.Yaw)) / float(count);
	float const row = inst.DrawY - 0.8660254f * 0.55f * mid[2] / float(count);
	for (int k = -1; k <= 1; k++) {
		unsigned const id = unsigned(animal.Fetch_ID()) * 4u + unsigned(k + 1);
		float const along = float(k) * 0.27f * (front - back);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_FLAME;
		s.Seed = ShaderFX::Hash(id, 23u);
		s.Time = now;
		s.A = ShaderFxLook::Flame::A * std::min(amount * 1.4f, 1.0f);
		s.P[0] = (k == 0 ? 9.5f : 7.5f) * (0.55f + 0.45f * amount);
		s.P[1] = (k == 0 ? 25.0f : 20.0f) * (0.35f + 0.65f * amount) * (0.90f + 0.20f * s.Seed);
		s.P[3] = amount;
		s.P[4] = flicker;
		float const base = row + along * down;
		// It sorts before the whole of the body, which reaches some twenty rows nearer than the ground it stands on.
		GpuCfx_Upright(s, x + along * across + 0.5f, base + 0.5f, s.P[0], s.P[1], float(inst.ZAdjust) + (base - inst.DrawY) - 26.0f);
	}
	GpuCfxShape glow;
	glow.Time = now;
	glow.G = 0.62f;
	glow.B = 0.26f;
	glow.A = 0.30f * amount * flicker;
	glow.P[1] = 1.3f;
	glow.Upright = true;
	GpuCfx_Box(glow, x + 0.5f, row - 8.5f, 26.0f, 20.0f, float(inst.ZAdjust) + (row - inst.DrawY) - 26.0f);
}

}


void Creature3D::Clear(void)
{
	_Motions.clear();
}


void Creature3D::Preload_Scenario(void)
{
	if (!Options.HdArtwork || !GpuMesh_Available()) {
		return;
	}
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * const unit = Units[index];
		if (unit != NULL && unit->IsActive && unit->Class != NULL && Is_Animal(*unit->Class)) {
			Request(*unit->Class);
			if (unit->Class->IsSmallVisceroid && Rule->LargeVisceroid != NULL) {
				Request(*Rule->LargeVisceroid);
			}
		}
	}
	for (int index = 0; index < Infantry.Count(); index++) {
		InfantryClass const * const soldier = Infantry[index];
		if (soldier != NULL && soldier->IsActive && soldier->Class != NULL && Is_Animal(*soldier->Class)) {
			Request(*soldier->Class);
		}
	}
	// Those the wildlife director puts on the map of a match (Wildlife::Tick), and what soldiers dying in Tiberium leave.
	if (Session.Type == GAME_NORMAL || Scen == NULL || !Scen->Allows_Tiberium_Lifeforms()) {
		return;
	}
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypeClass const & type = *UnitTypes[index];
		if ((type.HabitatTerms.IsLocked && type.WildTraits.Max > 0) || &type == Rule->SmallVisceroid || &type == Rule->LargeVisceroid) {
			Request(type);
		}
	}
	for (int index = 0; index < InfantryTypes.Count(); index++) {
		if (InfantryTypes[index]->HabitatTerms.IsLocked && InfantryTypes[index]->WildTraits.Max > 0) {
			Request(*InfantryTypes[index]);
		}
	}
}


bool Creature3D::Has_Resident_Model(InfantryClass const & animal)
{
	if (!Options.HdArtwork || !GpuMesh_Available() || animal.Class == NULL || !Is_Animal(*animal.Class)) {
		return(false);
	}
	int const look = tc32::LookOf(std::uint32_t(animal.Fetch_ID()), Look_Count(*animal.Class));
	char const * const image = animal.Class->Graphic_Name();
	return(GpuMesh_Animal_Clips(Model_Name(image, look, true).c_str()) != nullptr || GpuMesh_Animal_Clips(Model_Name(image, look, false).c_str()) != nullptr);
}


bool Creature3D::Is_Coming(InfantryClass const & animal)
{
	if (animal.Class == NULL || !Is_Animal(*animal.Class) || !Enabled() || !GpuMesh_Has_Room()
		|| animal.CurrentTube >= 0 || animal.Doing == DO_STRUGGLE || animal.Shown_Class() != animal.Class) {
		return(false);
	}
	int const look = tc32::LookOf(std::uint32_t(animal.Fetch_ID()), Look_Count(*animal.Class));
	char const * const image = animal.Class->Graphic_Name();
	return(!Has_Resident_Model(animal) && (GpuMesh_Is_Coming(("ANI_" + Model_Name(image, look, true)).c_str())
		|| GpuMesh_Is_Coming(("ANI_" + Model_Name(image, look, false)).c_str())));
}


bool Creature3D::Draw(UnitClass const & animal, Point2D const & point, Rect const & clip, int brightness)
{
	bool const ghost = GpuSprite_Ghost_Open() || GpuMesh_Ghost_Active();
	if (animal.Class == NULL || !Is_Animal(*animal.Class) || !Enabled() || !GpuMesh_Has_Room()
		|| animal.CurrentTube >= 0 || animal.Visual_Character() == VISUAL_HIDDEN) {
		return(false);
	}
	UnitTypeClass const & type = *animal.Class;
	bool const is_visceroid = type.IsSmallVisceroid || type.IsLargeVisceroid;
	if (is_visceroid && VisceroidsAsSnoBees) {
		return(false);
	}
	std::string const model = Pick_Model(type, animal.Fetch_ID());
	CreatureClip::Set const * const clips = GpuMesh_Animal_Clips(model.c_str());
	if (clips == nullptr) {
		return(false);
	}

	Coord const stands = animal.Center_Coord();
	Coord drawn = stands;
	unsigned short heading = static_cast<unsigned short>(animal.PrimaryFacing.Current().As_Int());
	int const lift = RenderInterp::Lerp(&animal, drawn, &heading) ? drawn.Z - stands.Z : 0;
	// A visceroid has no front: its lobes and the ways of its arm are those of the map.
	float const yaw = is_visceroid ? 0.0f : float(VoxelFacing::Exact_Radian(DirType(int(heading))));

	Motion ghost_state;
	if (ghost) {
		auto const found = _Motions.find((std::uint64_t(animal.RTTI) << 32) | std::uint32_t(animal.Fetch_ID()));
		if (found != _Motions.end() && found->second.Owner == &animal) {
			ghost_state = found->second;
		} else {
			ghost_state.Owner = &animal;
		}
	}
	Motion & state = ghost ? ghost_state : State(animal);
	unsigned const picture = GpuMesh_Picture();
	if (state.Role != nullptr && type.IsLargeVisceroid && Rule->SmallVisceroid != NULL
		&& state.Model.compare(0, std::strlen(Rule->SmallVisceroid->Graphic_Name()), Rule->SmallVisceroid->Graphic_Name()) == 0) {
		state.Grown = 0.0f;
	}
	if (type.HideFrames > 0 && picture != state.Last) {
		float const depth = float(animal.HideDepth);
		float const dt = float(std::clamp(RenderInterp::Game_Seconds() - state.Clock, 0.0, 0.25));
		float const step = dt * float(TICKS_PER_SECOND) / float(WildFrames::HIDE_TICKS) * 1.1f;
		bool const is_new = state.Role == nullptr || picture - state.Last > NEW_TO_SIGHT;
		state.Hidden = is_new ? depth : state.Hidden + std::clamp(depth - state.Hidden, -step, step);
	}
	if (!Move_On(state, model, *clips, Act_Of(animal, state.Hidden), drawn, yaw, 0.0f)) {
		return(false);
	}

	GpuMeshInstance inst;
	inst.Ghost = ghost;
	inst.DrawX = float(point.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(point.Y) + RenderInterp::DrawRestY;
	Set_Mesh_Clip(inst, clip);
	// The depth its picture has (UnitClass::Unit_Draw_Shape, TechnoClass::Techno_Draw_Object).
	inst.ZAdjust = animal.HeightAGL == 0 ? animal.Get_Z_Adjust() : -Tactical::Z_Lepton_To_Pixel(animal.Height);
	if (type.IsJellyfish) {
		inst.ZAdjust -= Tactical::Z_Lepton_To_Pixel(animal.PositionCoord.Z);
	}
	if (animal.HeightAGL > 0) {
		inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(std::max(animal.HeightAGL + lift, 0)));
	}
	Vehicle3D::Stand_On(drawn, animal.IsOnBridge, inst);
	return(Show(animal, brightness, state, *clips, inst));
}


bool Creature3D::Draw(InfantryClass const & animal, Point2D point, Rect const & clip, int brightness, int height_agl, int glide_height)
{
	bool const ghost = GpuSprite_Ghost_Open() || GpuMesh_Ghost_Active();
	if (animal.Class == NULL || !Is_Animal(*animal.Class) || !Enabled() || !GpuMesh_Has_Room()
		|| animal.CurrentTube >= 0 || animal.Doing == DO_STRUGGLE || animal.Shown_Class() != animal.Class) {
		return(false);
	}
	std::string const model = Pick_Model(*animal.Class, animal.Fetch_ID());
	CreatureClip::Set const * const clips = GpuMesh_Animal_Clips(model.c_str());
	if (clips == nullptr) {
		return(false);
	}
	Coord drawn = animal.Center_Coord();
	RenderInterp::Lerp(&animal, drawn);
	Motion ghost_state;
	if (ghost) {
		auto const found = _Motions.find((std::uint64_t(animal.RTTI) << 32) | std::uint32_t(animal.Fetch_ID()));
		if (found != _Motions.end() && found->second.Owner == &animal) {
			ghost_state = found->second;
		} else {
			ghost_state.Owner = &animal;
		}
	}
	Motion & state = ghost ? ghost_state : State(animal);
	float const yaw = float(VoxelFacing::Exact_Radian(animal.PrimaryFacing.Current()));
	if (!Move_On(state, model, *clips, Act_Of(animal), drawn, yaw, TURN_RATE)) {
		return(false);
	}

	GpuMeshInstance inst;
	inst.Ghost = ghost;
	Rect const viewport(clip.X - TacticalRect.X, clip.Y - TacticalRect.Y, clip.Width, clip.Height);
	inst.DrawX = float(point.X + viewport.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(point.Y + viewport.Y) + RenderInterp::DrawRestY;
	inst.ClipX0 = viewport.X;
	inst.ClipY0 = viewport.Y;
	inst.ClipX1 = viewport.X + viewport.Width;
	inst.ClipY1 = viewport.Y + viewport.Height;
	inst.ZAdjust = animal.Get_Z_Adjust();
	if (height_agl > 0) {
		inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(std::max(height_agl + glide_height, 0)));
	}
	Vehicle3D::Stand_On(drawn, animal.IsOnBridge, inst);
	bool const horde = !ghost && Horde::Is_Horde(animal.House) && SpriteFx_Tag_Horde(animal);
	bool const is_drawn = Show(animal, brightness, state, *clips, inst);
	SpriteFx_Clear(horde);
	if (!ghost && is_drawn && std::strcmp(state.Role, "burn") == 0) {
		Draw_Flames(animal, state, *clips, inst);
	}
	return(is_drawn);
}
