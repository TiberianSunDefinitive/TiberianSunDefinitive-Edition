/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "sign3d.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "framesmooth.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "ion.h"
#include "lightcon.h"
#include "map.h"
#include "meshclip.h"
#include "options.h"
#include "renderinterp.h"
#include "scenario.h"
#include "shapeset.h"
#include "signcourse.h"
#include "tactical.h"
#include "vehicle3d.h"

#include <algorithm>
#include <cstring>
#include <vector>


namespace {

// How far the far half of a turning sign comes forward, so that what its picture covered does not cut into it.
int const FORWARD = 12;
// A sign hangs over its cell: its shadow is fainter than that of what stands on the ground.
float const SHADOW = 0.65f;

// A sign that has been seen. Its course is kept in seconds of the picture, which do not pass faster than those on the wall.
struct Seen
{
	int ID = 0;							// Of the animation.
	SignCourse::SignType Type = SignCourse::SIGN_NONE;
	double From = 0.0;					// Pictures already run when it was first seen,
	double Since = 0.0;					// and when that was.
	double Own = 0.0;					// Where the animation itself was last.
	Coord Place;						// Where it was drawn last,
	int Raise = 0;						// how much higher than its place, pixels,
	int Depth = 0;						// and at which depth.
	bool IsDrawn = false;				// In this picture.
};

std::vector<Seen> _Seen;


bool Enabled(void)
{
	return(GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame());
}


SignCourse::SignType Type_Of(AnimClass const & anim)
{
	if (anim.Class == NULL || anim.IsBuildingAnim) {
		return(SignCourse::SIGN_NONE);
	}
	for (int i = 0; i < SignCourse::SIGN_COUNT; ++i) {
		if (anim.Class->Stages == SignCourse::SIGNS[i].Pictures && stricmp(anim.Class->IniName, SignCourse::SIGNS[i].Anim) == 0) {
			// Other art under the name keeps its picture; when no base .SHP is present, match by IniName and metadata.
			ShapeSet const * const shape = static_cast<ShapeSet const *>(anim.Get_Image_Data());
			bool const stock = anim.Class->Start == 0 && (shape == NULL || shape->Get_Count() == SignCourse::SIGNS[i].Pictures);
			return(stock ? SignCourse::SignType(i) : SignCourse::SIGN_NONE);
		}
	}
	return(SignCourse::SIGN_NONE);
}


// Pictures the animation has run at the moment that is drawn, between two ticks.
double Own_Course(AnimClass const & anim)
{
	FrameSmooth::FadePhase const phase = FrameSmooth::Fade_Phase(anim.Fetch_Rate(), anim.Fetch_Timer(), RenderInterp::Behind(), anim.Is_Disabled());
	int const stage = anim.Fetch_Stage() - phase.Back;
	return((stage < 0) ? 0.0 : double(stage) + double(phase.Share));
}


double Course(Seen const & seen)
{
	return(seen.From + (RenderInterp::Seen_Seconds() - seen.Since) * SignCourse::PACE);
}


float Shadow_Dark(void)
{
	static int look_frame = -1;
	static float dark = 0.5f;
	if (look_frame != Frame) {
		look_frame = Frame;
		DaylightLookType look;
		IonStormClass::Render_Daylight_Look(look);
		dark = std::clamp(look.ShadowDark, 0.05f, 0.8f);
	}
	return(dark);
}


// run: pictures since the sign began. A picture of 1999 is what is seen in the middle of its time.
bool Show(Seen const & seen, double run, Point2D const & point, Rect const & clip)
{
	SignCourse::SignInfo const & info = SignCourse::SIGNS[seen.Type];
	SignCourse::SignLayer layers[SignCourse::MAX_LAYERS];
	int const count = SignCourse::Layers(seen.Type, float(run) - 0.5f, layers);
	if (GpuMesh_Remaining_Room() < count) {
		return(false);
	}

	Coord ground = seen.Place;
	ground.Z = Map.Get_Height_GL(ground);
	Cell const cell = seen.Place.As_Cell();
	if (Map.Is_Valid(cell) && Map[cell].IsUnderBridge && seen.Place.Z >= ground.Z + BRIDGE_LEPTON_HEIGHT) {
		ground.Z += BRIDGE_LEPTON_HEIGHT;
	}
	Point2D shadow;
	TacticalMap->Coord_To_Pixel(ground, shadow);

	float light[3];
	std::fill(light, light + 3, std::clamp(float(Map.Is_Valid(cell) ? Map[cell].Display_Object_Brightness() : NORMAL_LIGHT) / 1000.0f, 0.0f, 2.0f));
	if (LightConvertClass const * const drawer = dynamic_cast<LightConvertClass const *>(NormalDrawer)) {
		bool const ion = drawer->UseIonLighting;
		light[0] *= float(ion ? drawer->IonRedTint : drawer->NormalRedTint) / 1000.0f;
		light[1] *= float(ion ? drawer->IonGreenTint : drawer->NormalGreenTint) / 1000.0f;
		light[2] *= float(ion ? drawer->IonBlueTint : drawer->NormalBlueTint) / 1000.0f;
	}

	for (int i = 0; i < count; ++i) {
		SignCourse::SignLayer const & layer = layers[i];
		GpuMeshInstance inst;
		std::strncpy(inst.Name, info.Model, sizeof(inst.Name) - 1);
		inst.Parts = layer.Parts;
		inst.PartCount = SignCourse::MAX_PARTS;
		inst.PartsLeftOut = layer.LeftOut & ((1u << info.Parts) - 1u);
		inst.DrawX = float(point.X);
		inst.DrawY = float(point.Y);
		Set_Mesh_Clip(inst, clip);
		inst.ZAdjust = seen.Depth;
		inst.SteppedDepthKey = float(0x8000 - point.Y + inst.ZAdjust);
		inst.Flies = true;
		inst.FixtureScale = layer.Glow;
		inst.LodDither = (layer.Shown < 1.0f) ? layer.Shown : 0.0f;
		std::copy(layer.Floor, layer.Floor + 4, inst.Floor);
		inst.CastShadow = layer.Shadow > 0.0f;
		inst.ShadowPartsLeftOut = ~0u;	// On the ground only, not on the machine under the sign.
		inst.GroundShadow = inst.CastShadow;
		inst.ShadowX = float(shadow.X);
		inst.ShadowY = float(shadow.Y);
		inst.ShadowZAdjust = -4 - Tactical::Z_Lepton_To_Pixel(ground.Z);
		inst.ShadowLift = float(shadow.Y - point.Y) / GpuMeshPose::SIN_60;
		inst.ShadowDark = Shadow_Dark() * SHADOW * layer.Shadow;
		std::copy(light, light + 3, inst.Light);
		for (int k = 0; k < 16; ++k) {
			std::fill(inst.HouseRamp[k], inst.HouseRamp[k] + 3, float(k) / 15.0f);
		}
		if (!GpuMesh_Add_Instance(inst) && i == 0) {
			return(false);
		}
	}
	return(true);
}

} // namespace


