/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "wildlight.h"
#include "_rules.h"
#include "accessoptions.h"
#include "ccini.h"
#include "gpusprite.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "renderinterp.h"
#include "rules.h"
#include "unit.h"
#include "unittype.h"
#include "wildglow.h"

#include <algorithm>
#include <string>
#include <unordered_map>


namespace {

struct ArtLook
{
	float Rgb[3] = { 0.0f, 0.0f, 0.0f };
	float Power = 0.1f;
	float Reach = 1.5f;
	bool IsStorm = false;
};

// Read when first asked for and kept out of the type classes, so that a save does not carry them.
std::unordered_map<std::string, ArtLook> _Looks;
unsigned _LooksGeneration = 0;


ArtLook const & Look_Of(TechnoTypeClass const & type)
{
	if (_LooksGeneration != RulesClass::Art_Generation()) {
		_LooksGeneration = RulesClass::Art_Generation();
		_Looks.clear();
	}
	char const * const section = type.Graphic_Name();
	auto const found = _Looks.find(section);
	if (found != _Looks.end()) {
		return(found->second);
	}
	ArtLook look;
	RGBClass const rgb = ArtINI.Get_RGBClass(section, "WildGlow", RGBClass(0, 0, 0));
	look.Rgb[0] = float(rgb.Get_Red()) / 255.0f;
	look.Rgb[1] = float(rgb.Get_Green()) / 255.0f;
	look.Rgb[2] = float(rgb.Get_Blue()) / 255.0f;
	look.Power = std::clamp(float(ArtINI.Get_Float(section, "WildGlowPower", look.Power)), 0.0f, 1.0f);
	look.Reach = std::clamp(float(ArtINI.Get_Float(section, "WildGlowReach", look.Reach)), 0.5f, 8.0f);
	look.IsStorm = ArtINI.Get_Bool(section, "WildGlowStorm", look.IsStorm);
	return(_Looks.emplace(section, look).first->second);
}


float Factor_Of(TechnoClass const & techno)
{
	WildRules::Traits const & traits = techno.TClass->WildTraits;
	bool const calm = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
	if (traits.Behavior == WildRules::BEHAVIOR_DRIFT) {
		return(WildGlow::Storm_Flicker(RenderInterp::Game_Seconds(), std::uint32_t(techno.Fetch_ID()), calm));
	}
	if (traits.Behavior == WildRules::BEHAVIOR_ROD && techno.RTTI == RTTI_UNIT) {
		UnitClass const & unit = static_cast<UnitClass const &>(techno);
		return(WildGlow::Rod_Factor(unit.WildStrikes, traits.RodStrikes, unit.FiringSyncDelay, unit.Class->FiringFrames, calm));
	}
	return(1.0f);
}

}


bool WildLight::Is_Original(TechnoClass const & techno)
{
	if (techno.RTTI == RTTI_UNIT) {
		UnitTypeClass const * const type = static_cast<UnitClass const &>(techno).Class;
		return(type != NULL && (type->IsJellyfish || type->IsSmallVisceroid || type->IsLargeVisceroid));
	}
	if (techno.RTTI == RTTI_INFANTRY) {
		InfantryTypeClass const * const type = static_cast<InfantryClass const &>(techno).Class;
		return(type != NULL && type->IsDoggie);
	}
	return(false);
}


bool WildLight::Glow_Of(TechnoClass const & techno, Glow & glow)
{
	if (techno.TClass == NULL) {
		return(false);
	}
	float const night = float(IonStormClass::Render_Night_Level()) / 1024.0f;
	if (techno.TClass->HabitatTerms.IsLocked) {
		ArtLook const & look = Look_Of(*techno.TClass);
		std::copy(std::begin(look.Rgb), std::end(look.Rgb), glow.Rgb);
		glow.Power = look.Power;
		glow.Reach = look.Reach;
		glow.Darkness = WildGlow::Darkness(night, IonStormClass::Render_Ion_Storm(), look.IsStorm);
		glow.Factor = Factor_Of(techno);
		return(true);
	}
	if (!Is_Original(techno)) {
		return(false);
	}
	// Their light on the ground is drawn elsewhere (shaderfx.cpp).
	static constexpr float GREEN[3] = { 0.32f, 1.0f, 0.48f };
	static constexpr float GOO[3] = { 0.38f, 0.55f, 0.16f };
	bool const is_goo = techno.RTTI == RTTI_UNIT && !static_cast<UnitClass const &>(techno).Class->IsJellyfish;
	std::copy(std::begin(is_goo ? GOO : GREEN), std::end(is_goo ? GOO : GREEN), glow.Rgb);
	glow.Power = 0.0f;
	glow.Reach = 0.0f;
	glow.Darkness = WildGlow::Darkness(night, 0.0f, false);
	glow.Factor = 1.0f;
	return(true);
}


void WildLight::Begin_Body(TechnoClass const & techno)
{
	Glow glow;
	if (!GpuSprite_Active || !Glow_Of(techno, glow)) {
		return;
	}
	float lift[3];
	for (int c = 0; c < 3; c++) {
		lift[c] = glow.Rgb[c] * glow.Darkness * WildGlow::LIFT;
	}
	GpuSprite_Set_Glow(lift, glow.Factor, glow.Darkness);
}


void WildLight::End_Body(void)
{
	GpuSprite_Set_Glow(nullptr, 0.0f, 0.0f);
}
