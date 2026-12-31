/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "signpicture.h"

#include "_rules.h"
#include "accessoptions.h"
#include "anim.h"
#include "animstyle.h"
#include "animtype.h"
#include "building.h"
#include "cell.h"
#include "coord.h"
#include "ion.h"
#include "renderinterp.h"
#include "shapeset.h"
#include "spritefx.h"
#include "structlights.h"
#include "tactical.h"
#include "weatherforecast.h"
#include "weatherword.h"

#include <algorithm>
#include <cstdint>

namespace
{
	bool Powered(AnimClass const & anim, BuildingClass const * owner)
	{
		return(!anim.Is_Disabled() && (owner == NULL || (owner->StunDuration <= 0 && !owner->Lights_Dark() && !Gpu_Building_Is_Quarantined(owner))));
	}
}


bool SignPicture::Is_Panel(AnimTypeClass const & type)
{
	return(!type.IsWeatherForecast && (type.IsNeonFlicker || type.IsScreenNoise || Structure_Anim_Is_Board(type.IniName)));
}


HdPictures::Shown SignPicture::Shown_Now(AnimClass const & anim, BuildingClass const * owner, SignInterference::Playback & play)
{
	HdPictures::Shown shown;
	play = SignInterference::Playback{};
	if (anim.Class == NULL || owner == NULL) {
		return(shown);
	}
	AnimTypeClass const & type = *anim.Class;
	ShapeSet const * const own = static_cast<ShapeSet const *>(anim.Get_Image_Data());
	SignInterference::LoopBounds const raw = SignInterference::Raw_Loop_Bounds(type.Start, type.Stages, type.LoopStart, type.LoopEnd);
	shown.Shape = own;
	shown.Frame = type.Start + anim.Fetch_Stage();
	shown.First = raw.First;
	shown.Last = raw.Last;
	if (shown.Shape == NULL) {
		return(shown);
	}
	HdPictures::Replace(type, owner->ID, !anim.Is_Disabled(), shown);
	int const usable = AnimStyle::Usable_Frame_Count(shown.Shape->Get_Count(), type.IsShadow);
	SignInterference::LoopBounds const loop = SignInterference::Clamp_Loop_Bounds(shown.First, shown.Last, usable);
	shown.First = loop.First;
	shown.Last = loop.Last;
	if (type.IsWeatherForecast && shown.Shape == own) {
		WeatherWord::Readout sky;
		if (IonStormClass::Weather_Readout(sky, true) && sky.Now != WeatherWord::WORD_NONE) {
			shown.Frame = WeatherForecast::Select_Frame(sky, anim.Fetch_Stage(), usable);
		}
	} else if ((type.IsNeonFlicker || type.IsScreenNoise) && !type.IsWeatherForecast) {
		Coord const at = anim.Render_Coord();
		uint32_t const hash = SignInterference::Instance_Hash(owner->ID, static_cast<int>(type.HeapID), at.X, at.Y, at.Z);
		play = SignInterference::Evaluate_Playback(type.IsNeonFlicker, type.IsScreenNoise, Powered(anim, owner), loop.First, loop.Last,
			RenderInterp::Game_Seconds(), hash, AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
		if (play.Active) {
			shown.Frame = play.Frame;
		}
	}
	return(shown);
}


bool SignPicture::Unrest(AnimClass const & anim, BuildingClass const * owner, float & mode, float & packed, float & seed)
{
	if (!SpriteFx_Active() || anim.Class == NULL || (!anim.Class->IsScreenNoise && !anim.Class->IsNeonFlicker)) {
		return(false);
	}
	if (SpriteFx_Sign_Interference(anim, owner, mode, packed, seed)) {
		return(true);
	}
	SignInterference::Inputs calm;
	calm.NightLevel = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	calm.Powered = Powered(anim, owner);
	SignInterference::State const st = SignInterference::Evaluate(calm);
	if (!SignInterference::Should_Tag(st)) {
		return(false);
	}
	Coord const where = (owner != NULL) ? owner->Center_Coord() : anim.Center_Coord();
	Cell const cell = where.As_Cell();
	mode = static_cast<float>(anim.Class->IsScreenNoise ? SignInterference::MODE_SCREEN_NOISE : SignInterference::MODE_NEON_FLICKER);
	packed = SignInterference::Pack_Param(st, AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	seed = SignInterference::Seed01(cell.X, cell.Y, (owner != NULL) ? owner->ID : static_cast<int>(anim.Class->HeapID));
	return(true);
}
