/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The pictures beside the rows of Options: which file of Shell\Preview shows a setting at its value, and how
// it is fitted to its pane. The rules stand alone so that they can be tested without the game.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

struct HoloDrawType;
class ShellCanvasClass;

namespace OptionPreview {

enum class Page {None, Display, World, Animation, Interface};

enum class Subject {
	None,
	Screen,
	AntiAlias,
	Anisotropy,
	Supersampling,
	Sharpening,
	SoftEdge,
	Detail,
	Reflections,
	MovingWater,
	EdgeScenery,
	NightLights,
	Flares,
	LowPower,
	SoftSlopes,
	GroundVariation,
	Grass,
	Crowds,
	SmoothAnimation,
	SmoothTurning,
	IdleAnimation,
	Garrison,
	ZoomDetail,
	DamageDetail,
	Collapse,
	Wrecks,
	Ragdolls,
	Sparks
};

enum class Look {
	Cover,		// fills the pane, centred
	Top,		// fills the pane from the picture's upper edge
	Loupe,		// exact game pixels, each repeated a whole number of times
	Screen		// the pane is a small screen that shows the game through the chosen scale filter
};

enum class Filter {Nearest, Linear, PixelArt};

struct PictureType {
	Subject Of;
	Page On;
	char const * Name;
	int Last;			// the setting's highest value
	Look Shown;
};

inline constexpr PictureType Pictures[] = {
	{Subject::Screen,			Page::Display,		"display",	0,		Look::Screen},
	{Subject::AntiAlias,		Page::Display,		"aa",		2,		Look::Loupe},
	{Subject::Anisotropy,		Page::Display,		"aniso",	3,		Look::Loupe},
	{Subject::Supersampling,	Page::Display,		"ssaa",		2,		Look::Loupe},
	{Subject::Sharpening,		Page::Display,		"sharp",	100,	Look::Loupe},
	{Subject::SoftEdge,			Page::Display,		"shroud",	40,		Look::Cover},
	{Subject::Detail,			Page::World,		"detail",	2,		Look::Cover},
	{Subject::Reflections,		Page::World,		"reflect",	1,		Look::Cover},
	{Subject::MovingWater,		Page::World,		"waves",	1,		Look::Cover},
	{Subject::EdgeScenery,		Page::World,		"edge",		1,		Look::Cover},
	{Subject::NightLights,		Page::World,		"lamps",	1,		Look::Cover},
	{Subject::Flares,			Page::World,		"flares",	1,		Look::Cover},
	{Subject::LowPower,			Page::World,		"lowpower",	1,		Look::Cover},
	{Subject::SoftSlopes,		Page::World,		"slopes",	1,		Look::Cover},
	{Subject::GroundVariation,	Page::World,		"ground",	1,		Look::Cover},
	{Subject::Grass,			Page::World,		"grass",	1,		Look::Cover},
	{Subject::Crowds,			Page::World,		"crowds",	3,		Look::Cover},
	{Subject::SmoothAnimation,	Page::Animation,	"smooth",	1,		Look::Cover},
	{Subject::SmoothTurning,	Page::Animation,	"turning",	1,		Look::Cover},
	{Subject::IdleAnimation,	Page::Animation,	"idle",		2,		Look::Cover},
	{Subject::Garrison,			Page::Animation,	"garrison",	1,		Look::Cover},
	{Subject::ZoomDetail,		Page::Animation,	"zoomdet",	1,		Look::Cover},
	{Subject::DamageDetail,		Page::Animation,	"damage",	1,		Look::Cover},
	{Subject::Collapse,			Page::Animation,	"collapse",	2,		Look::Cover},
	{Subject::Wrecks,			Page::Animation,	"wreck",	1,		Look::Cover},
	{Subject::Ragdolls,			Page::Animation,	"ragdoll",	1,		Look::Cover},
	{Subject::Sparks,			Page::Animation,	"sparks",	2,		Look::Cover}
};

inline PictureType const * Find(Subject subject)
{
	for (PictureType const & picture : Pictures) {
		if (picture.Of == subject) return(&picture);
	}
	return(nullptr);
}

// The picture a page opens with, before one of its settings was touched.
inline Subject Default_Subject(Page page)
{
	switch (page) {
		case Page::Display:		return(Subject::Screen);
		case Page::World:		return(Subject::Reflections);
		case Page::Animation:	return(Subject::Collapse);
		default:				return(Subject::None);
	}
}

int const SHARPEN_STEP = 10;
int const SOFT_EDGE_STEP = 5;		// in tenths of a cell

/// <summary>
/// The file of a subject at a value, without its extension: the value is the option's own number, for the soft
/// edge the width times ten, for the collapse below zero when it is switched off. Empty when there is none.
/// </summary>
inline std::string Stem(Subject subject, int value)
{
	PictureType const * const picture = Find(subject);
	if (picture == nullptr) return(std::string());
	if (subject == Subject::Screen) return(picture->Name);
	if (subject == Subject::Collapse && value < 0) return("collapse_off");
	value = std::clamp(value, 0, picture->Last);
	char const * format = "%s_%d";
	if (subject == Subject::Sharpening) {
		value = (value + SHARPEN_STEP / 2) / SHARPEN_STEP * SHARPEN_STEP;
		format = "%s_%02d";
	} else if (subject == Subject::SoftEdge) {
		value = std::max((value + SOFT_EDGE_STEP / 2) / SOFT_EDGE_STEP * SOFT_EDGE_STEP, SOFT_EDGE_STEP);
		format = "%s_%02d";
	}
	char name[32];
	snprintf(name, sizeof(name), format, picture->Name, value);
	return(name);
}

// look is Options.UnitIndicatorStyle, which only the HD indicators have; Classic has no letter of its own.
inline std::string Units_Stem(int bars, bool indicators, bool hidden, bool lines, int look = 0)
{
	char name[32];
	int const count = snprintf(name, sizeof(name), "units_%d%d%d%d", std::clamp(bars, 0, 3), (int)indicators, (int)hidden, (int)lines);
	if (indicators && look > 0) snprintf(name + count, sizeof(name) - count, "_%d", std::min(look, 3));
	return(name);
}

inline std::string Side_Stem(bool captions, bool house)
{
	char name[32];
	snprintf(name, sizeof(name), "side_%d%d", (int)captions, (int)house);
	return(name);
}


struct BoxType {
	double X = 0.0;
	double Y = 0.0;
	double W = 0.0;
	double H = 0.0;
};

BoxType const TALL_PANE = {2252.0, 340.0, 1428.0, 1394.0};
BoxType const LOW_PANE = {2252.0, 874.0, 1428.0, 1026.0};
BoxType const INTERFACE_PANE = {2252.0, 1074.0, 1428.0, 826.0};
double const UNITS_W = 988.0;		// The field's share of the Interface pane, the sidebar has the rest.

inline int Parts(Page page)
{
	return(page == Page::None ? 0 : page == Page::Interface ? 2 : 1);
}

// The pane in design units, part -1 the whole of it.
inline BoxType Pane(Page page, int part = -1)
{
	if (page == Page::None) return(BoxType());
	BoxType box = page == Page::World || page == Page::Animation ? TALL_PANE : page == Page::Interface ? INTERFACE_PANE : LOW_PANE;
	if (page == Page::Interface && part == 0) box.W = UNITS_W;
	if (page == Page::Interface && part == 1) {
		box.X += UNITS_W;
		box.W -= UNITS_W;
	}
	return(box);
}

/// <summary>
/// The part of a picture of sw by sh pixels that fills dw by dh, centred or, with top, from its upper edge. One that is only a few pixels larger is
/// cut and not resampled, so it stays sharp.
/// </summary>
inline BoxType Cover(int sw, int sh, int dw, int dh, bool top = false)
{
	if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return(BoxType());
	if (sw >= dw && sh >= dh && (sw - dw) * 32 <= sw && (sh - dh) * 32 <= sh) {
		return(BoxType{(double)((sw - dw) / 2), top ? 0.0 : (double)((sh - dh) / 2), (double)dw, (double)dh});
	}
	double const scale = std::max((double)dw / sw, (double)dh / sh);
	double const w = std::min(dw / scale, (double)sw);
	double const h = std::min(dh / scale, (double)sh);
	return(BoxType{(sw - w) * 0.5, top ? 0.0 : (sh - h) * 0.5, w, h});
}

// How often each pixel of a loupe picture is repeated so that it fills the pane.
inline int Loupe_Factor(int sw, int sh, int dw, int dh)
{
	if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return(1);
	return(std::max({1, (dw + sw - 1) / sw, (dh + sh - 1) / sh}));
}

double const SCREEN_SCALE = 2.5;

// The game picture on the pane's small screen: where it lands, its scale and the first pixel shown.
struct ScreenType {
	double Scale = 1.0;
	int X = 0;
	int Y = 0;
	int W = 0;
	int H = 0;
	int SourceX = 0;
	int SourceY = 0;
};

inline ScreenType Fit_Screen(int sw, int sh, int dw, int dh, bool whole)
{
	ScreenType fit;
	if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return(fit);
	double scale = SCREEN_SCALE;
	while (sw * scale < dw || sh * scale < dh) scale += 1.0;
	int const gamew = std::min((int)std::lround(dw / scale), sw);
	int const gameh = std::min((int)std::lround(dh / scale), sh);
	fit.SourceX = (sw - gamew) / 2;
	fit.SourceY = (sh - gameh) / 2;
	if (whole) {
		int const factor = (int)scale;
		fit.Scale = factor;
		fit.W = gamew * factor;
		fit.H = gameh * factor;
		fit.X = (dw - fit.W) / 2;
		fit.Y = (dh - fit.H) / 2;
	} else {
		fit.Scale = scale;
		fit.W = dw;
		fit.H = dh;
	}
	return(fit);
}

// Two neighbouring pixels of the game picture and the share of the second.
struct TapType {
	int A = 0;
	int B = 0;
	double Share = 0.0;
};

/// <summary>
/// What the presenter's scale filter reads at position (in game pixels, a pixel's centre at its half) for a picture
/// enlarged by scale. The caller keeps the pixels inside the picture.
/// </summary>
inline TapType Tap(double position, double scale, Filter filter)
{
	bool const whole = scale == std::floor(scale);
	if (filter == Filter::Nearest || (filter == Filter::PixelArt && whole)) {
		int const at = (int)std::floor(position);
		return(TapType{at, at, 0.0});
	}
	if (filter == Filter::PixelArt) {
		double const shifted = position + 0.5;
		double const base = std::floor(shifted);
		return(TapType{(int)base - 1, (int)base, std::clamp((shifted - base - 0.5) * scale + 0.5, 0.0, 1.0)});
	}
	// Linear repeats each pixel a whole number of times first and is smooth only between the copies.
	double const copies = std::max(2.0, std::ceil(scale));
	double const at = position * copies - 0.5;
	double const first = std::floor(at);
	return(TapType{(int)std::floor(first / copies), (int)std::floor((first + 1.0) / copies), at - first});
}


struct PartType {
	std::string Name;		// the picture wanted (Stem)
	std::string Standby;	// what stands in while nothing is shown and that file is missing
	Look Shown = Look::Cover;
	Look StandbyShown = Look::Cover;
};

struct RequestType {
	Page On = Page::None;
	PartType Part[2];
	Filter Scaling = Filter::Linear;
	bool Whole = false;
};

}