void Sign3D::Preload_Scenario(void)
{
	if (!GpuMesh_Available()) return;
	for (SignCourse::SignInfo const & info : SignCourse::SIGNS) {
		GpuMesh_Has_Model(info.Model);
	}
}


void Sign3D::Clear(void)
{
	_Seen.clear();
}


bool Sign3D::Draw(AnimClass const & anim, Point2D const & point, Rect const & clip, int nearer)
{
	SignCourse::SignType const type = Type_Of(anim);
	if (type == SignCourse::SIGN_NONE || !Enabled() || GpuSprite_Ghost_Open() || anim.Is_Invisible()
		|| anim.Class->DetailLevel > Options.DetailLevel || (anim.IsFogged && anim.Class->IsShouldFogRemove)
		|| !GpuMesh_Has_Model(SignCourse::SIGNS[type].Model)) {
		return(false);
	}

	double const own = Own_Course(anim);
	auto found = std::find_if(_Seen.begin(), _Seen.end(), [&](Seen const & seen) { return(seen.ID == anim.ID); });
	if (found == _Seen.end() || found->Type != type || own + 1.0 < found->Own) {
		if (found == _Seen.end()) {
			found = _Seen.insert(_Seen.end(), Seen());
		}
		found->ID = anim.ID;
		found->Type = type;
		found->From = own;
		found->Since = RenderInterp::Seen_Seconds();
	}
	found->Own = own;
	found->Place = anim.Render_Coord();
	found->Raise = -anim.Class->YDrawOffset;
	found->Depth = anim.ZAdjust + anim.Class->YDrawOffset - Tactical::Z_Lepton_To_Pixel(anim.Height) - 2 - nearer - FORWARD;
	found->IsDrawn = Show(*found, std::min(own, Course(*found)), Point2D(point.X, point.Y - found->Raise), clip);
	return(found->IsDrawn);
}


void Sign3D::Draw_Rest(void)
{
	for (size_t i = 0; i < _Seen.size();) {
		Seen & seen = _Seen[i];
		bool const drawn = seen.IsDrawn;
		seen.IsDrawn = false;
		bool lives = drawn;
		for (int k = 0; k < Anims.Count() && !lives; ++k) {
			lives = Anims[k] != NULL && Anims[k]->ID == seen.ID;
		}
		double const run = Course(seen);
		if (!lives && run >= double(SignCourse::SIGNS[seen.Type].Pictures)) {
			_Seen.erase(_Seen.begin() + std::ptrdiff_t(i));
			continue;
		}
		++i;
		// One that lives and was not drawn is out of sight.
		if (lives || !Enabled() || TacticalMap == NULL || GpuSprite_Ghost_Open()) {
			continue;
		}
		Cell const cell = seen.Place.As_Cell();
		Point2D point;
		if (!Map.Is_Valid(cell) || !Map[cell].IsMapped || (Scen != NULL && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(seen.Place))
			|| !TacticalMap->Coord_To_Pixel(seen.Place, point)) {
			continue;
		}
		Show(seen, run, Point2D(point.X, point.Y - seen.Raise), TacticalRect);
	}
}
