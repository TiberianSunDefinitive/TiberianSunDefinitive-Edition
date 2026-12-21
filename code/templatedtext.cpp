/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "templatedtext.h"

#include "_rules.h"
#include "_surface.h"
#include "dialog.h"
#include "globals.h"
#include "house.h"
#include "scenario.h"
#include "scheme.h"
#include "surface.h"

#include <optional>
#include <string>

namespace {

TemplatedText::BannerState State;

std::optional<int> Resolve_Global(std::string_view name)
{
	if (Scen == NULL || name.empty()) {
		return(std::nullopt);
	}
	std::string const key(name);
	int const idx = Scen->Global_From_Name(key.c_str());
	int value = 0;
	if (idx >= 0 && Scen->Fetch_Global_Number(idx, value)) {
		return(value);
	}
	return(std::nullopt);
}

std::optional<int> Resolve_Local(std::string_view name)
{
	if (Scen == NULL || name.empty()) {
		return(std::nullopt);
	}
	std::string const key(name);
	int const idx = Scen->Local_From_Name(key.c_str());
	int value = 0;
	if (idx >= 0 && Scen->Fetch_Local_Number(idx, value)) {
		return(value);
	}
	return(std::nullopt);
}

int Sanitize_Color(int color_scheme)
{
	if (color_scheme >= 0 && color_scheme < ColorSchemes.Count()) {
		return(color_scheme);
	}
	if (PlayerPtr != NULL && PlayerPtr->Scheme >= 0 && PlayerPtr->Scheme < ColorSchemes.Count()) {
		return(PlayerPtr->Scheme);
	}
	return(0);
}

}

void TemplatedText::Enable(std::string const & raw_template, int color_scheme)
{
	State.Enable(raw_template, Sanitize_Color(color_scheme));
}

void TemplatedText::Disable(void)
{
	State.Disable();
}

void TemplatedText::Clear(void)
{
	State.Clear();
}

void TemplatedText::Mark_Variables_Dirty(void)
{
	State.Mark_Dirty();
}

std::string TemplatedText::Format_One_Shot(std::string_view raw_template)
{
	return(Truncate_UTF8(Substitute(raw_template, Resolve_Global, Resolve_Local)));
}

void TemplatedText::Draw(void)
{
	if (!State.Is_Active() || CompositeSurface == NULL) {
		return;
	}
	std::string const & line = State.Rendered_Text(Resolve_Global, Resolve_Local);
	if (line.empty()) {
		return;
	}
	int const scheme_index = Sanitize_Color(State.Color());
	ColorScheme * scheme = (scheme_index >= 0 && scheme_index < ColorSchemes.Count()) ? ColorSchemes[scheme_index] : NULL;
	if (scheme == NULL) {
		return;
	}
	TextPrintType const style = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);
	Simple_Text_Print(line.c_str(), *CompositeSurface, CompositeSurface->Get_Rect(), Point2D(8, 8), scheme, TBLACK, style, PURPLE);
}