// Draws an options page's preview pane and plays the films that belong to its pictures.
class OptionPreviewClass
{
	public:
		enum RouteType {
			ROUTE_NONE,			// no film now, the picture alone
			ROUTE_GPU,			// a layer of the holotable (Film_Draw)
			ROUTE_PIXELS		// drawn into the page (Film_Pixels)
		};
		enum ChangeType {
			CHANGE_NONE,
			CHANGE_FRAME,		// only the film moved on
			CHANGE_PICTURE		// the page has to be drawn again
		};

		OptionPreviewClass(void);
		~OptionPreviewClass(void);
		OptionPreviewClass(OptionPreviewClass const &) = delete;
		OptionPreviewClass & operator = (OptionPreviewClass const &) = delete;

		// Draws the pane into the page being drawn. False, and nothing drawn, when the page's own first
		// picture is not there.
		bool Draw(ShellCanvasClass & canvas, OptionPreview::RequestType const & request);

		// Takes what the loader and the player have ready. pace is the least time between two frames, in ms.
		ChangeType Pump(RouteType route, unsigned pace);

		// The film's frame over the pane, in ROUTE_GPU: first the ground, then the picture. False: none to show.
		bool Film_Draw(HoloDrawType & ground, HoloDrawType & picture) const;

		// The film's newest frame in device pixels, in ROUTE_PIXELS, and where it stands. Null: none to show.
		uint32_t const * Film_Pixels(int & x, int & y, int & width, int & height) const;

		// The page is no longer shown.
		void Leave(void);

		// Test only: everything wanted is on show; film also asks for a frame of the picture's film.
		bool Settled(bool film) const;
		// Test only: how many frames of films have been shown.
		unsigned Film_Frames(void) const;
		// Test only: holds the film's clock while a capture is written.
		void Hold(bool hold);

	private:
		struct StateType;
		std::unique_ptr<StateType> State;
};
