/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 campaign mission selection. The campaign's progression is still the map selection
// control file's (MAPSEL.INI, MAPSEL01.INI for Firestorm, read through MapChoice): which
// stage follows which, and the branches. Only the presentation is new: an Earth map, drawn
// from Shell\EARTHMAP.PNG, with every mission placed where the story puts it.

#include "always.h"

#include "shellmapsel.h"

#include "_mixfile.h"
#include "_pk.h"
#include "_surface.h"
#include "accessoptions.h"
#include "addon.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "discordrpc.h"
#include "announceduckgame.h"
#include "campaignsteps.h"
#include "dsaudio.h"
#include "equalearth.h"
#include "fsmapsel.h"
#include "globals.h"
#include "goptions.h"
#include "holotext.h"
#include "houstype.h"
#include "ini.h"
#include "mixfile.h"
#include "opsmapdress.h"
#include "_keyboar.h"
#include "conquer.h"
#include "keyboard.h"
#include "mainopt.h"
#include "mapgen.h"
#include "modemaps.h"
#include "mschoice.h"
#include "preview.h"
#include "profile.h"
#include "rawfile.h"
#include "scenario.h"
#include "screencaplogic.h"
#include "shelldraw.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "surface.h"
#include "theme.h"
#include "themeplan.h"
#include "vox.h"
#include "worlddom.h"
#include "xsurface.h"
#include "bgfxbackend.h"
#include "holocampaignmap.h"
#include "holodome.h"
#include "holotour.h"
#include "msgloop.h"
#include "opents_build.h"
#include "options.h"
#include "shellholo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Gdiplus {
	using std::min;
	using std::max;
}

#include <objidl.h>
#include <gdiplus.h>
#include <deque>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

ThemeType Fetch_Main_Menu_Theme(void);

namespace {

double const PI = 3.14159265358979323846;
double const DEG = PI / 180.0;

#define SHELL_DEGREE "\xC2\xB0"

/*
**	Where every campaign mission takes place, by map name. The story mostly says only a
**	region; where it does not say at all, a point in the right region is chosen and the entry
**	is marked approximate (Approx = true, shown on screen with a "~").
**
**	Sources: the mission briefings (MISSION.INI, MISSION1.INI, MAPSEL01.INI), the Command &
**	Conquer wiki (cnc.fandom.com) mission pages, and the locations Jobbo_Fett read off the
**	original map-selection globe for the Let's Play Archive (lparchive.org).
**
**	A [Locations] section in Shell\MISSIONMAP.INI overrides or adds entries:
**		GDI5A=25.54,-103.41,Torreon, Mexico
*/
struct MissionPlaceType
{
	char const * Map;
	double Lat;
	double Lon;
	char const * Place;
	bool Approx;
};

MissionPlaceType const _Places[] = {
	// Tiberian Sun, GDI: the American Southwest and Mexico, then Europe, then Cairo.
	{"GDI1A",   33.45, -112.07, "Phoenix, Arizona", true},		// Only "Southwest Sector 9"; placed by the base's name.
	{"GDI2A",   32.72, -109.10, "Duncan, Arizona", false},
	{"GDI3A",   33.40, -102.55, "Lubbock, Texas", false},		// Crash site, Texas-New Mexico border.
	{"GDI3B",   31.69, -106.42, "El Paso / Ciudad Juarez", false},
	{"GDI4A",   33.30, -102.35, "Lubbock, Texas", false},		// The same crash site, defended.
	{"GDI5A",   25.54, -103.41, "Torreon, Mexico", false},		// Sensor net core near Torreon.
	{"GDI5B",   22.25,  -97.86, "Tampico, Mexico", false},
	{"GDI5C",   22.42,  -97.98, "Tampico, Mexico", false},
	{"GDI6A",   18.09,  -96.12, "Tuxtepec, Oaxaca", false},
	{"GDI6B",   16.32,  -86.53, "Bay Islands, Honduras", true},	// Wiki: Caribbean island; the globe hints at the Gulf of Fonseca.
	{"GDI7A",   70.66,   23.68, "Hammerfest, Norway", false},
	{"GDI8A",   60.67,   17.14, "Gavle, Sweden", false},
	{"GDI9A",   52.41,   16.93, "Poznan, Poland", true},		// Poland; the city is a best guess.
	{"GDI9B",   56.35,    9.40, "Viborg, Denmark", false},
	{"GDI9C",   54.05,   14.90, "West Pomerania, Poland", true},	// The original reticle sits off this coast.
	{"GDI9D",   53.55,    9.99, "Hamburg, Germany", false},
	{"GDI10A",  43.51,   16.44, "Split, Croatia", false},
	{"GDI10B",  46.07,   18.23, "Pecs, Hungary", true},		// The Hungarian variant; city chosen.
	{"GDI11A",  38.42,   27.14, "Izmir, Turkey", true},			// Turkey; the city is a best guess.
	{"GDI12A",  30.04,   31.24, "Cairo, Egypt", false},

	// Tiberian Sun, Nod: Libya and Egypt, the Balkans, the American Southwest, Scandinavia.
	{"NOD1A",   31.21,   16.59, "Sirte, Libya", false},
	{"NOD2A",   32.16,   22.27, "Mechili, Libya", false},
	{"NOD3A",   29.98,   31.13, "Cairo, Egypt", false},
	{"NOD3B",   28.35,   28.90, "Western Desert, Egypt", false},
	{"NOD4A",   43.85,   18.10, "Sarajevo, Bosnia", false},
	{"NOD4B",   40.27,   22.50, "Katerini, Greece", false},
	{"NOD5A",   33.35, -102.50, "Lubbock, Texas", false},		// The Tacitus crash site.
	{"NOD6A",   36.17, -115.14, "Las Vegas, Nevada", false},
	{"NOD6B",   40.23, -111.66, "Provo, Utah", false},			// NOD_M06: "the GDI medical colony near Provo".
	{"NOD6C",   32.48, -108.69, "New Detroit", false},			// NOD_M06 and the briefing; placed on the original reticle.
	{"NOD7A",   28.05,  -97.15, "Corpus Christi, Texas", false},
	{"NOD7B",   32.75,  -97.80, "Fort Worth, Texas", false},
	{"NOD8A",   66.36,   23.66, "Overtornea, Sweden", false},
	{"NOD9A",   53.14,   10.15, "Luneburg Heath, Germany", true},	// Not stated; the original reticle.
	{"NOD9B",   56.10,    8.95, "Jutland, Denmark", false},
	{"NOD10A",  52.60,    0.05, "Peterborough, England", false},
	{"NOD11A",  66.05,   17.89, "Arjeplog, Sweden", true},
	{"NOD12A",  70.62,   23.80, "Hammerfest, Norway", false},
	{"NOD12B",  67.16,   32.41, "Kandalaksha, Russia", true},

	// Firestorm, GDI.
	{"FSGDI01",  31.15,   29.85, "Northern Egypt", true},
	{"FSGDI02",  48.45,   11.75, "Colony 3", true},				// Exact match with FSNOD02.
	{"FSGDI03",  47.26,   11.40, "Colony 3", true},				// Alpine winterland for SNOW theatre.
	{"FSGDI04",  52.25,   17.50, "Poland", true},
	{"FSGDI05", -16.50,  -68.15, "La Paz, Bolivia", false},
	{"FSGDI06",  52.05,   19.45, "Poland", true},
	{"FSGDI07",  63.43,   10.40, "Trondheim, Norway", false},
	{"FSGDI08",   2.50,   25.20, "Central Africa", true},
	{"FSGDI09",   0.50,   21.50, "Central Africa", true},		// Exact match with FSNOD09.

	// Firestorm, Nod.
	{"FSNOD01",  30.04,   31.24, "Cairo, Egypt", false},
	{"FSNOD02",  48.45,   11.75, "Colony 3", true},				// Exact match with FSGDI02.
	{"FSNOD03",   4.40,   18.55, "Central Africa", true},
	{"FSNOD04",   1.50,   27.50, "Central Africa", true},
	{"FSNOD05",  43.85,   18.35, "Southeastern Europe", true},
	{"FSNOD06",  46.80,    8.23, "Central Europe", true},		// Alpine winterland for SNOW theatre.
	{"FSNOD07",  46.80,    4.40, "France", true},
	{"FSNOD08",   8.50,   39.50, "Eastern Africa", true},
	{"FSNOD09",   0.50,   21.50, "Central Africa", true},		// Exact match with FSGDI09.
};


struct SideThemeType
{
	unsigned Accent;
	char const * Side;
	char const * Title;
	char const * LogCode;
	char const * Log;
	char const * Plotting;
	char const * Ready;
	char const * Confirm;
	char const * Voice;
};

// Dressed like the briefing that follows: GDI's EVA operations map, Nod's CABAL directive.
// The third is Nod's map once CABAL has turned on the Brotherhood (Firestorm, from Nod mission 5).
// The code line under the title and the list's head are gone (menu stage 2, readings 67 and 71).
SideThemeType const _Themes[3] = {
	{SHELL_AMBER, "GDI", "OPERATIONS MAP", "LOG", "CAMPAIGN RECORD",
		"PLOTTING COURSE" SHELL_ELLIPSIS, "SELECT THE NEXT OPERATION", "PROCEED", "EVA"},
	{SHELL_RED, "NOD", "DIRECTIVE MAP", "REC", "THE PATH SO FAR",
		"CABAL IS CALCULATING" SHELL_ELLIPSIS, "CHOOSE THE PATH OF NOD", "EXECUTE", "CABAL"},
	{SHELL_RED, "NOD", "DIRECTIVE MAP", "REC", "THE PATH SO FAR",
		"PLOTTING COURSE" SHELL_ELLIPSIS, "CHOOSE THE PATH OF NOD", "EXECUTE", "BROTHERHOOD"},
};


// The theme for the map shown after the mission just won.
SideThemeType const & Theme_For(bool gdi, char const * won)
{
	bool rogue = !gdi && won != nullptr && _strnicmp(won, "FSNOD", 5) == 0 && Firestorm_Mission_Number(won) >= 4;
	return(_Themes[gdi ? 0 : (rogue ? 2 : 1)]);
}


// Where the camera's centre sits in the design space: the middle of the map area left of
// the list, and how far from it markers may be placed when a view is framed.
float const ANCHOR_X = 1410.0f;
float const ANCHOR_Y = 1020.0f;
float const FRAME_HALF_W = 1060.0f;
float const FRAME_HALF_H = 540.0f;
float const LIST_X = 2720.0f;
float const LIST_W = SHELL_MARGIN + SHELL_CONTENT_W - LIST_X;
float const MAP_TOP = 330.0f;
float const MAP_BOTTOM = 1916.0f;

// Zoom limits, in design units per degree of latitude. The map texture holds about 23 texels
// a degree, so the closest view is kept where it still looks sharp at 4K.
double const ZOOM_MAX = 3840.0 / 46.0;
double const ZOOM_MIN = 3840.0 / 320.0;
double const ZOOM_START = 3840.0 / 64.0;
// The tour's whole-tour framing alone may go wider, so every theatre fits beside the list.
double const ZOOM_HOME_MIN = 3840.0 / 480.0;


std::string Strip_Extension(char const * name)
{
	std::string text = name != nullptr ? name : "";
	size_t dot = text.find('.');
	if (dot != std::string::npos) text.resize(dot);
	for (char & ch : text) ch = (char)toupper((unsigned char)ch);
	return(text);
}


double Wrap180(double degrees)
{
	degrees = fmod(degrees + 180.0, 360.0);
	if (degrees < 0.0) degrees += 360.0;
	return(degrees - 180.0);
}


struct Vec3 {double X, Y, Z;};

Vec3 To_Vector(double lat, double lon)
{
	return {cos(lat * DEG) * cos(lon * DEG), cos(lat * DEG) * sin(lon * DEG), sin(lat * DEG)};
}


void From_Vector(Vec3 v, double & lat, double & lon)
{
	double length = sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
	if (length < 1e-9) {lat = 0.0; lon = 0.0; return;}
	lat = asin(std::clamp(v.Z / length, -1.0, 1.0)) / DEG;
	lon = atan2(v.Y, v.X) / DEG;
}


// The angle between two places, in degrees.
double Arc_Degrees(double lat0, double lon0, double lat1, double lon1)
{
	Vec3 a = To_Vector(lat0, lon0);
	Vec3 b = To_Vector(lat1, lon1);
	return(acos(std::clamp(a.X * b.X + a.Y * b.Y + a.Z * b.Z, -1.0, 1.0)) / DEG);
}


// A point along the great circle from one place to another, fraction 0 to 1.
void Slerp(double lat0, double lon0, double lat1, double lon1, double t, double & lat, double & lon)
{
	Vec3 a = To_Vector(lat0, lon0);
	Vec3 b = To_Vector(lat1, lon1);
	double dot = std::clamp(a.X * b.X + a.Y * b.Y + a.Z * b.Z, -1.0, 1.0);
	double omega = acos(dot);
	if (omega < 1e-6) {lat = lat0; lon = lon0; return;}
	double s = sin(omega);
	double wa = sin((1.0 - t) * omega) / s;
	double wb = sin(t * omega) / s;
	From_Vector({a.X * wa + b.X * wb, a.Y * wa + b.Y * wb, a.Z * wa + b.Z * wb}, lat, lon);
}


double Ease(double t)
{
	t = std::clamp(t, 0.0, 1.0);
	return(t < 0.5 ? 4.0 * t * t * t : 1.0 - pow(-2.0 * t + 2.0, 3.0) / 2.0);
}


/*
**	The Earth map, as the generator wrote it: land coverage and line ink per texel, plus a
**	half-size copy for the wide views.
*/
struct EarthLevelType
{
	int Width = 0;
	int Height = 0;
	std::vector<uint8_t> Texels;		// Two bytes a texel: land, ink.
};


bool Load_Earth(EarthLevelType & full, EarthLevelType & half)
{
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\EARTHMAP.PNG");

	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) {
		DebugString("MapSelect: Shell\\EARTHMAP.PNG is missing\n");
		return(false);
	}
	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	fseek(file, 0, SEEK_SET);
	std::vector<uint8_t> bytes((size_t)std::max(0L, size));
	bool read = size > 0 && fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
	fclose(file);
	if (!read) return(false);

	int width = 0;
	int height = 0;
	int channels = 0;
	stbi_uc * pixels = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels, 2);
	bytes.clear();
	bytes.shrink_to_fit();
	if (pixels == nullptr) {
		DebugString("MapSelect: EARTHMAP.PNG could not be read (%s)\n", stbi_failure_reason());
		return(false);
	}

	// The sampler wraps east to west with a mask, so the width must be a power of two.
	if (width < 512 || (width & (width - 1)) != 0 || height < 256) {
		stbi_image_free(pixels);
		DebugString("MapSelect: EARTHMAP.PNG must be a power of two wide\n");
		return(false);
	}

	full.Width = width;
	full.Height = height;
	full.Texels.assign(pixels, pixels + (size_t)width * height * 2);
	stbi_image_free(pixels);

	half.Width = width / 2;
	half.Height = height / 2;
	half.Texels.resize((size_t)half.Width * half.Height * 2);
	for (int y = 0; y < half.Height; y++) {
		uint8_t const * a = full.Texels.data() + (size_t)(y * 2) * width * 2;
		uint8_t const * b = a + (size_t)width * 2;
		uint8_t * out = half.Texels.data() + (size_t)y * half.Width * 2;
		for (int x = 0; x < half.Width; x++) {
			for (int c = 0; c < 2; c++) {
				out[x * 2 + c] = (uint8_t)((a[x * 4 + c] + a[x * 4 + 2 + c] + b[x * 4 + c] + b[x * 4 + 2 + c] + 2) / 4);
			}
		}
	}
	return(true);
}


/*
**	The vector Earth, Shell\EARTHVEC.BIN from make_earth_vectors.py: Natural Earth 1:10m land
**	(lakes cut out), country borders and state lines, and the offshore rings, at several levels
**	of detail. The screen fills and strokes it at the display's own resolution each time the
**	camera moves, so the closest view at 4K is as sharp as the data.
*/
struct VecItemType
{
	uint32_t First;			// Index of its first lat, lon pair in the shared points.
	uint32_t Count;
	float LatMin;
	float LatMax;
	float LonMin;
	float LonMax;
};


struct VecLayerType
{
	uint8_t Kind = 1;		// 0: filled rings, stroked as coast; 1: lines.
	uint8_t Ink = 255;
	std::vector<VecItemType> Items;
};


struct VecLodType
{
	float Tolerance = 0.0f;	// Degrees.
	std::vector<VecLayerType> Layers;
};


struct VecEarthType
{
	std::vector<VecLodType> Lods;
	std::vector<float> Points;
};


bool Load_Vec_Earth(VecEarthType & earth)
{
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\EARTHVEC.BIN");
	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) {
		DebugString("MapSelect: Shell\\EARTHVEC.BIN is missing; using the raster Earth\n");
		return(false);
	}
	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	fseek(file, 0, SEEK_SET);
	std::vector<uint8_t> bytes((size_t)std::max(0L, size));
	bool read = size > 16 && fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
	fclose(file);
	if (!read || memcmp(bytes.data(), "EVEC", 4) != 0) return(false);

	size_t at = 4;
	auto take = [&](void * out, size_t length) {
		if (at + length > bytes.size()) return(false);
		memcpy(out, bytes.data() + at, length);
		at += length;
		return(true);
	};
	uint32_t version = 0;
	uint32_t lods = 0;
	if (!take(&version, 4) || !take(&lods, 4) || version != 1 || lods == 0 || lods > 16) return(false);
	earth.Lods.resize(lods);
	for (VecLodType & lod : earth.Lods) {
		if (!take(&lod.Tolerance, 4)) return(false);
	}
	earth.Points.reserve(bytes.size() / 4);
	for (VecLodType & lod : earth.Lods) {
		uint32_t layers = 0;
		if (!take(&layers, 4) || layers > 64) return(false);
		lod.Layers.resize(layers);
		for (VecLayerType & layer : lod.Layers) {
			uint8_t head[4];
			uint32_t items = 0;
			if (!take(head, 4) || !take(&items, 4)) return(false);
			layer.Kind = head[0];
			layer.Ink = head[1];
			layer.Items.resize(items);
			for (VecItemType & item : layer.Items) {
				float box[4];
				if (!take(&item.Count, 4) || !take(box, 16)) return(false);
				item.LatMin = box[0]; item.LatMax = box[1]; item.LonMin = box[2]; item.LonMax = box[3];
				item.First = (uint32_t)(earth.Points.size() / 2);
				size_t length = (size_t)item.Count * 8;
				if (at + length > bytes.size()) return(false);
				size_t base = earth.Points.size();
				earth.Points.resize(base + (size_t)item.Count * 2);
				memcpy(earth.Points.data() + base, bytes.data() + at, length);
				at += length;
			}
		}
	}
	earth.Points.shrink_to_fit();
	return(true);
}


// A land edge to fill and a stroke to draw, in device pixels, for one frame.
struct EdgeType
{
	float X0, Y0, X1, Y1;	// Y0 < Y1.
};


struct SegType
{
	float X0, Y0, X1, Y1;
	float YMin, YMax;
	int Ink;
};


// One device row of an Equal Earth frame: its latitude, the longitude at column 0 and per column, and the columns
// inside the world's outline (In0 to In1 - 1).
struct EarthRowType
{
	double Lat;
	double Lon0;
	double DLon;
	int In0;
	int In1;
};


struct CameraType
{
	double Lat = 0.0;
	double Lon = 0.0;
	double Zoom = ZOOM_START;		// Design units per degree of latitude.

	bool operator == (CameraType const & other) const {return(Lat == other.Lat && Lon == other.Lon && Zoom == other.Zoom);}
	bool operator != (CameraType const & other) const {return(!(*this == other));}

	// East-west scale: the map is drawn as a plate carree true to scale at the camera's
	// latitude, so far northern theatres are not stretched.
	double Zoom_X(void) const {return(Zoom * std::max(cos(Lat * DEG), 0.25));}
};


// Keeps the view on the globe, so the poles are never overshot.
void Clamp_Camera(CameraType & camera)
{
	camera.Zoom = std::clamp(camera.Zoom, ZOOM_MIN, ZOOM_MAX);
	double top = 86.0 - ANCHOR_Y / camera.Zoom;
	double bottom = -86.0 + (SHELL_DESIGN_HEIGHT - ANCHOR_Y) / camera.Zoom;
	if (top >= bottom) {
		camera.Lat = std::clamp(camera.Lat, bottom, top);
	} else {
		camera.Lat = (top + bottom) / 2.0;
	}
	camera.Lon = Wrap180(camera.Lon);
}


struct PlaceType
{
	std::string Map;			// Map name without its extension, "GDI5A".
	std::string Name;			// The mission's name, from the mission database.
	std::string Line;			// One line from its briefing.
	std::string Place;
	double Lat = 0.0;
	double Lon = 0.0;
	bool Known = false;
	bool Approx = false;
	bool Original = false;		// Placed where the original map-selection screen put it.
	std::string Stage;			// The map selection stage this mission was chosen into.
};


struct ChoiceType
{
	PlaceType Where;
	std::string Code;			// "3A", the mission's number and letter.
	char const * StageLabel = nullptr;
	char const * Voice = nullptr;
	int Key = -1;				// Its click map colour in the original screen.
	std::string Brief;			// The original screen's text for it, typed out on focus.
};


/*
**	The original map-selection screens, georeferenced: Shell\CAMPAIGNMAP.TXT, shared through
**	HoloCampaignMap::Load_Cached() so opening the operations map incurs zero duplicate disk I/O.
*/
using GeoRingType = HoloCampaignMap::RingType;
using GeoTargetType = HoloCampaignMap::TargetType;
using GeoStageType = HoloCampaignMap::StageType;


/*
**	Who holds the ground, on a lat/lon raster covering the stage and the one before it:
**	0 nobody, 1 GDI, 2 Nod, 3 + n the n'th choice's target region, OLD_TARGET a region
**	that was on offer before.
*/
uint8_t const OLD_TARGET = 250;

struct HoldGridType
{
	int Width = 0;
	int Height = 0;
	double Top = 0.0;			// Latitude of the raster's top edge.
	double Left = 0.0;			// Longitude of its left edge.
	double Cell = 0.05;			// Degrees per cell.
	std::vector<uint8_t> Cells;

	bool Empty(void) const {return(Cells.empty());}
};


struct TerritoryType
{
	HoldGridType Old;
	HoldGridType New;
	bool Any = false;
};


// Sizes a raster to cover a stage's rings.
void Size_Grid(HoldGridType & raster, GeoStageType const * stage, double cells = 4000.0)
{
	if (stage == nullptr) return;
	double top = -90.0;
	double bottom = 90.0;
	double left = 180.0;
	double right = -180.0;
	for (GeoRingType const & ring : stage->Rings) {
		for (size_t i = 0; i + 1 < ring.Points.size(); i += 2) {
			top = std::max(top, (double)ring.Points[i]);
			bottom = std::min(bottom, (double)ring.Points[i]);
			left = std::min(left, (double)ring.Points[i + 1]);
			right = std::max(right, (double)ring.Points[i + 1]);
		}
	}
	if (top <= bottom || right <= left) return;
	raster.Cell = std::max(0.006, std::max(top - bottom, right - left) / cells);
	raster.Top = top + raster.Cell;
	raster.Left = left - raster.Cell;
	raster.Width = (int)ceil((right - left) / raster.Cell) + 3;
	raster.Height = (int)ceil((top - bottom) / raster.Cell) + 3;
	raster.Cells.assign((size_t)raster.Width * raster.Height, 0);
}


// Fills the cells inside the rings (even-odd, so holes stay open) with a value.
void Rasterize(HoldGridType & raster, std::vector<GeoRingType const *> const & rings, uint8_t value)
{
	if (raster.Empty()) return;
	std::vector<uint8_t> & cells = raster.Cells;
	std::vector<double> crossings;
	for (int row = 0; row < raster.Height; row++) {
		double lat = raster.Top - (row + 0.5) * raster.Cell;
		crossings.clear();
		for (GeoRingType const * ring : rings) {
			size_t count = ring->Points.size() / 2;
			for (size_t i = 0; i < count; i++) {
				double lat0 = ring->Points[i * 2];
				double lon0 = ring->Points[i * 2 + 1];
				double lat1 = ring->Points[((i + 1) % count) * 2];
				double lon1 = ring->Points[((i + 1) % count) * 2 + 1];
				if ((lat0 > lat) != (lat1 > lat)) {
					crossings.push_back(lon0 + (lat - lat0) / (lat1 - lat0) * (lon1 - lon0));
				}
			}
		}
		std::sort(crossings.begin(), crossings.end());
		for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
			int c0 = std::max(0, (int)ceil((crossings[i] - raster.Left) / raster.Cell - 0.5));
			int c1 = std::min(raster.Width - 1, (int)floor((crossings[i + 1] - raster.Left) / raster.Cell - 0.5));
			for (int column = c0; column <= c1; column++) {
				cells[(size_t)row * raster.Width + column] = value;
			}
		}
	}
}


/*
**	The mission database: names and briefings, from the base game's book and the addons'.
*/
class MissionBookClass
{
	public:
		MissionBookClass(void)
		{
			char const * const books[] = {"MISSION.INI", "MISSION1.INI", "MISSION2.INI"};
			for (char const * book : books) {
				CCFileClass file(book);
				if (!file.Is_Available()) continue;
				Books.emplace_back(new CCINIClass);
				Books.back()->Load(file, false);
			}
		}

		~MissionBookClass(void) {for (CCINIClass * ini : Books) delete ini;}

		void Describe(char const * scenario, PlaceType & place) const
		{
			for (CCINIClass * ini : Books) {
				char name[128] = "";
				ini->Get_String(scenario, "Name", "", name, sizeof(name));
				if (name[0] == '\0') continue;

				// Firestorm's names carry their number in front: "GDI 05: Dogma Day Afternoon".
				char const * text = name;
				char const * colon = strchr(name, ':');
				if (colon != nullptr && colon - name < 10) {
					text = colon + 1;
					while (*text == ' ') text++;
				}
				place.Name = Shell_From_Ansi(text);

				// The stock book misspells one name ("Detroy Hassan's Temple").
				if (_stricmp(scenario, "NOD3A.MAP") == 0 && _stricmp(text, "Detroy Hassan's Temple") == 0) {
					place.Name = "Destroy Hassan's Temple";
				}

				char key[64] = "";
				ini->Get_String(scenario, "Briefing", "", key, sizeof(key));
				if (key[0] != '\0') {
					static char block[2048];
					block[0] = '\0';
					ini->Get_TextBlock(key, block, sizeof(block));
					place.Line = First_Sentence(block);
				}
				return;
			}
		}

		static std::string First_Sentence(char const * text)
		{
			std::string out;
			for (char const * at = text; *at != '\0'; at++) {
				char ch = *at == '@' ? ' ' : *at;
				if (ch == ' ' && (out.empty() || out.back() == ' ')) continue;
				out += ch;
				if ((ch == '.' || ch == '!' || ch == '?') && (at[1] == ' ' || at[1] == '@' || at[1] == '\0') && out.size() > 24) {
					break;
				}
			}
			while (!out.empty() && out.back() == ' ') out.pop_back();
			return(Shell_From_Ansi(out.c_str()));
		}

	private:
		std::vector<CCINIClass *> Books;
};


void Locate(PlaceType & place)
{
	for (MissionPlaceType const & entry : _Places) {
		if (_stricmp(entry.Map, place.Map.c_str()) == 0) {
			place.Lat = entry.Lat;
			place.Lon = entry.Lon;
			place.Place = entry.Place;
			place.Approx = entry.Approx;
			place.Known = true;
			break;
		}
	}

	// Mods and corrections: Shell\MISSIONMAP.INI [Locations] Map=lat,lon,Place (probe file once).
	struct MissionMapIniCache {
		wchar_t Path[MAX_PATH * 2] = {};
		bool Present = false;
		MissionMapIniCache(void)
		{
			GetModuleFileNameW(NULL, Path, MAX_PATH);
			wchar_t * slash = wcsrchr(Path, L'\\');
			if (slash != nullptr) slash[1] = L'\0'; else Path[0] = L'\0';
			wcscat(Path, L"Shell\\MISSIONMAP.INI");
			Present = GetFileAttributesW(Path) != INVALID_FILE_ATTRIBUTES;
		}
	};
	static MissionMapIniCache const ini_cache;
	if (!ini_cache.Present) return;
	wchar_t key[64];
	MultiByteToWideChar(CP_ACP, 0, place.Map.c_str(), -1, key, 64);
	wchar_t value[256] = L"";
	if (GetPrivateProfileStringW(L"Locations", key, L"", value, 256, ini_cache.Path) > 0) {
		double lat = 0.0;
		double lon = 0.0;
		wchar_t where[200] = L"";
		int got = swscanf(value, L"%lf , %lf , %199[^\n]", &lat, &lon, where);
		if (got >= 2) {
			place.Lat = lat;
			place.Lon = lon;
			place.Known = true;
			place.Approx = false;
			if (got == 3) {
				char narrow[200];
				WideCharToMultiByte(CP_UTF8, 0, where, -1, narrow, sizeof(narrow), NULL, NULL);
				place.Place = narrow;
			}
		}
	}
}


// The letters a campaign's maps begin with: "NOD" for "NOD6A", "FSGDI" for "FSGDI03".
std::string Campaign_Prefix(std::string const & map)
{
	std::string prefix;
	for (char ch : map) {
		if (!isalpha((unsigned char)ch)) break;
		prefix += (char)toupper((unsigned char)ch);
	}
	return(prefix);
}


// A campaign's missions in the order of its map selection graph.
struct CampaignOrderType
{
	std::vector<std::string> Maps;					// Its maps, as the table of places lists them.
	std::vector<CampaignSteps::StepType> Steps;		// Their steps, one for each map.
	std::vector<CampaignSteps::LinkType> Links;		// Which mission leads on to which.
	std::string First;								// The mission the campaign opens with.
};


/// <summary>
/// Reads the map selection graph of the campaign whose maps begin with the prefix given: the
/// side's list of stages in MAPSEL.INI (MAPSEL01.INI for Firestorm), each naming the mission it
/// plays and the stages it offers next. The list's first stage is the opening mission; Firestorm's
/// names no map, so its label stands for it.
/// </summary>
std::vector<CampaignSteps::LinkType> Read_Campaign_Links(std::string const & prefix, std::string & first)
{
	std::vector<CampaignSteps::LinkType> links;
	bool const firestorm = prefix.compare(0, 2, "FS") == 0;
	CCFileClass file(firestorm ? "MAPSEL01.INI" : "MAPSEL.INI");
	CCINIClass ini;
	if (!file.Is_Available() || !ini.Load(file, false)) {
		return(links);
	}

	char const * const side = prefix.find("NOD") != std::string::npos ? "Nod" : "GDI";
	std::vector<std::pair<std::string, std::string>> stages;
	for (int number = 1; number <= 100; number++) {
		char key[16];
		snprintf(key, sizeof(key), "%d", number);
		char label[64] = "";
		if (ini.Get_String(side, key, "", label, sizeof(label)) <= 0) break;
		char scenario[64] = "";
		ini.Get_String(label, "Scenario", "", scenario, sizeof(scenario));
		std::string map = Strip_Extension(scenario);
		if (map.empty() && stages.empty()) map = Strip_Extension(label);
		if (stages.empty()) first = map;
		stages.push_back({Strip_Extension(label), map});
	}

	auto mission_of = [&](char const * label) {
		std::string const wanted = Strip_Extension(label);
		for (auto const & stage : stages) {
			if (stage.first == wanted) return(stage.second);
		}
		return(std::string());
	};

	for (auto const & stage : stages) {
		if (stage.second.empty()) continue;
		int const entries = ini.Entry_Count(stage.first.c_str());
		for (int index = 0; index < entries; index++) {
			char const * key = ini.Get_Entry(stage.first.c_str(), index);
			if (key == nullptr || !isdigit((unsigned char)key[0])) continue;
			char next[64] = "";
			ini.Get_String(stage.first.c_str(), key, "", next, sizeof(next));
			std::string const to = mission_of(next);
			if (!to.empty()) {
				links.push_back({stage.second, to});
			}
		}
	}
	return(links);
}


// The order of the campaign whose maps begin with the prefix given, read once.
CampaignOrderType const & Campaign_Order(std::string const & prefix)
{
	static std::deque<std::pair<std::string, CampaignOrderType>> _known;
	for (auto const & known : _known) {
		if (known.first == prefix) return(known.second);
	}

	CampaignOrderType order;
	for (MissionPlaceType const & entry : _Places) {
		if (_strnicmp(entry.Map, prefix.c_str(), prefix.size()) == 0 && isdigit((unsigned char)entry.Map[prefix.size()])) {
			order.Maps.push_back(Strip_Extension(entry.Map));
		}
	}
	order.Links = Read_Campaign_Links(prefix, order.First);
	if (order.Links.empty()) {
		// The graph could not be read (its archive is not mounted yet): asked again next time.
		static CampaignOrderType _none;
		_none = order;
		return(_none);
	}
	order.Steps = CampaignSteps::Steps_Of(order.First, order.Maps, order.Links);
	_known.push_back({prefix, order});
	return(_known.back().second);
}


std::string Mission_Code(std::string const & map)
{
	// Tiberian Sun: the mission's step and its letter among the missions of that step, "7A" for
	// Nod's Sheep's Clothing (NOD6A). Firestorm runs straight through: "FSNOD07" is "07".
	std::string const prefix = Campaign_Prefix(map);
	CampaignOrderType const & order = Campaign_Order(prefix);
	for (CampaignSteps::StepType const & step : order.Steps) {
		if (step.Map == Strip_Extension(map.c_str()) && step.Step > 0) {
			if (prefix.compare(0, 2, "FS") == 0) {
				char text[16];
				snprintf(text, sizeof(text), "%02d", step.Step);
				return(text);
			}
			return(CampaignSteps::Code_Of(step));
		}
	}

	// A map the campaign graph does not know keeps the number its name carries.
	size_t at = 0;
	while (at < map.size() && isalpha((unsigned char)map[at])) at++;
	return(at < map.size() ? map.substr(at) : map);
}


// The Earth map and the territory laid over it, shared by the screens that show the globe:
// the campaign mission selection and the World Domination Tour map.
class EarthViewClass : public ShellScreenClass
{
	protected:
		// The raster codes of the territory regions to draw as chosen and hovered, and where the
		// territory sweep spreads from.
		virtual void Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const = 0;
		// The hatching of a region on offer: green, flat or on the holotable (palette given).
		virtual unsigned Earth_Target_Ink(bool holo, HoloPaletteType const & pal) const {return(holo ? pal.Green : SHELL_GREEN);}

		void Load_Earth_Maps(void);
		bool Project(CameraType const & camera, double lat, double lon, float & x, float & y) const;
		void Draw_Earth(ShellCanvasClass & canvas, CameraType const & camera, double radius);
		void Draw_Graticule(ShellCanvasClass & canvas, CameraType const & camera);
		void Map_Bands(ShellCanvasClass & canvas) const;
		void Build_Vector_Frame(CameraType const & camera, int width, int height, double scale, double offx, double offy);

		// The Earth, and the last view of it drawn, kept while the camera stays still.
		EarthLevelType Full;
		EarthLevelType Half;
		bool HaveEarth = false;
		std::vector<uint32_t> EarthFrame;
		CameraType EarthCamera;
		int EarthWidth = 0;
		int EarthHeight = 0;
		double EarthRadius = -1.0;
		int EarthSelected = -1;
		int EarthHover = -1;
		bool EarthClear = false;		// the frame kept was made for the holotable (EarthJobType::Clear)
		bool EarthNod = false;
		int SatW = 0;
		int SatH = 0;
		std::vector<uint32_t> Sat;
		TerritoryType Territory;

		// The vector Earth, and this frame's land edges and strokes in device pixels.
		VecEarthType Vec;
		bool HaveVec = false;
		std::vector<EdgeType> FrameEdges;
		std::vector<SegType> FrameSegs;
		// Cached vector land+ink mask (low byte = land, high byte = ink) keyed on view only,
		// so hover/selection/sweep redraws skip Build_Vector_Frame, Fill_Rows and Stroke_Rows.
		std::vector<uint16_t> EarthMask;
		CameraType EarthMaskCamera;
		int EarthMaskWidth = 0;
		int EarthMaskHeight = 0;
		int EarthMaskEqual = -1;
		double EarthMaskMeridian = 0.0;

		// 0 plate carree; 1 Equal Earth on EqualMeridian; 2 Equal Earth on the camera's meridian (test pictures only).
		int EqualMode = 0;
		double EqualMeridian = 11.0;
		struct EqualFrameType {double LonC; double S; double Xc; double Yc;};
		EqualFrameType Equal_Frame(CameraType const & camera) const;
		bool Equal_Inside(CameraType const & camera, float x, float y) const;
		std::vector<float> VecY;
		std::vector<float> VecK;
		std::vector<EarthRowType> Rows;
		void Build_Vector_Frame_Equal(CameraType const & camera, int width, int height, double scale, double offx, double offy);
		void Draw_Graticule_Equal(ShellCanvasClass & canvas, CameraType const & camera);
};


// What the screen returns for the main menu; the missions on offer are numbered from 1.
int const MAP_MENU_RESULT = 0x7FFF;

class MapSelectScreenClass : public EarthViewClass
{
	public:
		MapSelectScreenClass(ScenarioClass * scenario, MapChoice & choices, MapStage * stage, bool gdi, int resume);
		~MapSelectScreenClass(void) override;

		int Chosen(void) const {return(Selected);}
		bool Has_Choices(void) const {return(!Choices.empty());}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual void Holo_Frame(double dt) override;
		virtual int Abandoned(void) override {return(Selected + 1);}
		virtual bool Header_Nod(void) const override {return(!GDI);}
		// The map is about a side and wears its scheme on the holotable, as the briefing that follows does.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(GDI ? SHELL_THEME_GDI : SHELL_THEME_NOD);}
		virtual bool Holo_Page_Nod(void) const override {return(!GDI);}
		virtual void Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const override;
		// Test only (HoloShotSet=s3001): a still once the courses are plotted, then the chosen operation is taken.
		virtual int Poll(void) override;

	private:
		DWORD TickNow = 0;			// the time the last Tick was given
		DWORD LandedAt = 0;			// test only: when Poll first found the flight landed
		double HoloZoom = 1.55;
		double DefaultHoloZoom = 1.55;
		bool GlobeDrag = false;
		bool UserAimed = false;
		bool PendingConfirm = false;
		float DragLastX = 0.0f;
		float DragLastY = 0.0f;
		float DragMoved = 0.0f;
		int GlobeHover = -1;			// immediate target index under pointer (0-cost GPU highlight)
		int PendingGlobeHover = -1;
		DWORD GlobeHoverSince = 0;
		std::string BriefSpriteKey;
		HoloRectType BriefCursorRect = {};
		bool BriefCursorVisible = false;
		unsigned BriefCursorRgb = 0;
		int BriefPlacedFocus = -1;
		bool BriefPlacedSettled = false;
		float StatusIconX = 0.0f;
		float StatusIconY = 0.0f;
		// The briefing card set for the whole width of the map, for half of it and for the panel on the right.
		struct BriefCardType {float Width = 0, Height = 0, Size = 30, Lead = 42; std::vector<std::string> Lines;};
		enum {BRIEF_WIDE, BRIEF_HALF, BRIEF_PANEL, BRIEF_CARDS};
		BriefCardType BriefCards[BRIEF_CARDS];
		int BriefFocus = -1;
		int BriefCard = BRIEF_WIDE;
		ShellTip::Box BriefBox;
		void Layout_Brief(ShellCanvasClass & canvas);
		void Place_Brief(ShellTip::MapLabels const & layout);
		ShellTip::MapLabels FlatLabels;
		// Campaign targets use EVA green or CABAL amber.
		unsigned Target_Ink(ShellCanvasClass const & canvas) const;
		virtual unsigned Earth_Target_Ink(bool holo, HoloPaletteType const & pal) const override;
		enum {
			HIT_CHOICE = 1,
			HIT_MARKER,
			HIT_CONFIRM,
			HIT_REPLAY,
			HIT_MENU,
			HIT_GLOBE,
		};

		void Build_Trail(ScenarioClass * scenario, MapStage * stage);
		void Start_Flight(bool sound = true);
		void Finish_Flight(void);
		void Select(int index, bool sound);
		void Play_Sound(char const * name);
		void Stop_Voice(void);

		CameraType Camera_At(DWORD elapsed) const;
		CameraType Frame(std::vector<PlaceType const *> const & places) const;

		void Draw_Arc(ShellCanvasClass & canvas, CameraType const & camera, PlaceType const & from, PlaceType const & to, float fraction, float thickness, unsigned rgb, int alpha);
		void Draw_Markers(ShellCanvasClass & canvas, CameraType const & camera, DWORD elapsed);
		void Draw_List(ShellCanvasClass & canvas, DWORD elapsed);
		void Draw_Borders(ShellCanvasClass & canvas, CameraType const & camera, DWORD elapsed);
		void Build_Territory(void);
		std::string Stage_Before(std::string const & label) const;
		double Sweep_Radius(DWORD elapsed) const;
		int Target_At(float x, float y) const;
		void Draw_Brief(ShellCanvasClass & canvas, DWORD now);

		MapChoice & Data;
		bool GDI;
		SideThemeType const & Dress;

		std::vector<PlaceType> Trail;		// Missions won, oldest first; the last is the one just won.
		std::vector<std::string> PathLabels;	// The stages passed through, oldest first; the last is this one.
		std::vector<ChoiceType> Choices;
		int Selected;
		int Stage;

		// The flight from the mission just won to the choices.
		DWORD Start;
		DWORD HoldTime;
		DWORD FlightTime;
		DWORD PlotTime;
		CameraType From;
		CameraType To;
		bool Landed;
		int Revealed;
		DWORD LastFrame;
		std::string Readout;

		int VoiceHandle;
		char const * VoiceQueued;
		DWORD VoiceAt;

		// The original screens: this stage's and the last one's territory, swept from one to
		// the other outward from the mission just won (borrowed from HoloCampaignMap::Load_Cached()).
		GeoStageType const * NowGeo;
		GeoStageType const * WasGeo;
		double SweepMax;
		int HoverTarget;
		std::vector<std::vector<std::vector<float>>> TargetShapes;	// Per choice, its rings on screen.

		// The choice in focus (hovered, else chosen) and when it came into focus, for the
		// briefing line that types itself out and the voice that reads it.
		int Focus;
		DWORD FocusSince;
};


MapSelectScreenClass::MapSelectScreenClass(ScenarioClass * scenario, MapChoice & choices, MapStage * stage, bool gdi, int resume) :
	Data(choices),
	GDI(gdi),
	Dress(Theme_For(gdi, scenario->ScenarioName)),
	Trail(),
	Choices(),
	Selected(0),
	Stage(scenario->Stage),
	Start(0),
	HoldTime(700),
	FlightTime(2000),
	PlotTime(0),
	From(),
	To(),
	Landed(false),
	Revealed(0),
	LastFrame(0),
	Readout(),
	VoiceHandle(-1),
	VoiceQueued(nullptr),
	VoiceAt(0),
	NowGeo(nullptr),
	WasGeo(nullptr),
	SweepMax(0.0),
	HoverTarget(-1),
	TargetShapes(),
	Focus(-1),
	FocusSince(0)
{
	MissionBookClass book;

	Build_Trail(scenario, stage);
	for (PlaceType & place : Trail) {
		book.Describe((place.Map + ".MAP").c_str(), place);
		if (place.Name.empty()) place.Name = place.Map;
	}

	for (int index = 0; index < stage->Get_Selection_Count(); index++) {
		MapSelection * selection = stage->Get_Selection(index);
		if (selection == nullptr) continue;
		MapStage * next = Data.Find_Stage_By_Name(selection->Get_Stage_Label());
		if (next == nullptr || next->Get_Scenario_Name() == nullptr || next->Get_Scenario_Name()[0] == '\0') continue;

		bool brief = Firestorm_Map_Brief_Shown(next->Get_Scenario_Name());
		ChoiceType choice;
		choice.StageLabel = selection->Get_Stage_Label();
		choice.Voice = brief ? next->Get_Voiceover() : nullptr;
		choice.Key = (unsigned char)selection->Get_Index();
		choice.Where.Map = Strip_Extension(next->Get_Scenario_Name());
		choice.Code = Mission_Code(choice.Where.Map);
		Locate(choice.Where);
		book.Describe(next->Get_Scenario_Name(), choice.Where);
		if (choice.Where.Name.empty()) choice.Where.Name = choice.Where.Map;
		// What the original screen typed out while the region was under the cursor: the
		// stage's own description, from the string table or the control file.
		if (brief) {
			if (next->Get_Description() != nullptr && next->Get_Description()[0] != '\0') {
				std::string text = next->Get_Description();
				for (char & ch : text) {
					if (ch == '\r' || ch == '\n' || ch == '@') ch = ' ';
				}
				choice.Brief = Shell_From_Ansi(text.c_str());
				choice.Where.Line = choice.Brief;
			} else {
				choice.Brief = choice.Where.Line;
			}
		}
		Choices.push_back(choice);
	}

	// Where the original screens put a mission, it goes there: the reticle of the stage it
	// was chosen from, georeferenced (shared cached parse with HoloShellClass).
	if (!PathLabels.empty()) {
		NowGeo = HoloCampaignMap::Find_Stage(PathLabels.back());
		WasGeo = HoloCampaignMap::Find_Stage(Stage_Before(PathLabels.back()));
	}
	for (PlaceType & place : Trail) {
		if (place.Stage.empty()) continue;
		GeoStageType const * from = HoloCampaignMap::Find_Stage(Stage_Before(place.Stage));
		GeoTargetType const * target = from != nullptr ? from->Target_Leading_To(place.Stage) : nullptr;
		if (target != nullptr) {
			place.Lat = target->Lat;
			place.Lon = target->Lon;
			place.Known = true;
			place.Original = true;
		}
	}
	for (ChoiceType & choice : Choices) {
		GeoTargetType const * target = NowGeo != nullptr ? NowGeo->Target_Key(choice.Key) : nullptr;
		if (target != nullptr) {
			choice.Where.Lat = target->Lat;
			choice.Where.Lon = target->Lon;
			choice.Where.Known = true;
			choice.Where.Original = true;
		}
	}

	// A mission with no known place sits beside the one before it, so it is still shown.
	PlaceType const * last = nullptr;
	for (PlaceType & place : Trail) {
		if (!place.Known && last != nullptr) {
			place.Lat = last->Lat - 2.0;
			place.Lon = last->Lon + 2.0;
			place.Approx = true;
		}
		if (place.Known || last != nullptr) last = &place;
	}
	for (size_t index = 0; index < Choices.size(); index++) {
		PlaceType & place = Choices[index].Where;
		if (!place.Known) {
			double baselat = last != nullptr ? last->Lat : 0.0;
			double baselon = last != nullptr ? last->Lon : 0.0;
			place.Lat = baselat - 3.0;
			place.Lon = baselon + 4.0 * (index + 1);
			place.Approx = true;
		}
	}

	// The operations map takes the 3D GPU holotable globe when available (skipping CPU rasterization).
	Use_Holotable();
	if (Holo_Page()) {
		HoloShellClass & holo = HoloShellClass::Get();
		holo.Start_Globe();
		holo.Set_View_Mode(HOLO_VIEW_EARTH);
		holo.Snap_Mono();
		holo.Wait_Globe_Briefly(120);
	} else {
		Build_Territory();
		Load_Earth_Maps();
	}

	// Back from a briefing, the screen is as it was left: landed, with the mission chosen.
	if (resume >= 0 && resume < (int)Choices.size()) {
		Start_Flight(false);
		Select(resume, false);
		Finish_Flight();
		Revealed = (int)Choices.size();
	} else {
		Start_Flight();
	}
}


// The dark grounds the header and the footer stand on over the map, with their rules, out to
// the screen's edge.
void EarthViewClass::Map_Bands(ShellCanvasClass & canvas) const
{
	float const x = -Band_X();
	float const w = SHELL_DESIGN_WIDTH + 2.0f * Band_X();
	canvas.Fill(x, -Band_Y(), w, MAP_TOP + Band_Y(), SHELL_BLACK, 215);
	canvas.Fill(x, MAP_TOP, w, 2.0f, SHELL_RULE);
	canvas.Fill(x, MAP_BOTTOM, w, SHELL_DESIGN_HEIGHT - MAP_BOTTOM + Band_Y(), SHELL_BLACK, 215);
	canvas.Fill(x, MAP_BOTTOM, w, 2.0f, SHELL_RULE);
}


// The vector Earth when it is there; the raster one only when it is not, so the screen holds
// one or the other in memory.
void EarthViewClass::Load_Earth_Maps(void)
{
	HaveVec = Load_Vec_Earth(Vec);
	if (!HaveVec) Vec = VecEarthType();
	HaveEarth = HaveVec || Load_Earth(Full, Half);

	if (Sat.empty()) {
		wchar_t bmng_path[MAX_PATH * 2];
		if (Shell_Resolve_File(L"Shell\\EARTH_BMNG.JPG", bmng_path, MAX_PATH * 2)) {
			Gdiplus::Bitmap bmng(bmng_path);
			if (bmng.GetLastStatus() == Gdiplus::Ok && bmng.GetWidth() > 0 && bmng.GetHeight() > 0) {
				int const sw = std::min(8192, (int)bmng.GetWidth());
				int const sh = std::min(4096, (int)bmng.GetHeight());
				std::vector<uint32_t> sat_top((size_t)sw * sh, 0u);
				{
					Gdiplus::Bitmap dst(sw, sh, sw * 4, PixelFormat32bppARGB, (BYTE *)sat_top.data());
					Gdiplus::Graphics g(&dst);
					g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
					g.DrawImage(&bmng, 0, 0, sw, sh);
					g.Flush(Gdiplus::FlushIntentionSync);
				}
				std::vector<uint8_t> tib((size_t)sw * sh, 0u);
				wchar_t tib_path[MAX_PATH * 2];
				if (Shell_Resolve_File(L"Shell\\EARTH_TIB.PNG", tib_path, MAX_PATH * 2)) {
					Gdiplus::Bitmap timg(tib_path);
					if (timg.GetLastStatus() == Gdiplus::Ok && timg.GetWidth() > 0 && timg.GetHeight() > 0) {
						std::vector<uint32_t> tbuf((size_t)sw * sh, 0u);
						Gdiplus::Bitmap tdst(sw, sh, sw * 4, PixelFormat32bppARGB, (BYTE *)tbuf.data());
						Gdiplus::Graphics tg(&tdst);
						tg.SetInterpolationMode(Gdiplus::InterpolationModeBilinear);
						tg.DrawImage(&timg, 0, 0, sw, sh);
						tg.Flush(Gdiplus::FlushIntentionSync);
						for (size_t i = 0; i < tib.size(); i++) tib[i] = (uint8_t)((tbuf[i] >> 8) & 0xFF);
					}
				}
				SatW = sw;
				SatH = sh;
				Sat.resize((size_t)sw * sh);
				for (size_t i = 0; i < Sat.size(); i++) {
					Sat[i] = (sat_top[i] & 0x00FFFFFFu) | ((uint32_t)tib[i] << 24);
				}
			}
		}
	}
}


void MapSelectScreenClass::Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const
{
	chosen = Landed ? 3 + Selected : -1;
	hovered = Landed && HoverTarget >= 0 ? 3 + HoverTarget : -1;
	origin_lat = Trail.empty() ? 0.0 : Trail.back().Lat;
	origin_lon = Trail.empty() ? 0.0 : Trail.back().Lon;
}


/// <summary>
/// The stage shown before the one named: the one before it on the campaign's path, or for the
/// first stage, the campaign's opening screen ("GDI00", "NOD00").
/// </summary>
std::string MapSelectScreenClass::Stage_Before(std::string const & label) const
{
	for (size_t index = 0; index < PathLabels.size(); index++) {
		if (_stricmp(PathLabels[index].c_str(), label.c_str()) == 0) {
			if (index > 0) return(PathLabels[index - 1]);
			break;
		}
	}
	std::string opening = label;
	while (!opening.empty() && isdigit((unsigned char)opening.back())) opening.pop_back();
	return(opening + "00");
}


/// <summary>
/// Lays both stages' territories onto one lat/lon raster: the last screen's and this one's,
/// with this screen's target regions numbered by the choice they belong to.
/// </summary>
void MapSelectScreenClass::Build_Territory(void)
{
	if (NowGeo == nullptr) return;

	Size_Grid(Territory.New, NowGeo);
	Size_Grid(Territory.Old, WasGeo);

	auto layer = [](GeoStageType const * stage, char kind, int key) {
		std::vector<GeoRingType const *> rings;
		if (stage != nullptr) {
			for (GeoRingType const & ring : stage->Rings) {
				if (ring.Layer == kind && (key < 0 || ring.Key == key)) rings.push_back(&ring);
			}
		}
		return(rings);
	};
	Rasterize(Territory.Old, layer(WasGeo, 'G', -1), 1);
	Rasterize(Territory.Old, layer(WasGeo, 'N', -1), 2);
	Rasterize(Territory.Old, layer(WasGeo, 'T', -1), OLD_TARGET);
	Rasterize(Territory.New, layer(NowGeo, 'G', -1), 1);
	Rasterize(Territory.New, layer(NowGeo, 'N', -1), 2);
	for (int index = 0; index < (int)Choices.size(); index++) {
		Rasterize(Territory.New, layer(NowGeo, 'T', Choices[index].Key), (uint8_t)(3 + index));
	}
	Territory.Any = !Territory.New.Empty();

	// The sweep has to reach the far corners of both rasters from the mission just won.
	if (!Trail.empty()) {
		double olat = Trail.back().Lat;
		double olon = Trail.back().Lon;
		for (HoldGridType const * grid : {&Territory.Old, &Territory.New}) {
			if (grid->Empty()) continue;
			for (double lat : {grid->Top, grid->Top - grid->Height * grid->Cell}) {
				for (double lon : {grid->Left, grid->Left + grid->Width * grid->Cell}) {
					SweepMax = std::max(SweepMax, Arc_Degrees(olat, olon, lat, lon));
				}
			}
		}
	}
	SweepMax += 3.0;
}


// How far the change of hands has spread from the mission just won, in degrees.
double MapSelectScreenClass::Sweep_Radius(DWORD elapsed) const
{
	if (!Territory.Any) return(1e9);
	double begin = HoldTime * 0.5;
	double length = FlightTime + PlotTime * 0.5;
	double t = std::clamp((elapsed - begin) / length, 0.0, 1.0);
	return(t >= 1.0 ? 1e9 : Ease(t) * SweepMax);
}


// Which choice's target region holds a point on screen, or -1.
int MapSelectScreenClass::Target_At(float x, float y) const
{
	if (Holo_Page()) {
		HoloShellClass & holo = HoloShellClass::Get();
		HoloDome::DomeType const & dome = holo.Dome();
		int best = -1;
		float best_d2 = 72.0f * 72.0f;
		int const limit = std::min(Revealed, (int)Choices.size());
		for (int index = 0; index < limit; index++) {
			HoloDome::PointType const p = HoloDome::Project(dome, Choices[index].Where.Lat, Choices[index].Where.Lon);
			if (!p.Visible) continue;
			float const dx = x - (float)p.X;
			float const dy = y - (float)p.Y;
			float const d2 = dx * dx + dy * dy;
			if (d2 <= best_d2) {
				best_d2 = d2;
				best = index;
			}
		}
		if (best >= 0) return(best);
		double lat = 0.0, lon = 0.0;
		if (NowGeo != nullptr && HoloDome::Unproject_LatLon(dome, x, y, lat, lon)) {
			for (int index = (int)Choices.size() - 1; index >= 0; index--) {
				bool inside = false;
				int const key = Choices[index].Key;
				for (GeoRingType const & ring : NowGeo->Rings) {
					if (ring.Layer != 'T' || ring.Key != key || ring.Points.size() < 6) continue;
					size_t const count = ring.Points.size() / 2;
					for (size_t i = 0, j = count - 1; i < count; j = i++) {
						double const yi = ring.Points[i * 2] - lat;
						double const yj = ring.Points[j * 2] - lat;
						if ((yi > 0.0) != (yj > 0.0)) {
							double const xi = Wrap180(ring.Points[i * 2 + 1] - lon);
							double const xj = Wrap180(ring.Points[j * 2 + 1] - lon);
							if (0.0 < xj + (-yj) / (yi - yj) * (xi - xj)) inside = !inside;
						}
					}
				}
				if (inside) return(index);
			}
		}
		return(-1);
	}
	for (int index = (int)TargetShapes.size() - 1; index >= 0; index--) {
		bool inside = false;
		for (std::vector<float> const & ring : TargetShapes[index]) {
			size_t count = ring.size() / 2;
			for (size_t i = 0, j = count - 1; i < count; j = i++) {
				float yi = ring[i * 2 + 1];
				float yj = ring[j * 2 + 1];
				if ((yi > y) != (yj > y)) {
					float xi = ring[i * 2];
					float xj = ring[j * 2];
					if (x < xj + (y - yj) / (yi - yj) * (xi - xj)) inside = !inside;
				}
			}
		}
		if (inside) return(index);
	}
	return(-1);
}


MapSelectScreenClass::~MapSelectScreenClass(void)
{
	Stop_Voice();
}


/// <summary>
/// Works out the missions won to reach this stage. The control file only says where each
/// stage leads, so the path is found by walking back from here: where two stages lead to
/// the same one, the one whose mission the profile records as completed is taken.
/// </summary>
void MapSelectScreenClass::Build_Trail(ScenarioClass * scenario, MapStage * stage)
{
	INIClass record;
	{
		std::string path = Profiles.File_Name("CAMPAIGN.INI");
		RawFileClass file(path.c_str());
		if (file.Is_Available()) {
			record.Load(file);
		}
	}
	auto completed = [&](MapStage * candidate) {
		if (candidate->Get_Scenario_Name() == nullptr) return(false);
		std::string section = "Mission." + std::to_string((int)scenario->Campaign) + '.' + candidate->Get_Scenario_Name();
		char state[32] = "";
		record.Get_String(section.c_str(), "State", "", state, sizeof(state));
		return(_stricmp(state, "Completed") == 0);
	};

	std::vector<MapStage *> path;
	std::vector<int> seen;
	MapStage * at = stage;
	while (at != nullptr && path.size() < 64) {
		int id = Data.Get_Stage_ID(at);
		if (std::find(seen.begin(), seen.end(), id) != seen.end()) break;
		seen.push_back(id);
		path.push_back(at);

		MapStage * best = nullptr;
		bool bestdone = false;
		for (int index = 0; ; index++) {
			MapStage * candidate = Data.Find_Stage_By_ID((unsigned short)index);
			if (candidate == nullptr) break;
			bool leads = false;
			for (int s = 0; s < candidate->Get_Selection_Count(); s++) {
				MapSelection * selection = candidate->Get_Selection(s);
				if (selection != nullptr && selection->Get_Stage_Label() != nullptr && _stricmp(selection->Get_Stage_Label(), at->Get_Stage_Label()) == 0) {
					leads = true;
				}
			}
			if (!leads) continue;
			bool done = completed(candidate);
			if (best == nullptr || (done && !bestdone)) {
				best = candidate;
				bestdone = done;
			}
		}
		at = best;
	}

	std::reverse(path.begin(), path.end());
	for (MapStage * step : path) {
		PathLabels.push_back(step->Get_Stage_Label());
		if (step->Get_Scenario_Name() == nullptr || step->Get_Scenario_Name()[0] == '\0') continue;
		PlaceType place;
		place.Map = Strip_Extension(step->Get_Scenario_Name());
		place.Stage = step->Get_Stage_Label();
		if (!Trail.empty() && Trail.back().Map == place.Map) continue;
		Locate(place);
		Trail.push_back(place);
	}

	// The mission just won is the scenario's own, whatever the stage records (the first stage
	// of a campaign names no scenario).
	std::string current = Strip_Extension(scenario->ScenarioName);
	if (!current.empty() && (Trail.empty() || Trail.back().Map != current)) {
		PlaceType place;
		place.Map = current;
		Locate(place);
		Trail.push_back(place);
	}
}


void MapSelectScreenClass::Start_Flight(bool sound)
{
	Start = GetTickCount();
	Landed = false;
	Revealed = 0;
	Focus = -1;

	std::vector<PlaceType const *> targets;
	double nearest = -1.0;
	for (ChoiceType const & choice : Choices) {
		targets.push_back(&choice.Where);
		if (!Trail.empty()) {
			double const d = Arc_Degrees(Trail.back().Lat, Trail.back().Lon, choice.Where.Lat, choice.Where.Lon);
			if (nearest < 0.0 || d < nearest) nearest = d;
		}
	}
	// The mission just won is framed with the choices, unless this stage frames its choices alone (GDI18, reading 63).
	char const * const stage = PathLabels.empty() ? nullptr : PathLabels.back().c_str();
	if (!Trail.empty() && OpsMapDress::Frame_Keeps_Last(stage, nearest)) targets.push_back(&Trail.back());
	To = Frame(targets);

	if (!Trail.empty()) {
		From.Lat = Trail.back().Lat;
		From.Lon = Trail.back().Lon;
		From.Zoom = ZOOM_START;
	} else {
		From = To;
		From.Zoom = ZOOM_MIN * 2.0;
	}
	Clamp_Camera(From);

	// One calm turn, longer for a longer way, without pulling back on the way (menu stage 2, reading 56).
	double distance = Arc_Degrees(From.Lat, From.Lon, To.Lat, To.Lon);
	FlightTime = (DWORD)std::lround(1000.0 * OpsMapDress::Flight_Seconds(distance, From.Zoom, To.Zoom));
	PlotTime = 520 + 200 * (DWORD)Choices.size();
	UserAimed = false;
	GlobeHover = -1;
	PendingGlobeHover = -1;
	BriefSpriteKey.clear();
	BriefPlacedFocus = -1;
	BriefPlacedSettled = false;
	if (Holo_Page()) {
		double max_span_deg = 0.0;
		for (PlaceType const * place : targets) {
			max_span_deg = std::max(max_span_deg, Arc_Degrees(To.Lat, To.Lon, place->Lat, place->Lon));
		}
		DefaultHoloZoom = std::clamp(2.05 - max_span_deg * 0.020, 1.15, 1.85);
		HoloZoom = DefaultHoloZoom;
		HoloShellClass::Get().Aim(From.Lat, From.Lon);
	}
	if (sound) Play_Sound("Overlay");
}


void MapSelectScreenClass::Finish_Flight(void)
{
	// Moves the flight's start back so it has just ended.
	Start = GetTickCount() - (HoldTime + FlightTime + PlotTime);
	BriefSpriteKey.clear();
	if (Holo_Page()) {
		HoloShellClass::Get().Aim(To.Lat, To.Lon);
	}
}


CameraType MapSelectScreenClass::Frame(std::vector<PlaceType const *> const & places) const
{
	CameraType camera;
	if (places.empty()) {
		camera.Zoom = ZOOM_MIN;
		return(camera);
	}

	Vec3 sum = {0.0, 0.0, 0.0};
	double latmin = 90.0;
	double latmax = -90.0;
	for (PlaceType const * place : places) {
		Vec3 v = To_Vector(place->Lat, place->Lon);
		sum.X += v.X; sum.Y += v.Y; sum.Z += v.Z;
		latmin = std::min(latmin, place->Lat);
		latmax = std::max(latmax, place->Lat);
	}
	double lat = 0.0;
	double lon = places.front()->Lon;
	if (sqrt(sum.X * sum.X + sum.Y * sum.Y) > 1e-6) {
		From_Vector(sum, lat, lon);
	}
	camera.Lat = (latmin + latmax) / 2.0;
	camera.Lon = lon;

	double dx = 0.0;
	double dy = 0.0;
	for (PlaceType const * place : places) {
		dx = std::max(dx, fabs(Wrap180(place->Lon - camera.Lon)));
		dy = std::max(dy, fabs(place->Lat - camera.Lat));
	}
	double cosine = std::max(cos(camera.Lat * DEG), 0.25);
	camera.Zoom = std::min(FRAME_HALF_W / std::max(dx * cosine, 0.01), FRAME_HALF_H / std::max(dy, 0.01));
	Clamp_Camera(camera);
	return(camera);
}


CameraType MapSelectScreenClass::Camera_At(DWORD elapsed) const
{
	if (elapsed <= HoldTime) return(From);
	if (elapsed >= HoldTime + FlightTime) return(To);

	double e = OpsMapDress::Sine((elapsed - HoldTime) / (double)FlightTime);
	CameraType camera;
	Slerp(From.Lat, From.Lon, To.Lat, To.Lon, e, camera.Lat, camera.Lon);
	double zoom = log(From.Zoom) + (log(To.Zoom) - log(From.Zoom)) * e;
	camera.Zoom = exp(zoom);
	Clamp_Camera(camera);
	return(camera);
}


// The Equal Earth plane under a camera: the central meridian, design units per plane unit, and the camera's own point.
EarthViewClass::EqualFrameType EarthViewClass::Equal_Frame(CameraType const & camera) const
{
	EqualFrameType f;
	f.LonC = EqualMode == 2 ? camera.Lon : EqualMeridian;
	f.S = camera.Zoom / EqualEarth::PER_DEGREE;
	EqualEarth::Forward(camera.Lat, Wrap180(camera.Lon - f.LonC), f.Xc, f.Yc);
	return(f);
}


// True when the design point lies inside the Equal Earth world's outline.
bool EarthViewClass::Equal_Inside(CameraType const & camera, float x, float y) const
{
	EqualFrameType f = Equal_Frame(camera);
	double lat, east;
	return(EqualEarth::Inverse(f.Xc + (x - ANCHOR_X) / f.S, f.Yc + (ANCHOR_Y - y) / f.S, lat, east));
}


bool EarthViewClass::Project(CameraType const & camera, double lat, double lon, float & x, float & y) const
{
	if (EqualMode != 0) {
		EqualFrameType f = Equal_Frame(camera);
		double px, py;
		EqualEarth::Forward(lat, Wrap180(lon - f.LonC), px, py);
		x = (float)(ANCHOR_X + (px - f.Xc) * f.S);
		y = (float)(ANCHOR_Y - (py - f.Yc) * f.S);
		return(x > -400.0f && x < SHELL_DESIGN_WIDTH + 400.0f && y > -400.0f && y < SHELL_DESIGN_HEIGHT + 400.0f);
	}
	x = (float)(ANCHOR_X + Wrap180(lon - camera.Lon) * camera.Zoom_X());
	y = (float)(ANCHOR_Y - (lat - camera.Lat) * camera.Zoom);
	return(x > -400.0f && x < SHELL_DESIGN_WIDTH + 400.0f && y > -400.0f && y < SHELL_DESIGN_HEIGHT + 400.0f);
}


void MapSelectScreenClass::Select(int index, bool sound)
{
	if (Choices.empty()) return;
	index = (index % (int)Choices.size() + (int)Choices.size()) % (int)Choices.size();
	if (index == Selected) return;
	Selected = index;
	if (Holo_Page() && Landed) {
		UserAimed = false;
		BriefSpriteKey.clear();
		BriefPlacedFocus = -1;
		BriefPlacedSettled = false;
	}
	Dirty = true;
	if (sound) Play_Sound("EnterRegion");

}


void MapSelectScreenClass::Play_Sound(char const * name)
{
	MSSfxEntry * sfx = Data.Find_Sound(name);
	if (sfx != nullptr) sfx->Play();
}


void MapSelectScreenClass::Stop_Voice(void)
{
	if (VoiceHandle != -1) {
		Audio.Stop_Sample(VoiceHandle);
		VoiceHandle = -1;
	}
	VoiceQueued = nullptr;
}


bool MapSelectScreenClass::Tick(DWORD now)
{
	TickNow = now;
	if (VoiceQueued != nullptr && (int)(now - VoiceAt) >= 0) {
		if (VoiceHandle != -1) Audio.Stop_Sample(VoiceHandle);
		if (Briefing_Voice_Allowed(VoiceQueued, Options.IsExtendedAnnouncer)) {
			bool loose = VoiceQueued[0] == 'S' || VoiceQueued[0] == 's';
			VoiceHandle = loose ? Audio.File_Stream_Sample_Vol(VoiceQueued, (int)(255.0f * std::clamp(Options.VoiceVolume, 0.0f, 1.0f))) : Audio.File_Stream_Sample(VoiceQueued);
		} else {
			VoiceHandle = -1;
		}
		if (VoiceHandle != -1) Audio.Mark_Announcement(VoiceHandle);
		Announce_Duck_Briefing_File(VoiceHandle, VoiceQueued);
		VoiceQueued = nullptr;
	}
	Announce_Duck_Briefing(VoiceHandle != -1 && Audio.Sample_Status(VoiceHandle));

	if (Holo_Page() && GlobeDrag) {
		if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
			float const dx = MouseX - DragLastX;
			float const dy = MouseY - DragLastY;
			if (dx != 0.0f || dy != 0.0f) {
				HoloShellClass::Get().Rotate(dx, dy);
				DragMoved += std::fabs(dx) + std::fabs(dy);
				DragLastX = MouseX;
				DragLastY = MouseY;
				if (!UserAimed) Dirty = true;
				UserAimed = true;
				BriefPlacedSettled = false;
			}
		} else {
			GlobeDrag = false;
			if (DragMoved < 10.0f) {
				if (!Landed) {
					Finish_Flight();
					Dirty = true;
				} else {
					int const target = Target_At(MouseX, MouseY);
					if (target >= 0) {
						if (target == Selected) {
							PendingConfirm = true;
						} else {
							Select(target, true);
						}
					}
				}
			}
		}
	}

	int hover = -1;
	if (Landed && !GlobeDrag && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
		hover = Target_At(MouseX, MouseY);
	}
	bool changed = false;
	if (Holo_Page()) {
		// Immediate GPU polygon highlight via GlobeHover; debounce sidebar/brief focus to avoid redraw churn.
		GlobeHover = hover;
		if (PendingGlobeHover != hover) {
			PendingGlobeHover = hover;
			GlobeHoverSince = now;
		}
		DWORD const settle_ms = hover < 0 ? 40u : 60u;
		if (hover != HoverTarget && (now - GlobeHoverSince) >= settle_ms) {
			HoverTarget = hover;
			changed = true;
		}
	} else {
		changed = hover != HoverTarget;
		HoverTarget = hover;
	}

	DWORD elapsed = now - Start;
	int const prev_revealed = Revealed;
	bool const was_landed = Landed;
	int revealed = 0;
	DWORD plot = HoldTime + FlightTime;
	for (int index = 0; index < (int)Choices.size(); index++) {
		if (elapsed >= plot + 200 * (DWORD)index) revealed = index + 1;
	}
	while (Revealed < revealed) {
		Play_Sound("TargetFlyIn");
		Revealed++;
	}
	if (!Landed && elapsed >= plot + PlotTime) {
		Landed = true;
		if (!Holo_Page()) return(true);
	}

	// The region in focus: the one under the mouse, on the map, its marker or its row, or
	// else the one chosen. A new focus types its line afresh and has its voice over read,
	// half a second on, as the original screen did on entering a region.
	if (Landed && !Choices.empty()) {
		int focus = Selected;
		if (HoverTarget >= 0) {
			focus = HoverTarget;
		} else {
			for (int index = 0; index < (int)Choices.size(); index++) {
				if (Is_Hover(HIT_MARKER, index) || Is_Hover(HIT_CHOICE, index)) focus = index;
			}
		}
		if (focus != Focus) {
			if (Focus >= 0 && focus != Selected) Play_Sound("EnterRegion");
			Focus = focus;
			FocusSince = now;
			BriefSpriteKey.clear();
			Stop_Voice();
			VoiceQueued = Choices[focus].Voice;
			VoiceAt = now + 500;
			changed = true;
		}
	}

	if (Holo_Page()) {
		// On the 3D GPU globe, Page chrome stays static; Holo_Frame updates the globe and brief sprite smoothly.
		return(changed || Revealed != prev_revealed || Landed != was_landed);
	}

	// Smooth while flying; the markers' pulse needs only a calm rate once landed.
	DWORD interval = elapsed < plot + PlotTime ? 15 : 50;
	if (Landed && Focus >= 0 && Focus < (int)Choices.size() && (now - FocusSince) / 25 < Choices[Focus].Brief.size()) {
		interval = 25;
	}
	if (changed || now - LastFrame >= interval) {
		LastFrame = now;
		return(true);
	}
	return(false);
}


int MapSelectScreenClass::Poll(void)
{
	if (PendingConfirm) {
		PendingConfirm = false;
		Play_Sound("Click");
		return(Selected + 1);
	}
	if (!Holo_Shot_Briefing() || !Landed || Choices.empty() || TickNow == 0) return(-1);
	if (LandedAt == 0) {
		LandedAt = TickNow;
		return(-1);
	}
	// Past the briefing line's typing and the markers' arrival.
	if (TickNow - LandedAt < 2500) return(-1);
	std::string const name = std::string("s3001_opsmap_") + (GDI ? "gdi_" : "nod_") + (Scen != nullptr ? Scen->ScenarioName : "");
	Holo_Shot_Page_Still(*this, Holo_Page(), name.c_str());
	if (Holo_Page()) {
		double const steady = Holo_Shot_Passes(30);
		double const drawn = Holo_Shot_Passes(20, true);
		DebugString("HoloShot: %s pass %.2f ms steady, %.2f ms with the page drawn again (holotable page)\n", name.c_str(), steady, drawn);
	}
	Shot_Hover(HIT_CONFIRM, 0);
	if (!Holo_Page()) {
		Redraw();
	}
	Holo_Shot_Page_Still(*this, Holo_Page(), (name + "_hover").c_str());
	DebugString("HoloShot: s3001: operation %d taken\n", Selected + 1);
	return(Selected + 1);
}


unsigned MapSelectScreenClass::Target_Ink(ShellCanvasClass const & canvas) const
{
	bool const holo = Holo_Drawing(canvas);
	return(Earth_Target_Ink(holo, Holo_Palette(holo && Holo_Page_Nod())));
}


unsigned MapSelectScreenClass::Earth_Target_Ink(bool holo, HoloPaletteType const & pal) const
{
	(void)pal;
	if (!GDI) return(HoloTour::Front_Ink(HoloTour::NOD));
	return(holo ? HoloTour::Front_Ink(HoloTour::GDI) : SHELL_GREEN);
}


void MapSelectScreenClass::Wheel(int id, int, int steps)
{
	if (Holo_Page() && id == HIT_GLOBE) {
		HoloZoom = std::clamp(HoloZoom * (steps > 0 ? 1.12 : 0.89), 1.0, 2.4);
		if (!UserAimed) Dirty = true;
		UserAimed = true;
		BriefPlacedSettled = false;
	}
}


int MapSelectScreenClass::Click(int id, int arg, int)
{
	if (Holo_Page() && id == HIT_GLOBE) {
		GlobeDrag = true;
		DragLastX = MouseX;
		DragLastY = MouseY;
		DragMoved = 0.0f;
		return(-1);
	}
	// A click on the map lands in a target region rather than on a widget.
	if (id == -1 && Landed && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
		int target = Target_At(MouseX, MouseY);
		if (target >= 0) {
			id = HIT_MARKER;
			arg = target;
		}
	}

	switch (id) {
		case HIT_CHOICE:
		case HIT_MARKER:
			if (arg == Selected && Landed) {
				Play_Sound("Click");
				return(Selected + 1);
			}
			Select(arg, true);
			return(-1);

		case HIT_CONFIRM:
			if (!Landed) {
				Finish_Flight();
				return(-1);
			}
			Play_Sound("Click");
			return(Selected + 1);

		case HIT_REPLAY:
			Stop_Voice();
			Start_Flight();
			return(-1);

		case HIT_MENU:
			return(MAP_MENU_RESULT);
	}
	return(-1);
}


int MapSelectScreenClass::Key(int code, int)
{
	switch (code) {
		case VK_LEFT:
		case VK_UP:
			Select(Selected - 1, true);
			return(-1);

		case VK_RIGHT:
		case VK_DOWN:
		case VK_TAB:
			Select(Selected + 1, true);
			return(-1);

		case VK_ESCAPE:
			if (!Landed) {
				Finish_Flight();
				return(-1);
			}
			return(MAP_MENU_RESULT);

		case VK_RETURN:
		case VK_SPACE:
			if (!Landed) {
				Finish_Flight();
				return(-1);
			}
			Play_Sound("Click");
			return(Selected + 1);

		case 'R':
			if (Landed) {
				Stop_Voice();
				Start_Flight();
			}
			return(-1);

		case 'O':
		case VK_HOME:
			if (Holo_Page()) {
				UserAimed = false;
				HoloZoom = DefaultHoloZoom;
				BriefPlacedSettled = false;
				HoloShellClass::Get().Aim(To.Lat, To.Lon);
				Dirty = true;
			}
			return(-1);
	}
	if (code >= '1' && code <= '9' && code - '1' < (int)Choices.size()) {
		Select(code - '1', true);
	}
	return(-1);
}


namespace {

struct EarthJobType
{
	EarthLevelType const * Level;
	uint32_t * Pixels;
	int Width;
	int Row0;
	int Row1;
	uint32_t U0;			// 16.16 texel column at device column 0.
	uint32_t DU;
	double V0;				// Texel row at device row 0.
	double DV;
	int Ocean[3];
	int Land[3];
	int Ink[3];
	// Whoever holds the ground: GDI, Nod, and the regions on offer (hatched).
	int Gdi[3];
	int Nod[3];
	int Target[3];
	// On the holotable: premultiplied pixels with the sea and the outside clear (Ocean and Outside then black), so
	// the lattice backdrop shows through them.
	bool Clear;
	bool IsNod = false;
	uint32_t const * Sat = nullptr;
	int SatW = 0;
	int SatH = 0;
	double LonLeft = 0.0;

	// Territory, when there is any: where each device row and column falls on the raster,
	// and the sweep from the old holder to the new.
	HoldGridType const * Was;
	HoldGridType const * Now;
	double LatTop;			// Latitude at device row 0, and its step per row (downwards).
	double DLat;
	double DLon;			// Longitude step per column.
	double WasLeft;			// Longitude at device column 0 relative to each raster's left edge,
	double NowLeft;			// and to the mission just won.
	double OriginLeft;
	double OriginLat;
	double OriginCos;
	double Radius;
	double Band;
	int Chosen;				// Raster value of the chosen target region, and of the hovered one.
	int Hovered;
	int Period;				// Hatching period in device pixels.

	// The vector Earth for this frame, in device pixels: the land's edges to fill (even-odd)
	// and the strokes to draw. Each worker fills and strokes its own rows, or reuses Mask when cached.
	std::vector<EdgeType> const * Edges;
	std::vector<SegType> const * Segs;
	float HalfWidth;
	uint16_t * Mask = nullptr;
	bool WriteMask = false;

	// Equal Earth: each device row's own latitude and longitudes (LatTop, DLat, DLon, U0, DU, V0 and DV are then
	// unused), and the background outside the world's outline.
	std::vector<EarthRowType> const * Rows;
	double OriginLon;
	double WasLon;
	double NowLon;
	uint32_t Outside;
};


// Fills one row's land coverage (0..255) from the edges crossing it, four samples deep, with
// the span ends shared out by how much of the pixel they cover.
void Fill_Rows(EarthJobType const & job, uint8_t * coverage)
{
	int const width = job.Width;
	std::vector<EdgeType const *> local;
	for (EdgeType const & edge : *job.Edges) {
		if (edge.Y1 > job.Row0 && edge.Y0 < job.Row1) local.push_back(&edge);
	}
	std::sort(local.begin(), local.end(), [](EdgeType const * a, EdgeType const * b) {return(a->Y0 < b->Y0);});

	std::vector<int> run(width + 2);
	std::vector<int> part(width + 2);
	std::vector<EdgeType const *> active;
	std::vector<float> cross;
	size_t next = 0;
	for (int row = job.Row0; row < job.Row1; row++) {
		std::fill(run.begin(), run.end(), 0);
		std::fill(part.begin(), part.end(), 0);
		for (int sub = 0; sub < 4; sub++) {
			float y = row + (sub + 0.5f) * 0.25f;
			while (next < local.size() && local[next]->Y0 <= y) {
				if (local[next]->Y1 > y) active.push_back(local[next]);
				next++;
			}
			cross.clear();
			for (size_t i = 0; i < active.size(); ) {
				EdgeType const * edge = active[i];
				if (edge->Y1 <= y) {
					active[i] = active.back();
					active.pop_back();
					continue;
				}
				cross.push_back(edge->X0 + (y - edge->Y0) * (edge->X1 - edge->X0) / (edge->Y1 - edge->Y0));
				i++;
			}
			std::sort(cross.begin(), cross.end());
			for (size_t i = 0; i + 1 < cross.size(); i += 2) {
				float xa = std::max(cross[i], 0.0f);
				float xb = std::min(cross[i + 1], (float)width);
				if (xb <= xa) continue;
				int ia = (int)xa;
				int ib = (int)xb;
				if (ia == ib) {
					part[ia] += (int)((xb - xa) * 64.0f + 0.5f);
					continue;
				}
				part[ia] += (int)((ia + 1 - xa) * 64.0f + 0.5f);
				run[ia + 1] += 64;
				run[ib] -= 64;
				if (ib < width) part[ib] += (int)((xb - ib) * 64.0f + 0.5f);
			}
		}
		uint8_t * out = coverage + (size_t)(row - job.Row0) * width;
		int level = 0;
		for (int x = 0; x < width; x++) {
			level += run[x];
			out[x] = (uint8_t)std::min(255, level + part[x]);
		}
	}
}


// Strokes the coast, borders and rings into the rows' ink, anti-aliased by distance.
void Stroke_Rows(EarthJobType const & job, uint8_t * ink)
{
	int const width = job.Width;
	float const hw = job.HalfWidth;
	float const reach = hw + 1.0f;
	for (SegType const & seg : *job.Segs) {
		if (seg.YMax + reach < job.Row0 || seg.YMin - reach >= job.Row1) continue;
		float dx = seg.X1 - seg.X0;
		float dy = seg.Y1 - seg.Y0;
		float length2 = dx * dx + dy * dy;
		int r0 = std::max(job.Row0, (int)floor(seg.YMin - reach));
		int r1 = std::min(job.Row1 - 1, (int)ceil(seg.YMax + reach));
		for (int row = r0; row <= r1; row++) {
			float yc = row + 0.5f;
			float ta = 0.0f;
			float tb = 1.0f;
			if (fabsf(dy) > 1e-4f) {
				ta = (yc - reach - seg.Y0) / dy;
				tb = (yc + reach - seg.Y0) / dy;
				if (ta > tb) std::swap(ta, tb);
				ta = std::max(ta, 0.0f);
				tb = std::min(tb, 1.0f);
				if (ta > tb) continue;
			} else if (fabsf(seg.Y0 - yc) > reach) {
				continue;
			}
			float xa = seg.X0 + dx * ta;
			float xb = seg.X0 + dx * tb;
			if (xa > xb) std::swap(xa, xb);
			int c0 = std::max(0, (int)floor(xa - reach));
			int c1 = std::min(width - 1, (int)ceil(xb + reach));
			uint8_t * out = ink + (size_t)(row - job.Row0) * width;
			for (int column = c0; column <= c1; column++) {
				float px = column + 0.5f - seg.X0;
				float py = yc - seg.Y0;
				float t = length2 > 0.0f ? std::clamp((px * dx + py * dy) / length2, 0.0f, 1.0f) : 0.0f;
				float ex = px - dx * t;
				float ey = py - dy * t;
				float cover = hw + 0.5f - sqrtf(ex * ex + ey * ey);
				if (cover <= 0.0f) continue;
				int value = (int)(std::min(cover, 1.0f) * seg.Ink + 0.5f);
				if (value > out[column]) out[column] = (uint8_t)value;
			}
		}
	}
}


inline int Mix_Channel(int base, int tint, int amount)
{
	return(base + (((tint - base) * amount) >> 8));
}


// Colours a pixel for whoever holds its ground: amber for GDI, red for Nod, green hatching
// for a region on offer.
inline void Hold_Tint(int code, int * rgb, int column, int row, EarthJobType const & job, int land)
{
	int const * const green = job.Target;
	if (code == 0) return;
	if (code == 1 || code == 2) {
		int const * tint = code == 1 ? job.Gdi : job.Nod;
		int amount = (92 * land) >> 8;
		for (int k = 0; k < 3; k++) rgb[k] = Mix_Channel(rgb[k], tint[k], amount);
		return;
	}
	bool stripe = ((column + row) % job.Period) < job.Period * 2 / 5;
	if (job.Clear) {
		// Match WDT contested territory colours: GDI emerald/mint, Nod violet/crimson (#7815CB / #FF3038 / #FF8379).
		int const fill_rgb[3] = { job.IsNod ? 0x78 : 0x04, job.IsNod ? 0x15 : 0x3C, job.IsNod ? 0xCB : 0x25 };
		int const bar_rgb[3] = {
			job.IsNod ? 0xFF : ((code == job.Chosen || code == job.Hovered) ? 0x9B : 0x46),
			job.IsNod ? ((code == job.Chosen || code == job.Hovered) ? 0x83 : 0x30) : ((code == job.Chosen || code == job.Hovered) ? 0xFF : 0xED),
			job.IsNod ? ((code == job.Chosen || code == job.Hovered) ? 0x79 : 0x38) : ((code == job.Chosen || code == job.Hovered) ? 0xBD : 0x81)
		};
		int const * pick = stripe ? bar_rgb : fill_rgb;
		int amount = stripe
			? (code == job.Chosen ? 225 : (code == job.Hovered ? 195 : (code == OLD_TARGET ? 80 : 145)))
			: (code == job.Chosen ? 115 : (code == job.Hovered ? 90 : (code == OLD_TARGET ? 36 : 70)));
		amount = (amount * (96 + (land * 160) / 255)) >> 8;
		for (int k = 0; k < 3; k++) rgb[k] = Mix_Channel(rgb[k], pick[k], amount);
		return;
	}
	int amount = 34;
	if (stripe) {
		amount = code == job.Chosen ? 215 : (code == job.Hovered ? 170 : (code == OLD_TARGET ? 70 : 120));
	} else if (code == job.Chosen) {
		amount = 60;
	}
	amount = (amount * (64 + land * 3 / 4)) >> 8;
	for (int k = 0; k < 3; k++) rgb[k] = Mix_Channel(rgb[k], green[k], amount);
}


void Draw_Earth_Rows(EarthJobType const & job)
{
	// The vector Earth is filled and stroked for these rows once per view; steady-camera redraws reuse Mask.
	bool const vector_build = job.Edges != nullptr;
	bool const has_mask = job.Mask != nullptr && !job.WriteMask;
	bool const vector = vector_build || has_mask;
	std::vector<uint8_t> coverage;
	std::vector<uint8_t> strokes;
	if (vector_build) {
		size_t cells = (size_t)(job.Row1 - job.Row0) * job.Width;
		coverage.assign(cells, 0);
		strokes.assign(cells, 0);
		Fill_Rows(job, coverage.data());
		Stroke_Rows(job, strokes.data());
		if (job.Mask != nullptr && job.WriteMask) {
			uint16_t * dst = job.Mask + (size_t)job.Row0 * job.Width;
			for (size_t i = 0; i < cells; ++i) {
				dst[i] = (uint16_t)((uint16_t)coverage[i] | ((uint16_t)strokes[i] << 8));
			}
		}
	}

	EarthLevelType const & level = *job.Level;
	uint32_t const mask = level.Width > 0 ? (uint32_t)level.Width - 1 : 0;
	size_t const stride = (size_t)level.Width * 2;
	for (int row = job.Row0; row < job.Row1; row++) {
		EarthRowType const * equal = job.Rows != nullptr ? &(*job.Rows)[row] : nullptr;
		double v = equal != nullptr ? (90.0 - equal->Lat) * (level.Height / 180.0) - 0.5 : job.V0 + job.DV * row - 0.5;
		int y0 = (int)floor(v);
		int fy = (int)((v - y0) * 256.0);
		int y1 = y0 + 1;
		if (!vector) {
			y0 = std::clamp(y0, 0, level.Height - 1);
			y1 = std::clamp(y1, 0, level.Height - 1);
		}
		uint8_t const * r0 = vector ? nullptr : level.Texels.data() + y0 * stride;
		uint8_t const * r1 = vector ? nullptr : level.Texels.data() + y1 * stride;
		uint8_t const * cover_row = vector_build ? coverage.data() + (size_t)(row - job.Row0) * job.Width : nullptr;
		uint8_t const * stroke_row = vector_build ? strokes.data() + (size_t)(row - job.Row0) * job.Width : nullptr;
		uint16_t const * mask_row = has_mask ? job.Mask + (size_t)row * job.Width : nullptr;

		uint32_t * out = job.Pixels + (size_t)row * job.Width;
		uint32_t u = job.U0 - 0x8000u;
		uint32_t du = job.DU;
		double lat = job.LatTop - job.DLat * (row + 0.5);
		double row_dlon = job.DLon;
		double was_left = job.WasLeft;
		double now_left = job.NowLeft;
		double origin_left = job.OriginLeft;
		int in0 = 0;
		int in1 = job.Width;
		if (equal != nullptr) {
			lat = equal->Lat;
			row_dlon = equal->DLon;
			was_left = Wrap180(equal->Lon0 - job.WasLon);
			now_left = Wrap180(equal->Lon0 - job.NowLon);
			origin_left = Wrap180(equal->Lon0 - job.OriginLon);
			in0 = equal->In0;
			in1 = equal->In1;
			double const tpd = level.Width / 360.0;
			double const cycle = (double)level.Width * 65536.0;
			double fixed = cycle > 0.0 ? fmod((Wrap180(equal->Lon0) + 180.0) * tpd * 65536.0, cycle) : 0.0;
			if (fixed < 0.0) fixed += cycle;
			u = (uint32_t)fixed - 0x8000u;
			du = (uint32_t)(row_dlon * tpd * 65536.0);
		}
		auto grid_row = [lat](HoldGridType const * grid) -> uint8_t const * {
			if (grid == nullptr || grid->Empty()) return(nullptr);
			int gy = (int)floor((grid->Top - lat) / grid->Cell);
			if (gy < 0 || gy >= grid->Height) return(nullptr);
			return(grid->Cells.data() + (size_t)gy * grid->Width);
		};
		uint8_t const * old_row = grid_row(job.Was);
		uint8_t const * new_row = grid_row(job.Now);
		bool any_row = old_row != nullptr || new_row != nullptr;
		double dlat = lat - job.OriginLat;
		for (int column = 0; column < job.Width; column++, u += du) {
			if (column < in0 || column >= in1) {
				out[column] = job.Outside;
				continue;
			}
			int land = 0;
			int ink = 0;
			if (has_mask) {
				uint16_t const m = mask_row[column];
				land = m & 0xFF;
				ink = m >> 8;
			} else if (vector_build) {
				land = cover_row[column];
				ink = stroke_row[column];
			} else {
				uint32_t x0 = (u >> 16) & mask;
				uint32_t x1 = (x0 + 1) & mask;
				int fx = (u >> 8) & 0xFF;
				uint8_t const * a = r0 + x0 * 2;
				uint8_t const * b = r0 + x1 * 2;
				uint8_t const * c = r1 + x0 * 2;
				uint8_t const * d = r1 + x1 * 2;
				land = (((a[0] * (256 - fx) + b[0] * fx) * (256 - fy)) + ((c[0] * (256 - fx) + d[0] * fx) * fy)) >> 16;
				ink = (((a[1] * (256 - fx) + b[1] * fx) * (256 - fy)) + ((c[1] * (256 - fx) + d[1] * fx) * fy)) >> 16;
			}
			int rgb[3];
			bool const use_sat = job.Clear && job.Sat != nullptr && job.SatW > 0 && job.SatH > 0;
			if (use_sat) {
				double const lon_deg = equal != nullptr
					? (equal->Lon0 + row_dlon * (column + 0.5))
					: (job.LonLeft + row_dlon * (column + 0.5));
				double const su = fmod(fmod((lon_deg + 180.0) / 360.0, 1.0) + 1.0, 1.0) * job.SatW - 0.5;
				double const sv = std::clamp((90.0 - lat) / 180.0 * job.SatH - 0.5, 0.0, (double)(job.SatH - 1));
				int const sx0 = ((int)floor(su) % job.SatW + job.SatW) % job.SatW;
				int const sx1 = (sx0 + 1) % job.SatW;
				int const sy0 = std::clamp((int)floor(sv), 0, job.SatH - 1);
				int const sy1 = std::min(sy0 + 1, job.SatH - 1);
				float const sfx = (float)(su - floor(su));
				float const sfy = (float)(sv - floor(sv));
				auto tap = [&](int x, int y, float (&o)[4]) {
					uint32_t const p = job.Sat[(size_t)y * job.SatW + x];
					o[0] = ((p >> 16) & 0xFF) / 255.0f;
					o[1] = ((p >> 8) & 0xFF) / 255.0f;
					o[2] = (p & 0xFF) / 255.0f;
					o[3] = ((p >> 24) & 0xFF) / 255.0f;
				};
				float p00[4], p10[4], p01[4], p11[4], sat[4];
				tap(sx0, sy0, p00); tap(sx1, sy0, p10); tap(sx0, sy1, p01); tap(sx1, sy1, p11);
				for (int k = 0; k < 4; k++) {
					sat[k] = (p00[k] * (1.0f - sfx) + p10[k] * sfx) * (1.0f - sfy) + (p01[k] * (1.0f - sfx) + p11[k] * sfx) * sfy;
				}
				float const l = sat[0] * 0.256f + sat[1] * 0.635f + sat[2] * 0.109f;
				float const altitude = powf(std::clamp((l - 0.021f) / 0.96f, 0.0f, 1.0f), 0.7f);
				float const negative = 1.0f - altitude;
				float const landW = land / 255.0f;
				float const coast = 4.0f * landW * (1.0f - landW);
				float const dry = std::clamp((sat[0] - sat[2] - 0.028f) / (0.184f - 0.028f), 0.0f, 1.0f);
				float const snow_raw = std::clamp((l - 0.39f) / (0.72f - 0.39f), 0.0f, 1.0f) * (1.0f - std::clamp((fabsf(sat[0] - sat[2]) - 0.055f) / (0.22f - 0.055f), 0.0f, 1.0f));
				float const frost = std::clamp(((float)fabs(lat) - 56.0f) / 20.0f, 0.0f, 1.0f) * 0.84f;
				float const snow = std::max(snow_raw, frost);
				float fc[3];
				if (!job.IsNod) {
					float const plains[3] = { 0.018f + l * 0.62f, 0.091f + l * 1.15f, 0.065f + l * 0.79f };
					float const desert[3] = { 0.134f + l * 1.14f, 0.046f + l * 0.755f, 0.012f + l * 0.53f };
					float const ice[3] = { 0.035f + l * 0.87f, 0.062f + l * 0.89f, 0.092f + l * 0.91f };
					float const sea[3] = { 0.018f + 0.41f * coast * 0.25f, 0.052f + 0.71f * coast * 0.25f, 0.127f + 0.86f * coast * 0.25f };
					float const phos[3] = { 0.59f, 0.79f, 1.0f };
					for (int k = 0; k < 3; k++) {
						float const rel = (plains[k] * (1.0f - dry) + desert[k] * dry) * (1.0f - snow) + ice[k] * snow;
						fc[k] = (sea[k] * (1.0f - landW) + rel * landW) * 0.86f + phos[k] * coast * 0.31f;
					}
				} else {
					float const red_land[3] = { 0.17f + negative * 0.83f, 0.008f + negative * 0.157f, 0.013f + negative * 0.051f };
					float const hot = std::clamp((negative - 0.71f) / (0.97f - 0.71f), 0.0f, 1.0f);
					float const sea[3] = { 0.053f, 0.009f, 0.008f };
					float const phos[3] = { 1.0f, 0.68f, 0.265f };
					float const amb[3] = { 1.0f, 0.62f, 0.15f };
					for (int k = 0; k < 3; k++) {
						float const rel = red_land[k] * (1.0f - hot) + amb[k] * hot;
						fc[k] = (sea[k] * (1.0f - landW) + rel * landW) * 0.86f + phos[k] * coast * 0.51f;
					}
				}
				if (sat[3] > 0.01f) {
					float const core = std::clamp((sat[3] - 0.52f) / 0.48f, 0.0f, 1.0f);
					float const tib_k = landW * 0.20f * std::min(1.0f, 1.33f * sat[3]);
					float const crys[3] = {
						(0.025f * (1.0f - core) + 0.69f * core) * (0.77f + 0.37f * negative),
						(0.81f * (1.0f - core) + 1.0f * core) * (0.77f + 0.37f * negative),
						(0.31f * (1.0f - core) + 0.30f * core) * (0.77f + 0.37f * negative)
					};
					for (int k = 0; k < 3; k++) fc[k] = fc[k] * (1.0f - tib_k) + crys[k] * tib_k;
				}
				for (int k = 0; k < 3; k++) rgb[k] = std::clamp((int)(fc[k] * 255.0f + 0.5f), 0, 255);
			} else {
				for (int k = 0; k < 3; k++) {
					rgb[k] = job.Ocean[k] + (((job.Land[k] - job.Ocean[k]) * land) >> 8);
				}
			}
			if (any_row) {
				double along = row_dlon * (column + 0.5);
				int was = 0;
				int now = 0;
				if (old_row != nullptr) {
					int cell = (int)floor(Geo_Grid_Offset(was_left + along) / job.Was->Cell);
					if (cell >= 0 && cell < job.Was->Width) was = old_row[cell];
				}
				if (new_row != nullptr) {
					int cell = (int)floor(Geo_Grid_Offset(now_left + along) / job.Now->Cell);
					if (cell >= 0 && cell < job.Now->Width) now = new_row[cell];
				}
				{
					if (was != 0 || now != 0) {
						int blend = 256;
						if (was != now && job.Radius < 1e8) {
							double dlon = (origin_left + along) * job.OriginCos;
							double distance = sqrt(dlon * dlon + dlat * dlat);
							blend = (int)std::clamp((job.Radius - distance) / job.Band * 256.0, 0.0, 256.0);
						}
						int after[3] = {rgb[0], rgb[1], rgb[2]};
						Hold_Tint(now, after, column, row, job, land);
						if (blend < 256) {
							int before[3] = {rgb[0], rgb[1], rgb[2]};
							Hold_Tint(was, before, column, row, job, land);
							for (int k = 0; k < 3; k++) rgb[k] = Mix_Channel(before[k], after[k], blend);
						} else {
							rgb[0] = after[0]; rgb[1] = after[1]; rgb[2] = after[2];
						}
					}
				}
			}
			for (int k = 0; k < 3; k++) {
				rgb[k] = rgb[k] + (((job.Ink[k] - rgb[k]) * ink) >> 8);
			}
			if (job.Clear) {
				if (job.Sat != nullptr && job.SatW > 0 && job.SatH > 0) {
					// Premultiply gently over sea so satellite ocean tint reads while holotable lattice stays visible.
					unsigned const a = (unsigned)std::clamp(std::max({104 + (land * 136) / 255, ink, rgb[0], rgb[1], rgb[2]}), 0, 255);
					int const pr = (rgb[0] * (int)a) / 255;
					int const pg = (rgb[1] * (int)a) / 255;
					int const pb = (rgb[2] * (int)a) / 255;
					out[column] = (a << 24) | (pr << 16) | (pg << 8) | pb;
					continue;
				}
				// Mixed over a black sea, the colour is already premultiplied by what covers the pixel.
				unsigned const a = (unsigned)std::max({land, ink, rgb[0], rgb[1], rgb[2]});
				out[column] = (a << 24) | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
				continue;
			}
			out[column] = 0xFF000000u | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
		}
	}
}

}


/// <summary>
/// Puts the vector Earth in view into device pixels for this frame, at the level of detail the
/// zoom needs: half a pixel of error or less. Rings and lines are moved a whole turn east or
/// west to lie nearest the camera; Natural Earth already splits them at the antimeridian.
/// </summary>
void EarthViewClass::Build_Vector_Frame(CameraType const & camera, int width, int height, double scale, double offx, double offy)
{
	FrameEdges.clear();
	FrameSegs.clear();
	if (Vec.Lods.empty()) return;

	double sx = camera.Zoom_X() * scale;
	double sy = camera.Zoom * scale;
	double ox = offx + ANCHOR_X * scale;
	double oy = offy + ANCHOR_Y * scale;
	double margin = 4.0 / std::min(sx, sy);
	double lon_a = camera.Lon + (0.0 - ox) / sx - margin;
	double lon_b = camera.Lon + (width - ox) / sx + margin;
	double lat_top = camera.Lat + oy / sy + margin;
	double lat_bottom = camera.Lat - (height - oy) / sy - margin;

	double tolerance = 0.5 / sx;
	size_t pick = 0;
	for (size_t index = 0; index < Vec.Lods.size(); index++) {
		if (Vec.Lods[index].Tolerance <= tolerance) pick = index;
	}
	VecLodType const & lod = Vec.Lods[pick];
	float const * points = Vec.Points.data();
	float const fw = (float)width;
	float const fh = (float)height;

	for (VecLayerType const & layer : lod.Layers) {
		bool fill = layer.Kind == 0;
		for (VecItemType const & item : layer.Items) {
			if (item.LatMax < lat_bottom || item.LatMin > lat_top) continue;
			double centre = (item.LonMin + item.LonMax) * 0.5 - camera.Lon;
			double shift = Wrap180(centre) - centre;
			if (item.LonMin + shift > lon_b || item.LonMax + shift < lon_a) continue;

			float const * p = points + (size_t)item.First * 2;
			uint32_t count = item.Count;
			float px = 0.0f;
			float py = 0.0f;
			float fx = 0.0f;
			float fy = 0.0f;
			for (uint32_t i = 0; i <= count; i++) {
				if (i == count && !fill) break;
				uint32_t k = i == count ? 0 : i;
				float x = (float)(ox + (p[k * 2 + 1] - camera.Lon + shift) * sx);
				float y = (float)(oy - (p[k * 2] - camera.Lat) * sy);
				if (i == 0) {
					fx = x; fy = y;
				} else {
					bool visible_y = !((py < -4.0f && y < -4.0f) || (py > fh + 4.0f && y > fh + 4.0f));
					if (fill && visible_y && py != y) {
						EdgeType edge = py < y ? EdgeType{px, py, x, y} : EdgeType{x, y, px, py};
						FrameEdges.push_back(edge);
					}
					if (visible_y && !((px < -4.0f && x < -4.0f) || (px > fw + 4.0f && x > fw + 4.0f))) {
						FrameSegs.push_back({px, py, x, y, std::min(py, y), std::max(py, y), layer.Ink});
					}
				}
				px = x;
				py = y;
			}
			(void)fx; (void)fy;
		}
	}
}


/// <summary>
/// Build_Vector_Frame for Equal Earth. A point's plane height and east-west factor depend on its latitude only and are
/// worked out once per point of the file. Each item is moved a whole turn to lie nearest the central meridian; one
/// that crosses the world's edge meridian is drawn on both sides, and Draw_Earth_Rows masks what lies outside.
/// </summary>
void EarthViewClass::Build_Vector_Frame_Equal(CameraType const & camera, int width, int height, double scale, double offx, double offy)
{
	FrameEdges.clear();
	FrameSegs.clear();
	if (Vec.Lods.empty()) return;
	size_t const total = Vec.Points.size() / 2;
	if (VecY.size() != total) {
		VecY.resize(total);
		VecK.resize(total);
		for (size_t i = 0; i < total; i++) {
			double t = EqualEarth::Theta(Vec.Points[i * 2]);
			VecY[i] = (float)EqualEarth::Y_Of(t);
			VecK[i] = (float)(EqualEarth::K_Of(t) * EqualEarth::DEGREE);
		}
	}
	EqualFrameType const f = Equal_Frame(camera);
	double const s = f.S * scale;
	double const ox = offx + ANCHOR_X * scale - f.Xc * s;
	double const oy = offy + ANCHOR_Y * scale + f.Yc * s;

	// Half a device pixel of error or less along the camera's parallel, as Build_Vector_Frame.
	double const tolerance = 0.5 / (s * EqualEarth::K_Of(EqualEarth::Theta(camera.Lat)) * EqualEarth::DEGREE);
	size_t pick = 0;
	for (size_t index = 0; index < Vec.Lods.size(); index++) {
		if (Vec.Lods[index].Tolerance <= tolerance) pick = index;
	}
	VecLodType const & lod = Vec.Lods[pick];
	float const * points = Vec.Points.data();
	float const fw = (float)width;
	float const fh = (float)height;

	for (VecLayerType const & layer : lod.Layers) {
		bool fill = layer.Kind == 0;
		for (VecItemType const & item : layer.Items) {
			// Rows: the item's latitudes as plane heights.
			double const t0 = EqualEarth::Theta(item.LatMin);
			double const t1 = EqualEarth::Theta(item.LatMax);
			double const sy0 = oy - EqualEarth::Y_Of(t1) * s;
			double const sy1 = oy - EqualEarth::Y_Of(t0) * s;
			if (sy1 < -4.0 || sy0 > fh + 4.0) continue;
			// Columns: K is largest on the parallel nearest the equator and smallest at the item's far latitude.
			double const kfar = std::min(EqualEarth::K_Of(t0), EqualEarth::K_Of(t1)) * EqualEarth::DEGREE;
			double const knear = (item.LatMin <= 0.0 && item.LatMax >= 0.0 ? EqualEarth::K_Of(0.0)
				: std::max(EqualEarth::K_Of(t0), EqualEarth::K_Of(t1))) * EqualEarth::DEGREE;
			double centre = (item.LonMin + item.LonMax) * 0.5 - f.LonC;
			double const shift = Wrap180(centre) - centre;
			double const lo = item.LonMin - f.LonC + shift;
			double const hi = item.LonMax - f.LonC + shift;
			double shifts[2] = {shift, 0.0};
			int copies = 1;
			if (lo < -180.0) {shifts[1] = shift + 360.0; copies = 2;}
			else if (hi > 180.0) {shifts[1] = shift - 360.0; copies = 2;}
			for (int copy = 0; copy < copies; copy++) {
				double const a = lo + shifts[copy] - shift;
				double const b = hi + shifts[copy] - shift;
				double const xa = ox + std::min(a * knear, a * kfar) * s;
				double const xb = ox + std::max(b * knear, b * kfar) * s;
				if (xb < -4.0 || xa > fw + 4.0) continue;
				double const sh = shifts[copy] - f.LonC;
				uint32_t const first = item.First;
				uint32_t const count = item.Count;
				float px = 0.0f;
				float py = 0.0f;
				for (uint32_t i = 0; i <= count; i++) {
					if (i == count && !fill) break;
					uint32_t k = i == count ? 0 : i;
					size_t at = (size_t)first + k;
					float x = (float)(ox + VecK[at] * (points[at * 2 + 1] + sh) * s);
					float y = (float)(oy - VecY[at] * s);
					if (i > 0) {
						bool visible_y = !((py < -4.0f && y < -4.0f) || (py > fh + 4.0f && y > fh + 4.0f));
						if (fill && visible_y && py != y) {
							EdgeType edge = py < y ? EdgeType{px, py, x, y} : EdgeType{x, y, px, py};
							FrameEdges.push_back(edge);
						}
						if (visible_y && !((px < -4.0f && x < -4.0f) || (px > fw + 4.0f && x > fw + 4.0f))) {
							FrameSegs.push_back({px, py, x, y, std::min(py, y), std::max(py, y), layer.Ink});
						}
					}
					px = x;
					py = y;
				}
			}
		}
	}
}


/// <summary>
/// Draws the Earth for the camera straight into the canvas, at the display's own resolution.
/// The picture is resampled only when the camera has moved; a still view is copied in.
/// </summary>
void EarthViewClass::Draw_Earth(ShellCanvasClass & canvas, CameraType const & camera, double radius)
{
	int width = canvas.Get_Width();
	int height = canvas.Get_Height();
	if (!HaveEarth || width <= 0 || height <= 0) return;
	canvas.Sync();

	size_t count = (size_t)width * height;
	int chosen = -1;
	int hovered = -1;
	double origin_lat = 0.0;
	double origin_lon = 0.0;
	Earth_Focus(chosen, hovered, origin_lat, origin_lon);
	// On the holotable (a skinned page) the Earth is drawn in the scheme's colours over the lattice.
	bool const clear = Holo_Drawing(canvas);
	bool const is_nod = clear && Holo_Page_Nod();
	if (EarthFrame.size() != count || EarthWidth != width || EarthHeight != height || EarthCamera != camera
			|| EarthRadius != radius || EarthSelected != chosen || EarthHover != hovered || EarthClear != clear || EarthNod != is_nod) {
		EarthFrame.resize(count);
		EarthWidth = width;
		EarthHeight = height;
		EarthCamera = camera;
		EarthRadius = radius;
		EarthSelected = chosen;
		EarthHover = hovered;
		EarthClear = clear;
		EarthNod = is_nod;

		// The same fit to the display as the screen's own layout.
		double scale = std::min(width / (double)SHELL_DESIGN_WIDTH, height / (double)SHELL_DESIGN_HEIGHT);
		double offx = (width - SHELL_DESIGN_WIDTH * scale) / 2.0;
		double offy = (height - SHELL_DESIGN_HEIGHT * scale) / 2.0;

		// Degrees per device pixel, east-west and north-south.
		double dlon = 1.0 / (camera.Zoom_X() * scale);
		double dlat = 1.0 / (camera.Zoom * scale);
		double lon0 = camera.Lon + ((0.0 - offx) / scale - ANCHOR_X) / camera.Zoom_X();
		double lat0 = camera.Lat - ((0.0 - offy) / scale - ANCHOR_Y) / camera.Zoom;

		EqualFrameType const f = EqualMode != 0 ? Equal_Frame(camera) : EqualFrameType{};
		if (EqualMode != 0) {
			// The east-west step at the camera's own parallel picks the texture level.
			dlon = 1.0 / (scale * f.S * EqualEarth::K_Of(EqualEarth::Theta(camera.Lat)) * EqualEarth::DEGREE);
		}
		double texels = dlon * Full.Width / 360.0;
		EarthLevelType const & level = texels > 1.6 ? Half : Full;
		double tpd = level.Width / 360.0;
		double u0 = (Wrap180(lon0) + 180.0) * tpd;
		double cycle = (double)level.Width * 65536.0;
		double fixed = cycle > 0.0 ? fmod(u0 * 65536.0, cycle) : 0.0;
		if (fixed < 0.0) fixed += cycle;

		EarthJobType job;
		job.Level = &level;
		job.Pixels = EarthFrame.data();
		job.Width = width;
		job.U0 = (uint32_t)fixed;
		job.DU = (uint32_t)(dlon * tpd * 65536.0);
		job.V0 = (90.0 - lat0) * (level.Height / 180.0);
		job.DV = dlat * (level.Height / 180.0);

		// The ground is neutral, as the v2 style keeps the side's colour for what matters:
		// sea near black, land a little lifted, coasts and borders in a cool grey.
		int const ocean[3] = {6, 8, 10};
		int const land[3] = {21, 25, 30};
		int const ink[3] = {104, 116, 130};
		memcpy(job.Ocean, ocean, sizeof(ocean));
		memcpy(job.Land, land, sizeof(land));
		memcpy(job.Ink, ink, sizeof(ink));
		// Amber for GDI, red for Nod, the screen's hatching for a region on offer (Earth_Target_Ink): the flat palette's,
		// or on the holotable the holotable palette's (GDI amber, decision 19).
		auto put = [](int * out, unsigned rgb) {out[0] = (rgb >> 16) & 0xFF; out[1] = (rgb >> 8) & 0xFF; out[2] = rgb & 0xFF;};
		job.Clear = clear;
		job.IsNod = is_nod;
		job.Sat = Sat.empty() ? nullptr : Sat.data();
		job.SatW = SatW;
		job.SatH = SatH;
		job.LonLeft = lon0;
		if (clear) {
			HoloPaletteType const & pal = Holo_Palette(is_nod);
			put(job.Ocean, 0x000000);
			put(job.Gdi, pal.Gdi);
			put(job.Nod, pal.Red);
			put(job.Target, Earth_Target_Ink(true, pal));
		} else {
			put(job.Gdi, SHELL_AMBER);
			put(job.Nod, SHELL_RED);
			put(job.Target, Earth_Target_Ink(false, Holo_Palette(false)));
		}

		job.Was = Territory.Any && radius < 1e8 ? &Territory.Old : nullptr;
		job.Now = Territory.Any ? &Territory.New : nullptr;
		job.LatTop = lat0;
		job.DLat = dlat;
		job.DLon = dlon;
		job.WasLeft = Wrap180(lon0 - Territory.Old.Left);
		job.NowLeft = Wrap180(lon0 - Territory.New.Left);
		job.OriginLat = origin_lat;
		job.OriginLeft = Wrap180(lon0 - origin_lon);
		job.OriginCos = cos(job.OriginLat * DEG);
		job.Radius = radius;
		job.Band = 2.5;
		job.Chosen = chosen;
		job.Hovered = hovered;
		job.Period = std::max(6, (int)(18.0 * scale + 0.5));
		job.Edges = nullptr;
		job.Segs = nullptr;
		job.HalfWidth = 0.5f * (float)std::max(1.0, 1.35 * scale);
		job.Rows = nullptr;
		job.OriginLon = origin_lon;
		job.WasLon = Territory.Old.Left;
		job.NowLon = Territory.New.Left;
		job.Outside = clear ? 0u : 0xFF000000u | 0x020203u;

		if (EqualMode != 0) {
			// Parallels are straight in Equal Earth: each device row has one latitude, and longitude runs linearly
			// along it between the world's edges at +/-K pi.
			Rows.resize(height);
			double const ymax = EqualEarth::Y_Max();
			for (int row = 0; row < height; row++) {
				EarthRowType & r = Rows[row];
				double const y = f.Yc + (ANCHOR_Y - (row + 0.5 - offy) / scale) / f.S;
				if (fabs(y) >= ymax) {
					r = EarthRowType{y > 0.0 ? 90.0 : -90.0, 0.0, 0.0, 0, 0};
					continue;
				}
				double const t = EqualEarth::Theta_From_Y(y);
				double const k = EqualEarth::K_Of(t) * EqualEarth::DEGREE;
				r.Lat = EqualEarth::Lat_From_Theta(t);
				r.Lon0 = f.LonC + (f.Xc + ((0.0 - offx) / scale - ANCHOR_X) / f.S) / k;
				r.DLon = 1.0 / (scale * f.S * k);
				double const edge = EqualEarth::K_Of(t) * EqualEarth::PI;
				double const xl = offx + (ANCHOR_X + (-edge - f.Xc) * f.S) * scale;
				double const xr = offx + (ANCHOR_X + (edge - f.Xc) * f.S) * scale;
				r.In0 = std::clamp((int)ceil(xl - 0.5), 0, width);
				r.In1 = std::clamp((int)floor(xr - 0.5) + 1, 0, width);
			}
			job.Rows = &Rows;
		}

		if (HaveVec) {
			bool const mask_valid = EarthMask.size() == count && EarthMaskWidth == width && EarthMaskHeight == height
				&& EarthMaskCamera == camera && EarthMaskEqual == EqualMode
				&& (EqualMode != 1 || EarthMaskMeridian == EqualMeridian);
			if (mask_valid) {
				job.Mask = EarthMask.data();
				job.WriteMask = false;
			} else {
				if (EqualMode != 0) {
					Build_Vector_Frame_Equal(camera, width, height, scale, offx, offy);
				} else {
					Build_Vector_Frame(camera, width, height, scale, offx, offy);
				}
				EarthMask.resize(count);
				EarthMaskWidth = width;
				EarthMaskHeight = height;
				EarthMaskCamera = camera;
				EarthMaskEqual = EqualMode;
				EarthMaskMeridian = EqualMeridian;
				job.Edges = &FrameEdges;
				job.Segs = &FrameSegs;
				job.Mask = EarthMask.data();
				job.WriteMask = true;
			}
		}

		int threads = (int)std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
		std::vector<std::thread> workers;
		std::vector<EarthJobType> jobs(threads, job);
		for (int index = 0; index < threads; index++) {
			jobs[index].Row0 = height * index / threads;
			jobs[index].Row1 = height * (index + 1) / threads;
			if (index + 1 < threads) {
				workers.emplace_back(Draw_Earth_Rows, std::cref(jobs[index]));
			} else {
				Draw_Earth_Rows(jobs[index]);
			}
		}
		for (std::thread & worker : workers) worker.join();
	}

	if (clear) {
		// On the holotable only the map band holds the Earth: the head bar and the footer stand on the lattice as on
		// every other page (the page canvas starts clear).
		double const scale = std::min(width / (double)SHELL_DESIGN_WIDTH, height / (double)SHELL_DESIGN_HEIGHT);
		double const offy = (height - SHELL_DESIGN_HEIGHT * scale) / 2.0;
		int const top = std::clamp((int)std::lround(offy + MAP_TOP * scale), 0, height);
		int const bottom = std::clamp((int)std::lround(offy + MAP_BOTTOM * scale), top, height);
		memcpy(canvas.Get_Pixels() + (size_t)top * width, EarthFrame.data() + (size_t)top * width, (size_t)(bottom - top) * width * sizeof(uint32_t));
		return;
	}
	memcpy(canvas.Get_Pixels(), EarthFrame.data(), count * sizeof(uint32_t));
}


// The Equal Earth graticule: curved meridians labelled where they meet the bottom of the band, straight parallels
// between the world's edges labelled at the left margin, and the edge meridians as the world's outline.
void EarthViewClass::Draw_Graticule_Equal(ShellCanvasClass & canvas, CameraType const & camera)
{
	EqualFrameType const f = Equal_Frame(camera);
	double const step = camera.Zoom * 10.0 < 90.0 ? 30.0 : 10.0;
	bool const labels = camera.Zoom * step >= 160.0;
	auto px = [&](double lat, double east) {
		double x, y;
		EqualEarth::Forward(lat, east, x, y);
		return((float)(ANCHOR_X + (x - f.Xc) * f.S));
	};
	auto py = [&](double lat) {return((float)(ANCHOR_Y - (EqualEarth::Y_Of(EqualEarth::Theta(lat)) - f.Yc) * f.S));};

	// Every whole degree's X per radian and design height, once per drawing: a meridian's point is then a multiply
	// and an add (the same arithmetic as px and py, so the same points).
	double kof[181];
	float ys[181];
	for (int i = 0; i <= 180; i++) {
		double const t = EqualEarth::Theta(-90.0 + i);
		kof[i] = EqualEarth::K_Of(t);
		ys[i] = (float)(ANCHOR_Y - (EqualEarth::Y_Of(t) - f.Yc) * f.S);
	}
	auto mx = [&](int i, double east) {return((float)(ANCHOR_X + (kof[i] * east * EqualEarth::DEGREE - f.Xc) * f.S));};

	// What the canvas shows, in design units, with a margin. A line is drawn from the point before it enters that to
	// the point after it leaves it; a meridian wholly to one side is not drawn.
	double const cw = canvas.Get_Width();
	double const ch = canvas.Get_Height();
	double const cs = std::min(cw / SHELL_DESIGN_WIDTH, ch / SHELL_DESIGN_HEIGHT);
	double const cx = (cw - SHELL_DESIGN_WIDTH * cs) / 2.0;
	double const cy = (ch - SHELL_DESIGN_HEIGHT * cs) / 2.0;
	float const left = (float)(-cx / cs) - 8.0f;
	float const right = (float)((cw - cx) / cs) + 8.0f;
	float const top = (float)(-cy / cs) - 8.0f;
	float const bottom = (float)((ch - cy) / cs) + 8.0f;
	int lo = 0;
	while (lo <= 180 && ys[lo] > bottom) lo++;		// ys falls as the latitude rises.
	int hi = 180;
	while (hi >= 0 && ys[hi] < top) hi--;
	lo = std::max(lo - 1, 0);
	hi = std::min(hi + 1, 180);
	int const lo2 = lo - lo % 2;						// The meridians' points lie on even degrees.
	int const hi2 = std::min(hi + hi % 2, 180);

	// Where the meridians enter the band from the bottom, or the south pole line when that lies inside it.
	double label_lat = -90.0;
	if (labels) {
		for (double probe = -90.0; probe <= 90.0; probe += 0.5) {
			if (py(probe) <= MAP_BOTTOM - 40.0f) {label_lat = probe; break;}
		}
	}

	std::vector<float> line;
	double const first = ceil((f.LonC - 180.0) / step) * step;
	for (double lon = first; lon <= f.LonC + 180.0 + 1e-9; lon += step) {
		double const east = lon - f.LonC;
		line.clear();
		float xmin = 1e9f;
		float xmax = -1e9f;
		for (int i = lo2; i <= hi2; i += 2) {
			float const x = mx(i, east);
			line.push_back(x);
			line.push_back(ys[i]);
			xmin = std::min(xmin, x);
			xmax = std::max(xmax, x);
		}
		bool const zero = fabs(Wrap180(lon)) < 0.01;
		bool const major = fmod(fabs(Wrap180(lon)), 30.0) < 0.01;
		if (line.size() >= 4 && xmax >= left && xmin <= right) {
			canvas.Polyline(line.data(), (int)(line.size() / 2), 2.0f, zero ? SHELL_RULE2 : SHELL_RULE, zero ? 200 : (major ? 140 : 80));
		}
		if (labels) {
			float const x = px(label_lat, east);
			if (x > SHELL_MARGIN + 120.0f && x < LIST_X - 80.0f) {
				double const shown = Wrap180(lon);
				char text[32];
				snprintf(text, sizeof(text), "%d" SHELL_DEGREE "%s", (int)fabs(round(shown)), shown > 0.01 ? "E" : (shown < -0.01 ? "W" : ""));
				canvas.Fill(x + 2.0f, MAP_BOTTOM - 40.0f, canvas.Measure(text, SHELL_FONT_MONO, 18.0f, 0.1f) + 12.0f, 30.0f, SHELL_BLACK, 200);
				canvas.Text(x + 8.0f, MAP_BOTTOM - 36.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f, 170);
			}
		}
	}
	for (double lat = -90.0; lat <= 90.0; lat += step >= 30.0 ? 30.0 : 10.0) {
		float const y = py(lat);
		if (y < MAP_TOP || y > MAP_BOTTOM) continue;
		bool const pole = fabs(fabs(lat) - 90.0) < 0.01;
		bool const zero = fabs(lat) < 0.01;
		bool const major = fmod(fabs(lat), 30.0) < 0.01;
		canvas.Line(px(lat, -180.0), y, px(lat, 180.0), y, 2.0f, pole || zero ? SHELL_RULE2 : SHELL_RULE, pole ? 220 : (zero ? 200 : (major ? 140 : 80)));
		if (labels && !pole && y > MAP_TOP + 40.0f && y < MAP_BOTTOM - 60.0f) {
			char text[32];
			snprintf(text, sizeof(text), "%d" SHELL_DEGREE "%s", (int)fabs(round(lat)), lat > 0.01 ? "N" : (lat < -0.01 ? "S" : ""));
			canvas.Fill(SHELL_MARGIN - 6.0f, y - 34.0f, canvas.Measure(text, SHELL_FONT_MONO, 18.0f, 0.1f) + 12.0f, 30.0f, SHELL_BLACK, 200);
			canvas.Text(SHELL_MARGIN, y - 30.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f, 170);
		}
	}
	for (int side = -1; side <= 1; side += 2) {
		line.clear();
		float xmin = 1e9f;
		float xmax = -1e9f;
		for (int i = lo; i <= hi; i++) {
			float const x = mx(i, side * 180.0);
			line.push_back(x);
			line.push_back(ys[i]);
			xmin = std::min(xmin, x);
			xmax = std::max(xmax, x);
		}
		if (line.size() >= 4 && xmax >= left && xmin <= right) {
			canvas.Polyline(line.data(), (int)(line.size() / 2), 2.0f, SHELL_RULE2, 220);
		}
	}
}


void EarthViewClass::Draw_Graticule(ShellCanvasClass & canvas, CameraType const & camera)
{
	if (EqualMode != 0) {
		Draw_Graticule_Equal(canvas, camera);
		return;
	}
	double halfw = (ANCHOR_X + 200.0) / camera.Zoom_X();
	double halfw2 = (SHELL_DESIGN_WIDTH - ANCHOR_X + 200.0) / camera.Zoom_X();
	double step = camera.Zoom * 10.0 < 90.0 ? 30.0 : 10.0;
	bool labels = camera.Zoom * step >= 160.0;

	double first = floor((camera.Lon - halfw) / step) * step;
	for (double lon = first; lon <= camera.Lon + halfw2; lon += step) {
		float x = 0.0f;
		float y = 0.0f;
		Project(camera, 0.0, lon, x, y);
		bool major = fmod(fabs(Wrap180(lon)), 30.0) < 0.01;
		bool zero = fabs(Wrap180(lon)) < 0.01;
		canvas.Line(x, MAP_TOP, x, MAP_BOTTOM, 2.0f, zero ? SHELL_RULE2 : SHELL_RULE, zero ? 200 : (major ? 140 : 80));
		if (labels && x > SHELL_MARGIN + 120.0f && x < LIST_X - 80.0f) {
			double shown = Wrap180(lon);
			char text[32];
			snprintf(text, sizeof(text), "%d" SHELL_DEGREE "%s", (int)fabs(round(shown)), shown > 0.01 ? "E" : (shown < -0.01 ? "W" : ""));
			// A backing keeps coastlines and borders from running through the label.
			canvas.Fill(x + 2.0f, MAP_BOTTOM - 40.0f, canvas.Measure(text, SHELL_FONT_MONO, 18.0f, 0.1f) + 12.0f, 30.0f, SHELL_BLACK, 200);
			canvas.Text(x + 8.0f, MAP_BOTTOM - 36.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f, 170);
		}
	}

	for (double lat = -80.0; lat <= 80.0; lat += step >= 30.0 ? 30.0 : 10.0) {
		float x = 0.0f;
		float y = 0.0f;
		Project(camera, lat, camera.Lon, x, y);
		if (y < MAP_TOP || y > MAP_BOTTOM) continue;
		bool zero = fabs(lat) < 0.01;
		bool major = fmod(fabs(lat), 30.0) < 0.01;
		canvas.Line(0.0f, y, (float)SHELL_DESIGN_WIDTH, y, 2.0f, zero ? SHELL_RULE2 : SHELL_RULE, zero ? 200 : (major ? 140 : 80));
		if (labels && y > MAP_TOP + 40.0f && y < MAP_BOTTOM - 60.0f) {
			char text[32];
			snprintf(text, sizeof(text), "%d" SHELL_DEGREE "%s", (int)fabs(round(lat)), lat > 0.01 ? "N" : (lat < -0.01 ? "S" : ""));
			canvas.Fill(SHELL_MARGIN - 6.0f, y - 34.0f, canvas.Measure(text, SHELL_FONT_MONO, 18.0f, 0.1f) + 12.0f, 30.0f, SHELL_BLACK, 200);
			canvas.Text(SHELL_MARGIN, y - 30.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f, 170);
		}
	}
}


void MapSelectScreenClass::Draw_Arc(ShellCanvasClass & canvas, CameraType const & camera, PlaceType const & from, PlaceType const & to, float fraction, float thickness, unsigned rgb, int alpha)
{
	if (fraction <= 0.0f) return;
	int const steps = 32;
	std::vector<float> points;
	float lastx = 0.0f;
	for (int index = 0; index <= steps; index++) {
		double t = std::min(1.0, (double)fraction * (double)index / (double)steps);
		double lat = 0.0;
		double lon = 0.0;
		Slerp(from.Lat, from.Lon, to.Lat, to.Lon, t, lat, lon);
		float x = 0.0f;
		float y = 0.0f;
		Project(camera, lat, lon, x, y);

		// A path that crosses the edge of the map is broken there rather than drawn across.
		if (!points.empty() && fabs(x - lastx) > 180.0 * camera.Zoom_X()) {
			if (points.size() >= 4) canvas.Polyline(points.data(), (int)points.size() / 2, thickness, rgb, alpha);
			points.clear();
		}
		points.push_back(x);
		points.push_back(y);
		lastx = x;
	}
	if (points.size() >= 4) canvas.Polyline(points.data(), (int)points.size() / 2, thickness, rgb, alpha);
}


/// <summary>
/// Draws the edges of the held ground and the target regions over the Earth, once the sweep
/// has settled, and keeps the target regions' outlines on screen for the mouse to find.
/// </summary>
void MapSelectScreenClass::Draw_Borders(ShellCanvasClass & canvas, CameraType const & camera, DWORD elapsed)
{
	TargetShapes.assign(Choices.size(), {});
	if (NowGeo == nullptr) return;

	DWORD settle = HoldTime + FlightTime + PlotTime / 2;
	float appear = elapsed < settle ? 0.0f : std::min(1.0f, (elapsed - settle) / 400.0f);
	float pulse = 0.5f + 0.5f * (float)sin((GetTickCount() % 1600) / 1600.0 * 2.0 * PI);
	float wrap = (float)(180.0 * camera.Zoom_X());

	std::vector<float> points;
	for (GeoRingType const & ring : NowGeo->Rings) {
		int choice = -1;
		if (ring.Layer == 'T') {
			for (int index = 0; index < (int)Choices.size(); index++) {
				if (Choices[index].Key == ring.Key) choice = index;
			}
			if (choice < 0) continue;
		}

		points.clear();
		size_t count = ring.Points.size() / 2;
		float firstx = 0.0f;
		for (size_t i = 0; i < count; i++) {
			float x = 0.0f;
			float y = 0.0f;
			Project(camera, ring.Points[i * 2], ring.Points[i * 2 + 1], x, y);
			if (i == 0) firstx = x;
			// Keep a ring on one side of the date line.
			if (fabs(x - firstx) > wrap) x += x > firstx ? -2.0f * wrap : 2.0f * wrap;
			points.push_back(x);
			points.push_back(y);
		}
		if (choice >= 0) TargetShapes[choice].push_back(points);
		if (appear <= 0.0f) continue;

		if (ring.Layer == 'T') {
			bool chosen = choice == Selected;
			bool hover = choice == HoverTarget;
			float thick = chosen ? 6.0f : (hover ? 5.0f : 4.0f);
			int alpha = (int)((chosen ? 170 + 85 * pulse : (hover ? 240 : 190)) * appear);
			unsigned const target = Target_Ink(canvas);
			canvas.Polyline(points.data(), (int)count, thick, chosen ? SHELL_WHITE : target, alpha, true);
			if (chosen) canvas.Polyline(points.data(), (int)count, 3.0f, target, (int)(255 * appear), true);
		} else {
			unsigned rgb = ring.Layer == 'G' ? SHELL_AMBER : SHELL_RED;
			canvas.Polyline(points.data(), (int)count, 2.0f, rgb, (int)(150 * appear), true);
		}
	}
}


// Where a card over the map may lie: on the holotable inset cleanly inside the globe's frame.
static ShellTip::Box Map_Card_Bounds(bool holo)
{
	if (holo) {
		HoloDome::RectType const frame = HoloDome::Layout_Operations(1.0).Clip;
		return{(float)frame.X + 12.0f, (float)frame.Y + 12.0f, (float)frame.W - 24.0f, (float)frame.H - 24.0f};
	}
	return{SHELL_MARGIN, MAP_TOP + 12, LIST_X - 24 - SHELL_MARGIN, MAP_BOTTOM - MAP_TOP - 36};
}


static void Draw_Map_Tag(ShellCanvasClass & canvas, ShellTip::MapLabels & layout, float x, float y,
	float radius, std::string const & tag, std::string const & name, unsigned ink, int alpha)
{
	float const tw = canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20, 0.14f);
	float const w = name.empty() ? tw + 28 : std::max(tw, canvas.Measure(name.c_str(), SHELL_FONT_DISPLAY, 30, 0.06f)) + 56;
	ShellTip::Box box;
	if (!layout.Place({SHELL_MARGIN + 16, MAP_TOP + 12, LIST_X - SHELL_MARGIN - 46, MAP_BOTTOM - MAP_TOP - 24},
		x, y, std::max(88.0f, radius + 32), w, name.empty() ? 44.0f : 112.0f, box)) return;
	layout.Leader(canvas, box, x, y, ink, alpha);
	canvas.Fill(box.X, box.Y, w, box.H, SHELL_BLACK, alpha * (name.empty() ? 190 : 225) / 255);
	if (name.empty()) {
		canvas.Text(box.X + 14, box.Y + 12, tag.c_str(), SHELL_FONT_MONO, 20, ink, SHELL_ALIGN_LEFT, 0.14f, alpha);
	} else {
		canvas.Fill(box.X, box.Y, 8, box.H, ink, alpha);
		canvas.Text(box.X + 28, box.Y + 14, tag.c_str(), SHELL_FONT_MONO, 20, ink, SHELL_ALIGN_LEFT, 0.14f, alpha);
		canvas.Text(box.X + 28, box.Y + 50, name.c_str(), SHELL_FONT_DISPLAY, 30, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f, alpha);
	}
}


void MapSelectScreenClass::Draw_Markers(ShellCanvasClass & canvas, CameraType const & camera, DWORD elapsed)
{
	unsigned accent = GDI ? Dress.Accent : Holo_Palette(true).Amber;
	DWORD now = GetTickCount();
	float pulse = 0.5f + 0.5f * (float)sin((now % 1600) / 1600.0 * 2.0 * PI);

	FlatLabels.Markers.clear();
	FlatLabels.Labels.clear();
	// The way the campaign came.
	for (size_t index = 1; index < Trail.size(); index++) {
		Draw_Arc(canvas, camera, Trail[index - 1], Trail[index], 1.0f, 4.0f, accent, 150);
	}
	for (size_t index = 0; index < Trail.size(); index++) {
		float x = 0.0f;
		float y = 0.0f;
		if (!Project(camera, Trail[index].Lat, Trail[index].Lon, x, y)) continue;
		bool last = index + 1 == Trail.size();
		if (last) {
			canvas.Ellipse_Outline(x, y, 26.0f, 26.0f, 4.0f, SHELL_WHITE, 230);
			canvas.Ellipse(x, y, 9.0f, 9.0f, SHELL_WHITE);
			if (elapsed < HoldTime + FlightTime / 2) {
				// Where the campaign stands, named while the camera leaves it.
				std::string text = "COMPLETE " SHELL_DOT " " + Shell_Upper(Trail[index].Name.c_str());
				float w = canvas.Measure(text.c_str(), SHELL_FONT_MONO, 22.0f, 0.12f) + 40.0f;
				canvas.Fill(x + 44.0f, y - 30.0f, w, 60.0f, SHELL_BLACK, 210);
				canvas.Fill(x + 44.0f, y - 30.0f, 6.0f, 60.0f, SHELL_WHITE);
				canvas.Text(x + 66.0f, y - 12.0f, text.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
			}
		} else {
			float s = 9.0f;
			float diamond[] = {x, y - s, x + s, y, x, y + s, x - s, y};
			canvas.Polygon(diamond, 4, SHELL_SOFT, 220);
		}
	}

	if (Trail.empty()) return;
	PlaceType const & here = Trail.back();
	DWORD plot = HoldTime + FlightTime;

	// The courses plotted to each choice once the camera has arrived, then the markers.
	for (int index = 0; index < (int)Choices.size(); index++) {
		DWORD at = plot + 200 * (DWORD)index;
		if (elapsed < at) continue;
		float fraction = std::min(1.0f, (elapsed - at) / 420.0f);
		bool chosen = index == Selected && Landed;
		Draw_Arc(canvas, camera, here, Choices[index].Where, fraction, chosen ? 5.0f : 3.0f, chosen ? accent : SHELL_SOFT, chosen ? 235 : 120);
	}

	struct Spot {int Index; float X, Y, Radius; unsigned Ink; int Alpha;};
	std::vector<Spot> spots;
	for (int index = 0; index < (int)Choices.size(); index++) {
		DWORD at = plot + 200 * (DWORD)index;
		if (elapsed < at) continue;
		ChoiceType const & choice = Choices[index];
		float x = 0.0f;
		float y = 0.0f;
		if (!Project(camera, choice.Where.Lat, choice.Where.Lon, x, y)) continue;

		float appear = std::min(1.0f, (elapsed - at) / 300.0f);
		bool chosen = index == Selected;
		bool hover = Is_Hover(HIT_MARKER, index) || Is_Hover(HIT_CHOICE, index) || HoverTarget == index;
		unsigned ink = chosen ? accent : (hover ? SHELL_WHITE : SHELL_SOFT);

		// A reticle that closes in as it arrives, and breathes once it is the choice.
		float r = (chosen ? 34.0f + 8.0f * pulse : 26.0f) + (1.0f - appear) * 90.0f;
		int alpha = (int)(255 * appear);
		spots.push_back({index, x, y, r, ink, alpha});
		// The flat hit rect is 120 square. Include its corners as well as the animated ring.
		FlatLabels.Markers.push_back({x, y, std::max(85.0f, r + 28)});
	}
	for (bool active : {true, false}) {
		for (auto const & spot : spots) {
			if ((spot.Index == Selected) != active) continue;
			auto const & choice = Choices[spot.Index];
			Draw_Map_Tag(canvas, FlatLabels, spot.X, spot.Y, spot.Radius, choice.Code,
				active && Landed ? Shell_Upper(choice.Where.Name.c_str()) : "", spot.Ink, spot.Alpha);
		}
	}
	for (auto const & spot : spots) {
		int const index = spot.Index, alpha = spot.Alpha;
		bool const chosen = index == Selected;
		float const x = spot.X, y = spot.Y, r = spot.Radius;
		unsigned const ink = spot.Ink;
		canvas.Ellipse_Outline(x, y, r, r, chosen ? 5.0f : 3.0f, ink, alpha);
		float tick = r + 18.0f;
		canvas.Line(x - tick, y, x - r + 6.0f, y, 3.0f, ink, alpha);
		canvas.Line(x + r - 6.0f, y, x + tick, y, 3.0f, ink, alpha);
		canvas.Line(x, y - tick, x, y - r + 6.0f, 3.0f, ink, alpha);
		canvas.Line(x, y + r - 6.0f, x, y + tick, 3.0f, ink, alpha);
		canvas.Ellipse(x, y, chosen ? 9.0f : 7.0f, chosen ? 9.0f : 7.0f, ink, alpha);
		Hit(x - 60.0f, y - 60.0f, 120.0f, 120.0f, HIT_MARKER, index);
	}
}


void MapSelectScreenClass::Layout_Brief(ShellCanvasClass & canvas)
{
	if (Focus == BriefFocus || Focus < 0 || Focus >= (int)Choices.size()) return;
	BriefFocus = Focus;
	auto const & text = Choices[Focus].Brief;
	float const wide = Map_Card_Bounds(Holo_Page()).W;
	for (int index = 0; index < BRIEF_CARDS; index++) {
		BriefCardType & card = BriefCards[index];
		card.Width = index == BRIEF_WIDE ? wide : (index == BRIEF_HALF ? wide * 0.5f : LIST_W);
		card.Size = 30;
		card.Lead = 42;
		card.Lines = Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, card.Size, card.Width - 80);
		if (card.Lines.size() > 3) {
			card.Size = 25;
			card.Lead = 34;
			card.Lines = Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, card.Size, card.Width - 80);
		}
		card.Height = 104 + (float)card.Lines.size() * card.Lead;
	}
	BriefSpriteKey.clear();
}


/// <summary>
/// Finds the card a strip of the map where it covers no choice and no label: the whole width, else half of it, else
/// the foot of the panel on the right, where the list of past operations makes room.
/// </summary>
void MapSelectScreenClass::Place_Brief(ShellTip::MapLabels const & layout)
{
	if (BriefFocus < 0) return;
	int const before = BriefCard;
	ShellTip::Box const bounds = Map_Card_Bounds(Holo_Page());
	for (BriefCard = BRIEF_WIDE; BriefCard < BRIEF_PANEL; BriefCard++) {
		if (layout.Place_Card(bounds, BriefCards[BriefCard].Width, BriefCards[BriefCard].Height, BriefBox)) break;
	}
	if (BriefCard == BRIEF_PANEL) {
		float const panel_bottom = Holo_Page() ? 1900.0f : MAP_BOTTOM;
		BriefBox = {LIST_X, panel_bottom - BriefCards[BRIEF_PANEL].Height, LIST_W, BriefCards[BRIEF_PANEL].Height};
	}
	if ((before == BRIEF_PANEL) != (BriefCard == BRIEF_PANEL)) Dirty = true;
}


/// <summary>
/// The briefing line of the region in focus, typed in the faction colour as EVA or CABAL reads it,
/// in the panel along the bottom of the map. On the holotable, uses the WDT glass/crimson chrome and
/// exports the cursor rect for GPU rendering so sprite 14 never re-uploads once typing finishes.
/// </summary>
void MapSelectScreenClass::Draw_Brief(ShellCanvasClass & canvas, DWORD now)
{
	BriefCursorVisible = false;
	if (!Landed || Focus < 0 || Focus >= (int)Choices.size()) return;
	ChoiceType const & choice = Choices[Focus];
	if (choice.Brief.empty()) return;

	std::string const & text = choice.Brief;
	Layout_Brief(canvas);
	bool const holo = Holo_Page();
	if (!holo) Place_Brief(FlatLabels);
	BriefCardType const & card = BriefCards[BriefCard];
	float const x = BriefBox.X, y = BriefBox.Y, w = BriefBox.W, h = BriefBox.H;
	float const size = card.Size, lineh = card.Lead;
	auto const & lines = card.Lines;
	char const * voice = Dress.Voice;
	float const tagw = canvas.Measure(voice, SHELL_FONT_MONO, 22.0f, 0.16f) + 40.0f;

	unsigned teletext = SHELL_GREEN;
	unsigned cursor_col = SHELL_GREEN;
	if (holo) {
		bool const nod = !GDI;
		HoloPaletteType const & pal = Holo_Palette(nod);
		unsigned const bg = nod ? 0x0C0606u : 0x060A0Eu;
		unsigned const bar = nod ? pal.Red : HoloTour::Front_Ink(HoloTour::GDI);
		unsigned const badge_bg = nod ? 0xB8201Eu : pal.Gdi;
		unsigned const badge_ink = nod ? pal.White : pal.Ink;
		teletext = nod ? 0xF3E8DEu : 0x8DF5B6u;
		cursor_col = nod ? 0xFF5652u : 0x8DF5B6u;
		canvas.Fill(x, y, w, h, bg, 226);
		canvas.Fill(x, y, w, 2.0f, pal.Amber, 185);
		canvas.Fill(x, y + h - 2.0f, w, 2.0f, pal.Hair, 210);
		canvas.Fill(x, y, 8.0f, h, bar);
		canvas.Fill(x + 32.0f, y + 22.0f, tagw, 42.0f, badge_bg);
		canvas.Text(x + 52.0f, y + 31.0f, voice, SHELL_FONT_MONO, 22.0f, badge_ink, SHELL_ALIGN_LEFT, 0.16f);
	} else {
		unsigned const accent = GDI ? Dress.Accent : Holo_Palette(true).Red;
		teletext = GDI ? SHELL_GREEN : 0xF3E8DEu;
		cursor_col = GDI ? SHELL_GREEN : accent;
		canvas.Fill(x, y, w, h, SHELL_BLACK, 225);
		canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);
		canvas.Fill(x, y, 10.0f, h, accent);
		canvas.Fill(x + 34.0f, y + 22.0f, tagw, 44.0f, accent);
		canvas.Text(x + 54.0f, y + 32.0f, voice, SHELL_FONT_MONO, 22.0f, GDI ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.16f);
	}
	// No caption beside the voice: it repeated the focused row's code and name (menu stage 2, reading 67).

	// Typed at forty characters a second (20 Hz x 2 chars on holotable to halve sprite uploads), whole UTF-8 characters.
	DWORD const age = now >= FocusSince ? now - FocusSince : 0;
	size_t shown = holo ? (size_t)((age / 50) * 2) : (size_t)(age / 25);
	if (shown > text.size()) shown = text.size();
	while (shown < text.size() && ((unsigned char)text[shown] & 0xC0) == 0x80) shown++;
	bool const typing = shown < text.size();
	std::string const typed = text.substr(0, shown);

	// Lay the whole text out first, so lines do not jump as it types, then show what has been
	// typed of it.
	size_t used = 0;
	float const ty = y + 88.0f;
	int const fit = (int)lines.size();
	for (int index = 0; index < fit; index++) {
		std::string const & line = lines[index];
		size_t const at = typed.size() > used ? typed.size() - used : 0;
		std::string const part = line.substr(0, std::min(at, line.size()));
		float const pw = canvas.Text(x + 40.0f, ty + index * lineh, part.c_str(), SHELL_FONT_BODY, size, teletext);
		bool const cursor_here = typing ? (at <= line.size()) : (index + 1 == fit);
		if (cursor_here) {
			if (holo) {
				BriefCursorRect = {x + 44.0f + pw, ty + index * lineh + 4.0f, size * 0.55f, size};
				BriefCursorVisible = true;
				BriefCursorRgb = cursor_col;
			} else if ((now / 400) % 2 == 0 || typing) {
				canvas.Fill(x + 44.0f + pw, ty + index * lineh + 4.0f, size * 0.55f, size, cursor_col, 200);
			}
		}
		if (typing && at <= line.size()) break;
		used += line.size();
		while (used < text.size() && text[used] == ' ') used++;
	}
}


void MapSelectScreenClass::Draw_List(ShellCanvasClass & canvas, DWORD elapsed)
{
	float const top = SHELL_BODY_Y;
	float const bottom = Holo_Page() ? 1900.0f : MAP_BOTTOM;
	int const count = (int)Choices.size();
	DWORD const plot = HoldTime + FlightTime;

	if (Holo_Page()) {
		bool const nod = !GDI;
		HoloPaletteType const & pal = Holo_Palette(nod);
		unsigned const front_ink = HoloTour::Front_Ink(nod ? HoloTour::NOD : HoloTour::GDI);
		unsigned const side_ink = nod ? pal.Red : pal.Gdi;
		auto holo_panel = [&](float x, float y, float w, float h, char const * title, char const * right_meta = nullptr) {
			Motion_Panel(x, y, w, h);
			canvas.Fill(x, y, w, h, pal.Pr, 152);
			canvas.Fill(x, y, w, 2.0f, pal.Amber, 175);
			canvas.Fill(x, y + h - 2.0f, w, 2.0f, pal.Hair, 210);
			canvas.Fill(x + 2.0f, y + 66.0f, w - 4.0f, 2.0f, pal.Hair);
			std::string const upper = Shell_Upper(title);
			float meta_w = 0.0f;
			if (right_meta != nullptr && right_meta[0] != '\0') {
				meta_w = canvas.Measure(right_meta, SHELL_FONT_MONO, 18.0f, 0.12f) + 28.0f;
				canvas.Text(x + w - 28.0f, Holo_Css_Text(y + 22.0f, 18.0f), right_meta, SHELL_FONT_MONO, 18.0f, pal.Muted, SHELL_ALIGN_RIGHT, 0.12f);
			}
			Fit_Line(canvas, x + 28.0f, Holo_Css_Text(y + 2.0f + (64.0f - 30.0f) / 2.0f, 24.0f),
				w - 56.0f - meta_w, upper.c_str(), SHELL_FONT_DISPLAY, 24.0f, pal.White, SHELL_ALIGN_LEFT, 0.08f);
			return(y + 68.0f);
		};

		// Panel 1: Available targets in the WDT glass/focus-wash style.
		float const head_h = 68.0f;
		float const rowh = std::min(OpsMapDress::LIST_ROW_MAX, (bottom - top - head_h - 520.0f) / std::max(count, 1));
		float const listh = head_h + rowh * count + 8.0f;
		char list_head[48];
		if (count > 1) {
			snprintf(list_head, sizeof(list_head), "AVAILABLE TARGETS (%d)", count);
		} else {
			snprintf(list_head, sizeof(list_head), "NEXT TARGET");
		}
		float y = holo_panel(LIST_X, top, LIST_W, listh, list_head);
		for (int index = 0; index < count; index++) {
			ChoiceType const & choice = Choices[index];
			bool const shown = elapsed >= plot + 200 * (DWORD)index;
			bool const chosen = index == Selected;
			bool const hover = Is_Hover(HIT_CHOICE, index) || Is_Hover(HIT_MARKER, index) || HoverTarget == index;
			float const rx = LIST_X + 2.0f;
			float const rw = LIST_W - 4.0f;
			float const rh = rowh - 2.0f;
			unsigned code_ink = front_ink;
			unsigned place_ink = pal.Muted;
			if (chosen) {
				ShellFocusInkType const mark = Shell_Focus(canvas, rx, y, rw, rh, Holo_Focus_Palette(pal));
				code_ink = mark.Accent;
				place_ink = pal.Soft;
			} else {
				if (hover) canvas.Fill(rx, y, rw, rh, pal.White, 18);
				canvas.Fill(rx, y, 6.0f, rh, front_ink);
			}
			canvas.Fill(rx, y + rh, rw, 2.0f, pal.Hair);
			Hit(rx, y, rw, rowh, HIT_CHOICE, index);

			float const tx = rx + 32.0f;
			float const tw = rw - 60.0f;
			canvas.Text(tx, y + 18.0f, choice.Code.c_str(), SHELL_FONT_MONO, 21.0f, code_ink, SHELL_ALIGN_LEFT, 0.14f);
			std::string const where = shown ? Shell_Upper(choice.Where.Place.c_str()) : std::string();
			Fit_Line(canvas, tx + tw, y + 19.0f, tw - 140.0f, where.c_str(), SHELL_FONT_MONO, 19.0f, place_ink, SHELL_ALIGN_RIGHT, 0.12f);
			Marquee(canvas, tx, y + 56.0f, tw, Shell_Upper(choice.Where.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 32.0f,
				chosen || hover ? pal.White : pal.Soft, 0.05f);
			y += rowh;
		}

		// Panel 2: Campaign record / The Path So Far, newest first, leaving room for BRIEF_PANEL if needed.
		float const ly = top + listh + 24.0f;
		float lh = bottom - ly;
		if (Landed && BriefFocus >= 0 && BriefCard == BRIEF_PANEL && !Choices[BriefFocus].Brief.empty()) lh -= BriefBox.H + 24.0f;
		if (lh < 200.0f) return;
		char done_meta[32] = "";
		if (!Trail.empty()) {
			snprintf(done_meta, sizeof(done_meta), "%d COMPLETED", (int)Trail.size());
		}
		float ry = holo_panel(LIST_X, ly, LIST_W, lh, Dress.Log, done_meta) + 14.0f;
		if (Trail.empty()) {
			canvas.Text(LIST_X + 32.0f, ry + 16.0f, "INITIAL DEPLOYMENT", SHELL_FONT_MONO, 20.0f, pal.Muted, SHELL_ALIGN_LEFT, 0.14f);
			return;
		}
		float const step = 58.0f;
		int const fit = (int)((ly + lh - 16.0f - ry) / step);
		for (int index = 0; index < fit && index < (int)Trail.size(); index++) {
			if (index > 0) {
				canvas.Fill(LIST_X + 28.0f, ry - 6.0f, LIST_W - 56.0f, 2.0f, pal.Hair, 180);
			}
			PlaceType const & place = Trail[Trail.size() - 1 - index];
			float const rx = LIST_X + 32.0f;
			std::string const code = Mission_Code(place.Map);
			canvas.Fill(rx, ry + 14.0f, 12.0f, 12.0f, index == 0 ? side_ink : pal.Muted);
			canvas.Text(rx + 32.0f, ry + 7.0f, code.c_str(), SHELL_FONT_MONO, 19.0f, index == 0 ? pal.Soft : pal.Muted, SHELL_ALIGN_LEFT, 0.12f);
			float const place_room = 260.0f;
			float const namew = LIST_W - 64.0f - 108.0f - place_room - 24.0f;
			Fit_Line(canvas, rx + 108.0f, ry + 2.0f, namew, Shell_Upper(place.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 23.0f,
				index == 0 ? pal.White : pal.Soft, SHELL_ALIGN_LEFT, 0.05f);
			std::string const where = Shell_Upper(place.Place.c_str());
			Fit_Line(canvas, LIST_X + LIST_W - 32.0f, ry + 8.0f, place_room, where.c_str(), SHELL_FONT_MONO, 18.0f, pal.Muted, SHELL_ALIGN_RIGHT, 0.10f);
			ry += step;
		}
		return;
	}

	unsigned const accent = GDI ? Dress.Accent : Holo_Palette(true).Red;
	// The operations on offer (flat mode).
	float rowh = std::min(OpsMapDress::LIST_ROW_MAX, (bottom - top - 520.0f) / std::max(count, 1));
	float listh = rowh * count + 36.0f;
	Panel(canvas, LIST_X, top, LIST_W, listh);
	float y = top + 24.0f;
	for (int index = 0; index < count; index++) {
		ChoiceType const & choice = Choices[index];
		bool shown = elapsed >= plot + 200 * (DWORD)index;
		bool chosen = index == Selected;
		bool hover = Is_Hover(HIT_CHOICE, index) || Is_Hover(HIT_MARKER, index) || HoverTarget == index;
		float rx = LIST_X + 16.0f;
		float rw = LIST_W - 32.0f;
		float rh = rowh - 12.0f;
		if (chosen) {
			canvas.Fill(rx, y, rw, rh, SHELL_PANEL2);
			canvas.Fill(rx, y, 8.0f, rh, accent);
		} else if (hover) {
			canvas.Fill(rx, y, rw, rh, SHELL_PANEL2, 160);
		}
		if (hover) canvas.Frame(rx, y, rw, rh, 2.0f, SHELL_RULE2);
		Hit(rx, y, rw, rh, HIT_CHOICE, index);

		float tx = rx + 36.0f;
		float tw = rw - 64.0f;
		canvas.Text(tx, y + 18.0f, choice.Code.c_str(), SHELL_FONT_MONO, 22.0f, chosen ? accent : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string const where = shown ? Shell_Upper(choice.Where.Place.c_str()) : std::string();
		Fit_Line(canvas, tx + tw, y + 18.0f, tw - 160.0f, where.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		Marquee(canvas, tx, y + 58.0f, tw, Shell_Upper(choice.Where.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 34.0f, chosen ? SHELL_WHITE : SHELL_SOFT, 0.06f);
		y += rowh;
	}

	// The campaign so far, newest first, above the briefing where the map has no room for that.
	float ly = top + listh + 24.0f;
	float lh = bottom - ly;
	if (Landed && BriefFocus >= 0 && BriefCard == BRIEF_PANEL && !Choices[BriefFocus].Brief.empty()) lh -= BriefBox.H + 24.0f;
	if (lh < 200.0f) return;
	Panel(canvas, LIST_X, ly, LIST_W, lh);
	float ry = Panel_Head(canvas, LIST_X, ly, LIST_W, Dress.LogCode, Dress.Log, SHELL_SOFT) + 18.0f;
	int fit = (int)((ly + lh - 16.0f - ry) / 56.0f);
	for (int index = 0; index < fit && index < (int)Trail.size(); index++) {
		PlaceType const & place = Trail[Trail.size() - 1 - index];
		float rx = LIST_X + 36.0f;
		std::string code = Mission_Code(place.Map);
		canvas.Fill(rx, ry + 14.0f, 14.0f, 14.0f, index == 0 ? SHELL_WHITE : SHELL_MUTED);
		canvas.Text(rx + 36.0f, ry + 6.0f, code.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		float namew = LIST_W - 72.0f - 120.0f - 300.0f;
		Fit_Line(canvas, rx + 120.0f, ry, namew, Shell_Upper(place.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 24.0f, index == 0 ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
		std::string const where = Shell_Upper(place.Place.c_str());
		Fit_Line(canvas, LIST_X + LIST_W - 36.0f, ry + 6.0f, 290.0f, where.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		ry += 56.0f;
	}
}


void MapSelectScreenClass::Holo_Frame(double dt)
{
	if (!Holo_Page()) return;
	HoloShellClass & holo = HoloShellClass::Get();
	bool const nod = !GDI;
	DWORD const now = (TickNow != 0) ? TickNow : Start;
	DWORD const elapsed = now >= Start ? now - Start : 0;
	DWORD const plot = HoldTime + FlightTime;
	if (!UserAimed) {
		CameraType const cam = Camera_At(elapsed);
		holo.Aim(cam.Lat, cam.Lon);
	}
	holo.Set_Scheme_Theme(Holo_Page_Theme());
	holo.Set_Highlight(-1, -1);
	holo.Set_Pointer(MouseX, MouseY);
	holo.Step_Globe(dt, HoloDome::Layout_Operations(HoloZoom), true, nod, true);
	holo.Fill_Globe(-1, 1.0f, nod, false, true, false);

	// Instant GPU territory highlight on globe or sidebar hover (0 ms CPU, 0 bytes upload).
	int hov_idx = GlobeHover;
	if (hov_idx < 0) {
		for (int i = 0; i < (int)Choices.size(); ++i) {
			if (Is_Hover(HIT_CHOICE, i)) {
				hov_idx = i;
				break;
			}
		}
	}

	HoloHudType hud;
	hud.Menu = false;
	hud.Nod = nod;
	hud.CampaignStage = PathLabels.empty() ? "" : PathLabels.back();
	hud.CampaignNod = nod;
	hud.CampaignShowAllTargets = true;
	hud.CampaignTargetKey = (!Choices.empty() && Selected >= 0 && Selected < (int)Choices.size()) ? Choices[Selected].Key : -1;
	hud.CampaignHoverKey = (hov_idx >= 0 && hov_idx < (int)Choices.size()) ? Choices[hov_idx].Key : -1;
	// Active target already carries the full tactical reticle; skip redundant target pin overlap.
	hud.HasTargetPin = false;
	if (!Choices.empty() && Selected >= 0 && Selected < (int)Choices.size()) {
		hud.TargetLat = Choices[Selected].Where.Lat;
		hud.TargetLon = Choices[Selected].Where.Lon;
	}
	for (size_t i = 1; i < Trail.size(); ++i) {
		hud.CampaignArcs.push_back({Trail[i - 1].Lat, Trail[i - 1].Lon, Trail[i].Lat, Trail[i].Lon, 1.0f, false, true});
	}
	for (size_t i = 0; i < Trail.size(); ++i) {
		HoloHudType::CampaignMarkerType m;
		m.Lat = Trail[i].Lat;
		m.Lon = Trail[i].Lon;
		m.Past = true;
		m.Origin = (i + 1 == Trail.size());
		hud.CampaignMarkers.push_back(std::move(m));
	}
	if (!Trail.empty()) {
		PlaceType const & here = Trail.back();
		for (int index = 0; index < (int)Choices.size(); ++index) {
			DWORD const at = plot + 200 * (DWORD)index;
			if (elapsed < at) continue;
			float const frac = std::min(1.0f, (elapsed - at) / 420.0f);
			bool const chosen = (index == Selected && Landed);
			hud.CampaignArcs.push_back({here.Lat, here.Lon, Choices[index].Where.Lat, Choices[index].Where.Lon, frac, chosen, false});
		}
	}
	for (int index = 0; index < (int)Choices.size(); ++index) {
		DWORD const at = plot + 200 * (DWORD)index;
		if (elapsed < at) continue;
		ChoiceType const & choice = Choices[index];
		HoloHudType::CampaignMarkerType m;
		m.Lat = choice.Where.Lat;
		m.Lon = choice.Where.Lon;
		m.Appear = std::min(1.0f, (elapsed - at) / 300.0f);
		m.Active = (index == Selected);
		m.Hover = (index == HoverTarget || Is_Hover(HIT_CHOICE, index));
		m.Tag = choice.Code;
		if (m.Active && Landed) {
			m.Name = Shell_Upper(choice.Where.Name.c_str());
		}
		hud.CampaignMarkers.push_back(std::move(m));
	}
	holo.Draw_Hud(hud);

	if (Options.MenuScanlines) {
		HoloDrawType scan;
		scan.Kind = HOLO_DRAW_SCAN;
		HoloDome::RectType const frame = HoloDome::Layout_Operations(HoloZoom).Clip;
		scan.Rect = {(float)frame.X, (float)frame.Y, (float)frame.W, (float)frame.H};
		holo.Add_Draw(scan);
	}
	holo.Add_Page();

	// GPU busy beacon inside the static footer status ring while plotting (replaces 20 FPS full-page SHELL_ICON_BUSY redraws).
	if (!Landed && StatusIconX > 0.0f) {
		HoloPaletteType const & pal = Holo_Palette(nod);
		bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		float const phase = animate ? (float)(0.5 + 0.5 * std::sin(holo.Now() * 6.0)) : 0.75f;
		unsigned const dot_rgb = nod ? pal.Red : pal.Gdi;
		int const a_mid = std::clamp((int)std::lround((0.35f + 0.55f * phase) * 255.0f), 0, 255);
		float const r = 9.0f + 5.0f * phase;
		holo.Add_Radial(StatusIconX, StatusIconY, r, r, dot_rgb, 240, a_mid, 0.55f, 0, 1.0f);
	}

	// Typing briefing card rendered in GPU sprite slot 14 so Page stays cached at 0 ms;
	// blinking cursor is drawn directly on the GPU so sprite 14 never re-uploads once typing finishes.
	if (Landed && Focus >= 0 && Focus < (int)Choices.size() && !Choices[Focus].Brief.empty()) {
		if (Focus != BriefFocus) {
			ShellCanvasClass measure;
			if (measure.Resize(1, 1, true)) Layout_Brief(measure);
		}
		bool const settled = !GlobeDrag && holo.Globe_Settled();
		if (Focus == BriefFocus && !GlobeDrag && (Focus != BriefPlacedFocus || !BriefPlacedSettled || !settled)) {
			Place_Brief(holo.Hud_Labels());
			BriefPlacedFocus = Focus;
			BriefPlacedSettled = settled;
		}
		std::string const & text = Choices[Focus].Brief;
		DWORD const age = now >= FocusSince ? now - FocusSince : 0;
		size_t shown = (size_t)((age / 50) * 2);
		if (shown > text.size()) shown = text.size();
		while (shown < text.size() && ((unsigned char)text[shown] & 0xC0) == 0x80) shown++;
		bool const typing = shown < text.size();
		char bkey[96];
		snprintf(bkey, sizeof(bkey), "%d|%zu|%d|%d|%d", Focus, shown, BriefCard, (int)BriefBox.X, (int)BriefBox.Y);
		if (Focus == BriefFocus && (BriefSpriteKey != bkey || !holo.Has_Sprite(14))) {
			HoloRectType const brief_rect = {BriefBox.X - 2.0f, BriefBox.Y - 2.0f, BriefBox.W + 4.0f, BriefBox.H + 4.0f};
			ShellCanvasClass & sc = holo.Begin_Sprite(14, brief_rect);
			Draw_Brief(sc, now);
			holo.Commit_Sprite(14);
			BriefSpriteKey = bkey;
		}
		if (Focus == BriefFocus) {
			holo.Add_Sprite(14);
			bool const cursor_on = typing || (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL) || ((now / 450) % 2 == 0);
			if (BriefCursorVisible && cursor_on) {
				holo.Add_Fill(BriefCursorRect.X, BriefCursorRect.Y, BriefCursorRect.W, BriefCursorRect.H,
					0xCC000000u | (BriefCursorRgb & 0xFFFFFFu), 1.0f);
			}
		}
	}

	PageMarquees.Pass();
	Draw_Header_Emblem_Sprite();
}


void MapSelectScreenClass::Render(ShellCanvasClass & canvas)
{
	bool const holo = Holo_Page();
	DWORD const elapsed = GetTickCount() - Start;
	DWORD const plot = HoldTime + FlightTime;

	if (holo) {
		Layout_Brief(canvas);
		HoloDome::RectType const frame = HoloDome::Layout_Operations(HoloZoom).Clip;
		Hit((float)frame.X, (float)frame.Y, (float)frame.W, (float)frame.H, HIT_GLOBE, 0, HOLO_HIT_ZOOM);
	} else {
		CameraType const camera = Camera_At(elapsed);
		Draw_Earth(canvas, camera, Sweep_Radius(elapsed));
		Draw_Graticule(canvas, camera);
		canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
		Draw_Borders(canvas, camera, elapsed);
		Draw_Markers(canvas, camera, elapsed);
		canvas.Clear_Clip();
		Draw_Brief(canvas, GetTickCount());
		// The header and footer bands sit over the flat map, darkened so they read.
		Map_Bands(canvas);
	}

	// The campaign side's emblem with the title beside it; no code line under it and no tiles.
	Header_Emblem(canvas, Dress.Title, !GDI, nullptr, {});

	Draw_List(canvas, (holo && Landed) ? (plot + PlotTime) : elapsed);

	if (holo) {
		bool const nod = !GDI;
		HoloPaletteType const & pal = Holo_Palette(nod);
		float const fy = SHELL_FOOT_Y + 8.0f;
		float const fh = SHELL_FOOT_H;
		float const gap = 24.0f;
		auto holo_btn = [&](float x, float w, char const * label, int id, bool primary, bool enabled) {
			bool const hover = enabled && Is_Hover_Id(id);
			ShellFocusInkType mark = {pal.Ink, pal.InkSoft, hover ? Holo_Hi(pal, pal.Rule2) : pal.Rule};
			if (primary && enabled) {
				mark = Shell_Focus(canvas, x, fy, w, fh, Holo_Focus_Palette(pal), true);
				if (hover) mark.Border = mark.Accent;
			} else {
				canvas.Fill(x, fy, w, fh, 0x040708u, 168);
			}
			Shell_Focus_Frame(canvas, x, fy, w, fh, 2.0f, mark);
			unsigned const ink = !enabled ? pal.Muted : (primary ? mark.Ink : pal.White);
			PageMarquees.Line(canvas, x + 20.0f, Holo_Css_Text(fy + (fh - 26.0f * 1.25f) / 2.0f, 26.0f), w - 40.0f,
				label, SHELL_FONT_DISPLAY, 26.0f, HoloText::FLOOR_NAME, ink, 0.10f, SHELL_ALIGN_CENTER,
				enabled ? 255 : HOLO_DISABLED_ALPHA);
			if (enabled) Hit(x, fy, w, fh, id, 0, primary ? SHELL_HIT_BUTTON : (id == HIT_MENU ? SHELL_HIT_BACK : SHELL_HIT_BUTTON));
		};

		holo_btn(SHELL_MARGIN, SHELL_BACK_W, "MAIN MENU", HIT_MENU, false, true);
		float const sx = SHELL_MARGIN + SHELL_BACK_W + gap;
		float const bw = SHELL_CONTENT_W - SHELL_BACK_W - SHELL_SECOND_W - SHELL_MAIN_W - 3.0f * gap;
		canvas.Fill(sx, fy, bw, fh, 0x040708u, 172);
		canvas.Fill(sx, fy, bw, 2.0f, pal.Hair, 210);
		canvas.Fill(sx, fy + fh - 2.0f, bw, 2.0f, pal.Hair, 210);
		StatusIconX = sx + 50.0f;
		StatusIconY = fy + fh * 0.5f;
		// Static waiting ring while plotting (GPU pulse draws in Holo_Frame so Page stays cached at 0 ms).
		Icon(canvas, Landed ? SHELL_ICON_ONLINE : SHELL_ICON_WAITING, StatusIconX, StatusIconY, 15.0f,
			Landed ? pal.Green : pal.Muted);

		char number[2] = {};
		char const * key = nullptr;
		if (Is_Hover_Id(HIT_MENU)) key = "ESC";
		else if (Is_Hover_Id(HIT_CONFIRM)) key = "ENTER";
		else if (Is_Hover_Id(HIT_REPLAY)) key = "R";
		else if (UserAimed && Is_Hover_Id(HIT_GLOBE)) key = "O";
		else if (Is_Hover_Id(HIT_CHOICE)) {
			for (int i = 0; i < 9 && i < (int)Choices.size(); i++) {
				if (!Is_Hover(HIT_CHOICE, i)) continue;
				number[0] = (char)('1' + i);
				key = number;
				break;
			}
		}
		float keyw = 0.0f;
		float const ty = Holo_Css_Text(fy + (fh - 20.0f * 1.3f) / 2.0f, 20.0f);
		if (key != nullptr) {
			float const keytext = canvas.Measure(key, SHELL_FONT_MONO, 22.0f, 0.14f);
			keyw = keytext + 120.0f;
			canvas.Text(sx + bw - 32.0f, ty, key, SHELL_FONT_MONO, 22.0f, pal.White, SHELL_ALIGN_RIGHT, 0.14f);
			canvas.Text(sx + bw - 32.0f - keytext - 18.0f, ty, "KEY", SHELL_FONT_MONO, 20.0f, pal.Muted, SHELL_ALIGN_RIGHT, 0.14f);
		}
		std::string status;
		if (!Landed) {
			status = Dress.Plotting;
		} else if (!Choices.empty() && Selected >= 0 && Selected < (int)Choices.size()) {
			status = std::string("READY TO ") + Dress.Confirm + "  " SHELL_DOT "  " + Shell_Upper(Choices[Selected].Where.Name.c_str());
		} else {
			status = Dress.Ready;
		}
		Marquee(canvas, sx + 86.0f, ty, bw - 118.0f - keyw, status.c_str(), SHELL_FONT_MONO, 20.0f, pal.Soft, 0.16f);

		float const bx = sx + bw + gap;
		holo_btn(bx, SHELL_SECOND_W, "REPLAY", HIT_REPLAY, false, Landed);
		holo_btn(bx + SHELL_SECOND_W + gap, SHELL_MAIN_W, Landed ? Dress.Confirm : "SKIP", HIT_CONFIRM, true, !Choices.empty());
		return;
	}

	unsigned const accent = GDI ? Dress.Accent : Holo_Palette(true).Red;
	// The way out at the lower left, the status line, then replay and the go-ahead (flat mode).
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, SHELL_BACK_W, SHELL_FOOT_H, "MAIN MENU", HIT_MENU, 0, false, true);
	float const sx = SHELL_MARGIN + SHELL_BACK_W + 24.0f;
	float const bw = SHELL_CONTENT_W - SHELL_BACK_W - SHELL_SECOND_W - SHELL_MAIN_W - 3.0f * 24.0f;
	if (!Landed || Choices.size() > 1) {
		Panel(canvas, sx, SHELL_FOOT_Y, bw, SHELL_FOOT_H);
		Icon(canvas, Landed ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY, sx + 50.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 15.0f,
			!Landed ? accent : (GDI ? SHELL_GREEN : Holo_Palette(true).Green));
		Marquee(canvas, sx + 86.0f, SHELL_FOOT_Y + 40.0f, bw - 120.0f, Landed ? Dress.Ready : Dress.Plotting, SHELL_FONT_MONO, 22.0f, SHELL_SOFT, 0.14f);
	}
	float const bx = sx + bw + 24.0f;
	Button(canvas, bx, SHELL_FOOT_Y, SHELL_SECOND_W, SHELL_FOOT_H, "REPLAY", HIT_REPLAY, 0, false, Landed);
	Button(canvas, bx + SHELL_SECOND_W + 24.0f, SHELL_FOOT_Y, SHELL_MAIN_W, SHELL_FOOT_H, Landed ? Dress.Confirm : "SKIP", HIT_CONFIRM, 0, true, !Choices.empty());
}

}


bool Shell_Map_Selection(ScenarioClass * scenario, int * choice, bool * to_menu)
{
	if (to_menu != nullptr) *to_menu = false;
	if (scenario == nullptr || !Shell_Dialogs_Available() || HiddenSurface == nullptr || HiddenSurface->Get_Width() <= 640) {
		return(false);
	}

	HouseTypeClass * house = HouseTypes[scenario->PlayerHouse];
	if (house == nullptr) {
		return(false);
	}

	MapChoice choices;
	if (!choices.Initialize((char const *)house->IniName)) {
		choices.Deinit();
		return(false);
	}

	MapStage * stage = choices.Find_Stage_By_ID(scenario->Stage);
	if (stage == nullptr || stage->Get_Selection_Count() == 0) {
		choices.Deinit();
		return(false);
	}

	bool gdi = _stricmp((char const *)house->IniName, "Nod") != 0;
	int result = 0;
	char const * label = nullptr;
	{
		MapSelectScreenClass screen(scenario, choices, stage, gdi, choice != nullptr ? *choice : -1);
		if (!screen.Has_Choices()) {
			choices.Deinit();
			return(false);
		}

		Theme.Play_Screen_Song(Theme.From_Name(ThemePlan::Screen_Score(ThemePlan::SCREEN_CAMPAIGN_MAP, Get_Required_Addon() == ADDON_FIRESTORM)));
		Shell_Mark_Transition("mission won");
		result = screen.Run();
		// Movies, the briefing or the main menu come next: each takes the screen from a 16-bit frame.
		screen.Leave_Holotable();

		// Leaving for the main menu keeps the mission on show as the choice, so the campaign
		// can be resumed there, and the menu music takes over from the map's.
		if (result == MAP_MENU_RESULT) {
			Theme.Play_Song(Fetch_Main_Menu_Theme());
			result = screen.Chosen() + 1;
			if (to_menu != nullptr) *to_menu = true;
		} else {
			Theme.Stop(true);
		}

		// The stage chosen, found the same way the old screen finds it.
		int chosen = std::max(result, 1) - 1;
		if (choice != nullptr) *choice = chosen;
		int seen = 0;
		for (int index = 0; index < stage->Get_Selection_Count(); index++) {
			MapSelection * selection = stage->Get_Selection(index);
			if (selection == nullptr) continue;
			MapStage * next = choices.Find_Stage_By_Name(selection->Get_Stage_Label());
			if (next == nullptr || next->Get_Scenario_Name() == nullptr || next->Get_Scenario_Name()[0] == '\0') continue;
			if (seen++ == chosen) {
				label = selection->Get_Stage_Label();
				break;
			}
		}
	}

	MapStage * next = label != nullptr ? choices.Find_Stage_By_Name(label) : nullptr;
	if (next != nullptr && next->Get_Scenario_Name() != nullptr) {
		DebugString("MapSelect: Selected %s (%s)\n", label, next->Get_Scenario_Name());
		scenario->Set_Scenario_Name(next->Get_Scenario_Name());
		scenario->Stage = choices.Get_Stage_ID(next);
	}

	choices.Deinit();
	return(true);
}


/// <summary>
/// Lists a campaign's missions from the table of mission places, which holds every mission
/// of the four campaigns. A campaign is told by the letters its maps begin with: the opening
/// scenario "FSGDI01.MAP" claims every "FSGDI" map that is followed by a number. The missions
/// are numbered and ordered by the campaign's map selection graph; should it be unreadable,
/// by the numbers their names carry.
/// </summary>
std::vector<ShellMissionInfoType> Shell_Campaign_Missions(char const * opening_scenario)
{
	std::vector<ShellMissionInfoType> missions;
	if (opening_scenario == nullptr) {
		return(missions);
	}

	std::string const prefix = Campaign_Prefix(opening_scenario);
	if (prefix.empty()) {
		return(missions);
	}
	CampaignOrderType const & order = Campaign_Order(prefix);

	MissionBookClass book;
	for (MissionPlaceType const & entry : _Places) {
		if (_strnicmp(entry.Map, prefix.c_str(), prefix.size()) != 0 || !isdigit((unsigned char)entry.Map[prefix.size()])) {
			continue;
		}

		PlaceType place;
		place.Map = entry.Map;
		Locate(place);
		book.Describe((place.Map + ".MAP").c_str(), place);

		ShellMissionInfoType mission;
		mission.Map = place.Map;
		mission.Code = Mission_Code(place.Map);
		mission.Name = place.Name.empty() ? place.Map : place.Name;
		mission.Place = place.Place;
		mission.Approx = place.Approx;
		mission.Number = atoi(entry.Map + prefix.size());
		for (CampaignSteps::StepType const & step : order.Steps) {
			if (step.Map == mission.Map && step.Step > 0) {
				mission.Number = step.Step;
			}
		}
		for (CampaignSteps::LinkType const & link : order.Links) {
			if (link.To == mission.Map && std::find(mission.Before.begin(), mission.Before.end(), link.From) == mission.Before.end()) {
				mission.Before.push_back(link.From);
			}
		}
		missions.push_back(mission);
	}

	std::stable_sort(missions.begin(), missions.end(), [](ShellMissionInfoType const & a, ShellMissionInfoType const & b) {
		return(a.Number < b.Number);
	});
	return(missions);
}


namespace {

class ScopedCampaignAddon {
public:
	explicit ScopedCampaignAddon(char const * scenario_name) : Previous(Get_Required_Addon())
	{
		AddonType target = ADDON_BASE_GAME;
		if (scenario_name != nullptr && _strnicmp(scenario_name, "FS", 2) == 0) {
			target = ADDON_FIRESTORM;
		}
		if (target != Previous) {
			Set_Required_Addon(target);
		}
	}

	~ScopedCampaignAddon(void)
	{
		if (Get_Required_Addon() != Previous) {
			Set_Required_Addon(Previous);
		}
	}

private:
	AddonType Previous;
};

std::string Stage_Scenario_Name(MapStage * stage)
{
	if (stage == nullptr) {
		return(std::string());
	}
	char const * scen = stage->Get_Scenario_Name();
	if (scen != nullptr && scen[0] != '\0') {
		return(std::string(scen));
	}
	char const * label = stage->Get_Stage_Label();
	if (label != nullptr && label[0] != '\0') {
		std::string out(label);
		if (out.find('.') == std::string::npos) {
			out += ".MAP";
		}
		return(out);
	}
	return(std::string());
}

} // namespace


/// <summary>
/// Looks through the side's map selection stages for the one that names the scenario. Where
/// several paths through the campaign reach the same mission, the first stage found stands
/// for them all.
/// </summary>
int Shell_Campaign_Stage(bool nod, char const * scenario_name)
{
	if (scenario_name == nullptr || scenario_name[0] == '\0') {
		return(-1);
	}

	ScopedCampaignAddon addon_scope(scenario_name);
	MapChoice choices;
	if (!choices.Initialize(nod ? "Nod" : "GDI")) {
		choices.Deinit();
		return(-1);
	}

	int found = -1;
	std::string const wanted = Strip_Extension(scenario_name);
	for (int index = 0; index < 1000 && found < 0; index++) {
		MapStage * stage = choices.Find_Stage_By_ID((unsigned short)index);
		if (stage == nullptr) break;
		std::string const stage_scen = Stage_Scenario_Name(stage);
		if (!stage_scen.empty() && _stricmp(Strip_Extension(stage_scen.c_str()).c_str(), wanted.c_str()) == 0) {
			found = choices.Get_Stage_ID(stage);
		}
	}

	choices.Deinit();
	return(found);
}


/// <summary>
/// Finds the mission that comes before the scenario named: the first stage of the side's
/// campaign map that offers a way on to a stage naming the scenario, and names one itself.
/// </summary>
std::string Shell_Campaign_Predecessor(bool nod, char const * scenario_name)
{
	std::string before;
	if (scenario_name == nullptr || scenario_name[0] == '\0') {
		return(before);
	}

	ScopedCampaignAddon addon_scope(scenario_name);
	MapChoice choices;
	if (!choices.Initialize(nod ? "Nod" : "GDI")) {
		choices.Deinit();
		return(before);
	}

	std::string const wanted = Strip_Extension(scenario_name);
	for (int index = 0; index < 1000 && before.empty(); index++) {
		MapStage * stage = choices.Find_Stage_By_ID((unsigned short)index);
		if (stage == nullptr) break;
		std::string const stage_scen = Stage_Scenario_Name(stage);
		if (stage_scen.empty()) continue;
		if (_stricmp(Strip_Extension(stage_scen.c_str()).c_str(), wanted.c_str()) == 0) continue;

		for (int pick = 0; pick < stage->Get_Selection_Count(); pick++) {
			MapSelection * selection = stage->Get_Selection(pick);
			if (selection == nullptr || selection->Get_Stage_Label() == nullptr) continue;
			MapStage * next = choices.Find_Stage_By_Name(selection->Get_Stage_Label());
			std::string const next_scen = Stage_Scenario_Name(next);
			if (!next_scen.empty() && _stricmp(Strip_Extension(next_scen.c_str()).c_str(), wanted.c_str()) == 0) {
				before = stage_scen;
				break;
			}
		}
	}

	choices.Deinit();
	return(before);
}


// The World Domination Tour map. One Earth shows every theatre: the territory fill, outlines,
// reticles, list and typography are the campaign mission selection's, and the contested
// territories take the place of its missions on offer.
namespace {

int const WDT_REGIONS = WDT_TOUR_SLOTS;

// The outlines are drawn from a ring simplified to within a design unit and a half (a pixel and a
// half at 4K, less than the territory fill's own raster cell): these are the tolerances on offer.
int const WDT_RING_LEVELS = 4;
double const WDT_RING_TOLERANCE[WDT_RING_LEVELS] = {0.02, 0.04, 0.08, 0.16};
double const WDT_RING_UNITS = 1.5;


struct WdtGeoType
{
	std::vector<std::vector<float>> Rings;
	std::vector<float> Bounds;			// Per ring: its least and greatest latitude, then longitude.
	// Per level, each ring simplified to within WDT_RING_TOLERANCE[level] degrees, for the outlines of a wide view.
	std::vector<std::vector<float>> Simple[WDT_RING_LEVELS];
	// Equal Earth, per ring and per point: the plane height and the X per radian of longitude, which depend on the
	// latitude only; [0] for Rings, [1 + level] for Simple[level]. Filled the first time a ring is drawn.
	std::vector<std::vector<double>> EqualYK[WDT_RING_LEVELS + 1];
	double Lat = 0.0;
	double Lon = 0.0;
	bool Placed = false;
};


// Reads Shell\WDTMAP_V2.TXT, written by modernization\tools\wdt\extract_wdt_map.py. Returns the number of territories with an outline.
int Load_Wdt_Geo(WdtGeoType * geo)
{
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\WDTMAP_V2.TXT");
	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) {
		DebugString("WDT: Shell\\WDTMAP_V2.TXT is missing; the tour shows a list only\n");
		return(0);
	}
	std::string text;
	char buffer[65536];
	size_t got = 0;
	while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) text.append(buffer, got);
	fclose(file);

	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		if (line.empty() || line[0] == '#') continue;

		char word[32] = "";
		char continent[32] = "";
		int index = 0;
		int used = 0;
		if (sscanf(line.c_str(), "%31s %31s %d%n", word, continent, &index, &used) != 3) continue;
		int part = WDT_Token_Part(continent);
		if (part < 0 || index < 0 || index >= WDT_TOUR_SLICE) continue;
		WdtGeoType & region = geo[part * WDT_TOUR_SLICE + index];
		char const * cursor = line.c_str() + used;

		if (strcmp(word, "territory") == 0) {
			region.Placed = sscanf(cursor, "%lf %lf", &region.Lat, &region.Lon) == 2;
		} else if (strcmp(word, "ring") == 0) {
			std::vector<float> points;
			while (*cursor != '\0') {
				char * next = nullptr;
				float value = strtof(cursor, &next);
				if (next == cursor) break;
				points.push_back(value);
				cursor = next;
			}
			if (points.size() >= 6 && (points.size() & 1) == 0) {
				float box[4] = {points[0], points[0], points[1], points[1]};
				for (size_t i = 0; i + 1 < points.size(); i += 2) {
					box[0] = std::min(box[0], points[i]);
					box[1] = std::max(box[1], points[i]);
					box[2] = std::min(box[2], points[i + 1]);
					box[3] = std::max(box[3], points[i + 1]);
				}
				region.Bounds.insert(region.Bounds.end(), box, box + 4);
				for (int level = 0; level < WDT_RING_LEVELS; level++) {
					std::vector<float> simple;
					WDT_Simplify_Ring(points.data(), points.size() / 2, WDT_RING_TOLERANCE[level], simple);
					region.Simple[level].push_back(std::move(simple));
				}
				region.Rings.push_back(std::move(points));
			}
		}
	}

	int outlined = 0;
	for (int index = 0; index < WDT_REGIONS; index++) {
		if (!geo[index].Rings.empty()) outlined++;
	}
	return(outlined);
}


class WdtScreenClass : public EarthViewClass
{
	public:
		// holo: draw on the holotable when it is available (the flat map otherwise, and for -SHELLSHOT).
		WdtScreenClass(bool holo = true);
		~WdtScreenClass(void);
		void Generation_Frame(void);
		// The holotable menu's "resume tour": the first front territory selected as the screen opens.
		void Select_First_Front(void) {if (!Choosing() && !Front.empty()) Select(0);}
		bool Is_Holo(void) const {return(Holo);}
		// Test only (HoloShot): a still of each holotable state of the tour.
		void Holo_Shoot(char const * folder);
		// Test only (HoloShot w3300): the dome's pick at each placed reticle of a theatre, as the mouse would find it.
		void Holo_Probe_Hits(int part);
		// Test only (HoloShot w3300b): the first contested territory of the last theatre deployed as DEPLOY does;
		// returns what Run would (1 when the battlefield was built).
		int Shot_Deploy(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Owns_Global_Key(int key) const override
		{
			return(ScreenCapLogic::Wdt_Owns_Global_Key(Holo, Choosing(), Deploying, key,
				WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT, VK_F1, WDT_TOUR_CONTINENTS)
				|| ShellScreenClass::Owns_Global_Key(key));
		}
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual bool Header_Nod(void) const override {return(Holo_Nod());}
		virtual void Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const override;
		virtual int Poll(void) override;
		virtual bool Holo_Screen(void) const override {return(Holo);}
		int Navigation_Page(void) const override {return(Choosing() ? 0 : 1);}
		HoloRectType Navigation_Region(void) const override;
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(Holo_Nod() ? SHELL_THEME_NOD : SHELL_THEME_GDI);}
		virtual bool Holo_Page_Nod(void) const override {return(Holo_Nod());}
		virtual void Holo_Frame(double dt) override;
		virtual double Holo_Page_Fade(void) override;

	private:
		enum {
			HIT_ROW = 1,
			HIT_MARKER,
			HIT_DEPLOY,
			HIT_BACK,
			HIT_GDI,
			HIT_NOD,
			HIT_NEW_TOUR,
			HIT_DIFFICULTY,
			HIT_START_TOUR,
			HIT_THEATRE,		// a theatre card of the holotable tour
			HIT_GLOBE,			// the holotable's globe
			HIT_FRONT_PANEL,	// the FRONT panel, for the wheel
		};

		// The holotable (brief items 13-16): the tour drawn on the GPU dome when it can be.
		bool Holo;
		double HoloZoom;					// 1.0 - 2.4 (template.html:268, 734)
		int HoloTheatre;					// the theatre card in use, a part of WDT_THEATRES
		int TipSlot = -1;
		std::string TipHeader;
		int HoloHover;						// the territory under the cursor on the globe, -1 none
		int InfoRegion;						// a held territory clicked on the globe: INFO shows it, -1 none
		bool GlobeDrag;
		float DragLastX;
		float DragLastY;
		float DragMoved;
		bool PendingDeploy;					// a second click on the selected territory, run by Poll
		int HoloSchemeNod;
		bool HoloSchemeFade;
		int HoloShotScheme;					// test only: forces the scheme, -1 none
		std::vector<HoloTour::LogEntryType> Log;
		bool Holo_Nod(void) const;
		void Holo_Aim(int region);
		void Holo_Theatre(int theatre);
		void Holo_Globe_Click(int slot);
		bool Holo_Tick(DWORD now);
		void Render_Holo(ShellCanvasClass & canvas);
		void Holo_Status(ShellCanvasClass & canvas, HoloPaletteType const & pal);
		void Holo_Theatres(ShellCanvasClass & canvas, HoloPaletteType const & pal);
		void Holo_Front(ShellCanvasClass & canvas, HoloPaletteType const & pal, int rows);
		void Holo_Info(ShellCanvasClass & canvas, HoloPaletteType const & pal, int region, bool preview);
		void Holo_Footer(ShellCanvasClass & canvas, HoloPaletteType const & pal);
		void Holo_Button(ShellCanvasClass & canvas, HoloPaletteType const & pal, float x, float w, char const * label, int id, bool primary, bool enabled, int flags = SHELL_HIT_PLAIN);
		float Holo_Panel(ShellCanvasClass & canvas, HoloPaletteType const & pal, float x, float y, float w, float h, char const * title, bool news = false);
		// The page's lines that scroll (decision 31): sprites 17-23 (the menu's, unused while the tour shows), drawn again as
		// they move a device pixel; past those, Holo_Tick asks for the page again (20 a second).
		HoloMarqueesClass TourMarquees;
		float Holo_Tour_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
			unsigned rgb, float tracking, ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255, bool digits = false);
		// Wrapped text of the page, never cut (decision 31): shrunk until it takes no more height than lines did, every
		// line kept at the floor. Draws from y, lead * size apart; returns the height taken.
		float Holo_Tour_Wrap(ShellCanvasClass & canvas, float x, float y, float width, char const * text, ShellFontType font, float size, int lines, float lead,
			unsigned rgb, float tracking = 0.0f, bool css = false);
		int Lean(int region) const;

		bool Choosing(void) const {return(Replacing || Tour.Side == 0 || !Tour.SideConfirmed);}
		void Reload(void);
		void Select(int index);
		int Deploy(void);
		int Setup_Click(int id, int arg);
		int Region_At(float x, float y) const;
		CameraType Frame_All(void) const;
		CameraType Frame_Selection(void) const;
		void Region_Centre(int region, double & lat, double & lon) const;
		bool Theatre_Centre(int part, double & lat, double & lon) const;
		void Fly_To(CameraType const & target);
		void Go_Overview(void);
		unsigned Accent(void) const {return(Tour.Side == 3 ? SHELL_RED : (Tour.Side == 2 ? SHELL_AMBER : SHELL_WHITE));}
		char const * Continent(int region) const;
		std::string Code(int region) const;
		std::string Opponent_Line(int region) const;
		std::string Challenge_Line(int region) const;
		int Challenges_Met(int part) const;
		void Build_Territory(void);
		int Front_Code(int region) const;
		void Draw_Borders(ShellCanvasClass & canvas, bool chosen_only);
		void Equal_Ring(std::vector<float> const & ring, float const * box, int region, std::vector<double> & yk);
		void Draw_Map_Base(ShellCanvasClass & canvas);
		void Draw_Markers(ShellCanvasClass & canvas);
		void Draw_Plate(ShellCanvasClass & canvas);
		ShellTip::MapLabels FlatLabels;
		float Draw_List(ShellCanvasClass & canvas, float x, float y, float w, float maxh);
		void Draw_Setup(ShellCanvasClass & canvas);
		void Draw_Inspector(ShellCanvasClass & canvas, float x, float y, float w, float h);
		float Draw_Pills(ShellCanvasClass & canvas, float x, float y, float w, std::vector<std::pair<std::string, bool>> const & pills);
		void Draw_Footer(ShellCanvasClass & canvas);
		void Draw_Generating(ShellCanvasClass & canvas);
		int Shown_Region(void) const;
		bool Find_Preview(int region);
		bool Preview_Step(DWORD now);
		void Render_Preview(int region);
		void Load_Preview(int region);
		void Draw_Preview(ShellCanvasClass & canvas, int region, float x, float y, float w, float h);
		void Queue_Launch_Voices(void);
		void Launch_Voice_AI(DWORD now);
		void Territory_Voice_AI(DWORD now);
		int Play_Tour_Line(char const * name, std::vector<unsigned char> & buffer);
		void Play_Sound(char const * name);

		WDTTourType Tour;
		WdtGeoType Geo[WDT_TOUR_SLOTS];
		bool HaveMap;
		CameraType View;
		CameraType Home;					// The framing of the whole tour.
		CameraType FlyFrom;
		CameraType FlyTo;
		DWORD FlyStart;
		bool Flying;
		bool Overview;						// True while the camera rests on the whole-tour framing.
		std::vector<int> Front;				// The contested territories, in tour order.
		int Counts[3];						// Contested, GDI and Nod over the whole tour.
		int PartCounts[WDT_TOUR_CONTINENTS][3];
		int Selected;						// Index into Front, or -1.
		int Scroll;
		int HoverRegion;
		int RowsShown;
		std::vector<std::vector<float>> Shapes[WDT_TOUR_SLOTS];
		// Equal_Ring's work lists, kept between calls so a redraw allocates nothing.
		std::vector<double> RingLat;
		std::vector<double> RingEast;
		std::vector<double> ClipLat;
		std::vector<double> ClipEast;
		std::vector<float> RingPoints;
		bool Deploying;
		bool ConfirmReset;
		bool Replacing = false;
		int SetupSide = 0;
		int SetupDifficulty = DIFF_NORMAL;
		std::string Status;
		DWORD LastFrame;
		DWORD GenLastFrame;

		// Battlefield previews: one cached picture per territory with a fixed seed, made while the screen is open.
		char PreviewPaths[WDT_TOUR_SLOTS][WDT_PREVIEW_PATH_SIZE];	// Empty when the territory has no set battlefield.
		bool PreviewReady[WDT_TOUR_SLOTS];
		int PreviewBusy;					// The territory being generated, or -1.
		bool PreviewStopped;
		bool PreviewWorker;			// The preview process was at work when last looked.
		DWORD PreviewNext;
		float PreviewX = -1, PreviewY = -1;
		double PreviewZoom = -1;
		DWORD LastMotion = 0;
		int PendingHover = -1;
		DWORD HoverSince = 0;
		int PreviewShown;					// The territory whose picture is loaded below, or -1.
		std::vector<uint32_t> PreviewPixels;
		int PreviewWidth;
		int PreviewHeight;
		MapPreviewClass::WaypointMarker PreviewStarts[MapPreviewClass::MAX_PREVIEW_WAYPOINTS];

		// The original tour's spoken launch cues (WDTVOX.MIX): the side's startup line, then its standing.
		std::vector<std::string> LaunchVoices;
		std::vector<unsigned char> LaunchData;	// The playing line when it was read from disk.
		bool LaunchQueued;
		int LaunchHandle;
		DWORD LaunchNext;

		// The original tour's line for the territory under the mouse (WDTMAP.INI Territory*, TerritorySelect),
		// spoken half a second after the focus settles, and the campaign map's sounds (MAPSEL.INI [GDISFX], [NODSFX]).
		int VoiceFocus;						// The territory the line is for, -1 for none, -2 before the first focus.
		DWORD VoiceAt;
		bool VoiceDue;
		int VoiceHandle;
		std::vector<unsigned char> VoiceData;
		std::vector<std::unique_ptr<MSSfxEntry>> Sounds;
		int SoundSide;

		// Test only (-SHELLSHOT=): draws every point of every ring every frame, as the first build did, for the timing below.
		bool FullBorders;

		// The Earth, the graticule and every outline but the chosen one, as last drawn; a still view
		// copies it in instead of drawing them again.
		std::vector<uint32_t> BaseCache;
		struct BaseKeyType {
			int Width = 0;
			int Height = 0;
			CameraType View;
			int Chosen = -2;
			int Hover = -2;
			int Side = -1;
			unsigned Owners = 0;
			bool operator == (BaseKeyType const & other) const {
				return(Width == other.Width && Height == other.Height && View == other.View && Chosen == other.Chosen
					&& Hover == other.Hover && Side == other.Side && Owners == other.Owners);
			}
		} BaseKey;

		void Duck_For_Lines(void);

	public:
		// Test only (-SHELLSHOT=): pictures of the tour map framed on one area, the side fixed to GDI.
		void Shoot(char const * path, double lat, double lon, double zoom, int select, int width = 2560, int height = 1440);
		// Test only (-SHELLSHOT=): points at a held, a lost and a contested territory and off the map, and logs the lines.
		void Probe_Voices(void);
		// Test only (-SHELLSHOT=): makes the battlefield preview of the contested territory at a place in the list, as hovering it would.
		bool Make_Front_Preview(int index);
		// The place in the contested list of the first territory of a theatre, or -1.
		int Front_Index_In(int part) const;
		// Test only (-SHELLSHOT=): points the mouse at each reticle of a theatre in the view last drawn and logs the territory it hits.
		void Probe_Hits(int part);
		// Test only (-SHELLSHOT=): the middle of a theatre on the map, false when none of it is on the map.
		bool Theatre_Middle(int part, double & lat, double & lon) const {return(Theatre_Centre(part, lat, lon));}
		// Test only (-SHELLSHOT=): draws the view as it stands the given number of times at a display size,
		// between two log lines whose timestamps give the time taken.
		void Time_Frames(char const * name, int width, int height, int frames, bool full_borders);
		// Test only (-SHELLSHOT=): steps the music duck as the screen's loop does while a territory line plays, and logs it.
		void Probe_Duck(void);
		// Test only (-SHELLSHOT=): 0 plate carree, 1 Equal Earth on a fixed meridian (the screen's own), 2 Equal Earth on
		// the camera's meridian; frames the whole tour again.
		void Set_Projection(int mode, double meridian);
		// Test only (-SHELLSHOT=): the camera part way through the one-second flight from the whole tour to a contested
		// territory (index into the contested list), as Tick moves it.
		void Shoot_Flight(char const * path, int select, double fraction, int width, int height);
		// Test only (-SHELLSHOT=): the mouse at each reticle of a theatre in the view as it stands, after drawing it.
		void Probe_View(char const * name, int part, int width, int height);
		// Test only (-SHELLSHOT=): random points of the map band in the view last drawn: the territory the mouse picks
		// against the territory whose outline holds the point's latitude and longitude.
		void Probe_Agreement(char const * name, int points);
		// Test only (-SHELLSHOT=): the frames of the flight from the whole tour to a contested territory and back, each
		// drawn at a display size, between two log lines.
		void Time_Flight(char const * name, int select, int width, int height, int frames);
		// Test only (-SHELLSHOT=): the same flight, timing the Earth, the graticule and the outlines on their own.
		void Time_Phases(char const * name, int select, int width, int height, int frames);
		// Test only (-SHELLSHOT=): frames of the whole-tour view, each after the mouse moved to another territory, so
		// that the map base is drawn again every time, as a hover change does.
		void Time_Hover(char const * name, int width, int height, int frames);
};


WdtScreenClass * GeneratingTour = nullptr;

bool Wdt_Call_Back(void)
{
	if (GeneratingTour != nullptr) {
		GeneratingTour->Generation_Frame();
	}
	return(MapGen_Call_Back());
}


WdtScreenClass::WdtScreenClass(bool holo) :
	Holo(holo && Shell_Holo_Available()),
	HoloZoom(1.4),
	HoloTheatre(0),
	HoloHover(-1),
	InfoRegion(-1),
	GlobeDrag(false),
	DragLastX(0.0f),
	DragLastY(0.0f),
	DragMoved(0.0f),
	PendingDeploy(false),
	HoloSchemeNod(-1),
	HoloSchemeFade(false),
	HoloShotScheme(-1),
	Log(),
	Tour(),
	HaveMap(false),
	View(),
	Home(),
	FlyFrom(),
	FlyTo(),
	FlyStart(0),
	Flying(false),
	Overview(true),
	Front(),
	Selected(-1),
	Scroll(0),
	HoverRegion(-1),
	RowsShown(0),
	Deploying(false),
	ConfirmReset(false),
	Status(),
	LastFrame(0),
	GenLastFrame(0),
	PreviewBusy(-1),
	PreviewStopped(false),
	PreviewWorker(false),
	PreviewNext(GetTickCount() + 600),
	PreviewShown(-1),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0),
	LaunchVoices(),
	LaunchQueued(false),
	LaunchHandle(INVALID_SAMPLE_HANDLE),
	LaunchNext(GetTickCount() + 700),
	VoiceFocus(-2),
	VoiceAt(0),
	VoiceDue(false),
	VoiceHandle(INVALID_SAMPLE_HANDLE),
	SoundSide(-1),
	FullBorders(false)
{
	memset(Counts, 0, sizeof(Counts));
	memset(PartCounts, 0, sizeof(PartCounts));
	memset(PreviewStarts, 0, sizeof(PreviewStarts));
	WDT_Tour_Preview_Paths(PreviewPaths);
	for (int region = 0; region < WDT_REGIONS; region++) {
		PreviewReady[region] = PreviewPaths[region][0] != '\0' && GetFileAttributesA(PreviewPaths[region]) != INVALID_FILE_ATTRIBUTES;
	}
	// The preview process makes what is missing. The menu starts one on each visit; one that has ended is started again.
	bool missing = false;
	for (int region = 0; region < WDT_REGIONS; region++) {
		if (PreviewPaths[region][0] != '\0' && !PreviewReady[region]) missing = true;
	}
	if (missing && !Holo_Shot_Folder() && !Shell_Shot_Folder()) {
		if (!ModeMaps::Worker_Running()) {
			ModeMaps::Stop_Worker();
			ModeMaps::Start_Worker();
		}
		PreviewWorker = ModeMaps::Worker_Running();
	}
	// The tour's world in Equal Earth on 11E: the edge meridian runs through the Bering Strait; the few rings across
	// it (the Aleutians, St. Lawrence Island) Equal_Ring draws on both edges.
	EqualMode = 1;
	EqualMeridian = 11.0;
	if (!Holo) {
		HaveMap = Load_Wdt_Geo(Geo) > 0;
		if (HaveMap) {
			Home = Frame_All();
			View = Home;
			Load_Earth_Maps();
			HaveMap = HaveEarth;
		}
	} else {
		// Holo mode renders the GPU globe directly; skip multi-LOD polygon simplification on the main thread.
		HaveMap = true;
		HoloShellClass::Get().Start_Globe();
		HoloShellClass::Get().Set_View_Mode(HOLO_VIEW_TOUR);
		Selected = -1;
	}
	Reload();
	if (Holo) Holo_Theatre(0);
	Queue_Launch_Voices();
}


WdtScreenClass::~WdtScreenClass(void)
{
	if (LaunchHandle != INVALID_SAMPLE_HANDLE) {
		Audio.Stop_Sample(LaunchHandle);
	}
	if (VoiceHandle != INVALID_SAMPLE_HANDLE) {
		Audio.Stop_Sample(VoiceHandle);
	}
}


char const * WdtScreenClass::Continent(int region) const
{
	return(WDT_Slot_Theatre(region).Upper);
}


/// <summary>
/// Queues what the original tour said as its map opened (wdtsel.cpp Start and Do_Target_Selection):
/// the side's Startup line, then the Status line that matches how much of the map the side holds.
/// Does nothing until the side is chosen, or once the lines were queued.
/// </summary>
void WdtScreenClass::Queue_Launch_Voices(void)
{
	if (LaunchQueued || Choosing() || !CCFileClass("WDTMAP.INI").Is_Available()) return;
	LaunchQueued = true;

	CCFileClass file("WDTMAP.INI");
	INIClass ini;
	ini.Load(file);
	char const * section = "VoiceOvers";
	int const side = Tour.Side == 3 ? 3 : 2;
	std::string prefix = side == 3 ? "NOD" : "GDI";

	int const owned = Counts[side == 3 ? 2 : 1];
	bool mega = false;
	std::string const status = WDT_Launch_Status(owned, ini.Get_Int(section, "WinningThreshold", 17), ini.Get_Int(section, "LosingThreshold", 9),
		ini.Get_Int(section, "MegaWinningThreshold", 22), ini.Get_Int(section, "MegaLosingThreshold", 4), mega);

	// A presentation pick, not the simulation's random numbers.
	auto pick = [&](std::string const & entry) -> bool {
		char list[64];
		ini.Get_String(section, entry.c_str(), "", list, sizeof(list));
		std::vector<int> numbers;
		for (char * token = strtok(list, ","); token != nullptr; token = strtok(nullptr, ",")) {
			numbers.push_back(atoi(token));
		}
		if (numbers.empty()) return(false);
		char name[32];
		// The names WDT_Make_Sound_Filename (wdtvoice.cpp) gives the voice-over numbers.
		snprintf(name, sizeof(name), side == 3 ? "01-W%03d.v01" : "00-W%03d.v00", numbers[GetTickCount() % numbers.size()]);
		LaunchVoices.push_back(name);
		return(true);
	};
	// A lopsided standing adds the emphatic line behind the plain one, as Voices::Queue did.
	pick(prefix + "Startup");
	if (pick(prefix + status) && mega) {
		pick(prefix + status + "Emphasis");
	}
	DebugString("WDT: launch voices queued: %d (held %d)\n", (int)LaunchVoices.size(), owned);
}


// Plays the queued launch lines one after another while the screen is open. Tick ducks the music
// once a frame for these and the territory lines together: a second duck call in the same frame
// is dropped by the duck's 15 ms step, so a call here would decide the frame for the launch lines alone.
void WdtScreenClass::Launch_Voice_AI(DWORD now)
{
	if (LaunchVoices.empty() || (int)(now - LaunchNext) < 0) return;
	if (LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle)) return;
	if (VoiceHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(VoiceHandle)) return;
	LaunchHandle = Play_Tour_Line(LaunchVoices.front().c_str(), LaunchData);
	LaunchVoices.erase(LaunchVoices.begin());
	LaunchNext = now + 400;
}


// Lowers the music while a launch line or a territory line sounds: one call a frame for both.
void WdtScreenClass::Duck_For_Lines(void)
{
	bool launch = LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle);
	bool territory = VoiceHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(VoiceHandle);
	Announce_Duck_Briefing(launch || territory);
}


// Plays one WDTVOX.MIX line at the voice volume; returns its handle or INVALID_SAMPLE_HANDLE.
int WdtScreenClass::Play_Tour_Line(char const * name, std::vector<unsigned char> & buffer)
{
	void const * data = MFCD::Retrieve(name);
	if (data == nullptr) {
		// An archive that is not cached in memory is read through the file system instead.
		CCFileClass file(name);
		int size = file.Is_Available() ? file.Size() : 0;
		if (size > 0) {
			buffer.resize(size);
			if (file.Read(buffer.data(), size) == size) data = buffer.data();
		}
	}
	if (data == nullptr) {
		DebugString("WDT: voice %s not found\n", name);
		return(INVALID_SAMPLE_HANDLE);
	}
	int handle = Audio.Play_Sample(data, 255, (int)(255.0f * std::clamp(Options.VoiceVolume, 0.0f, 1.0f)));
	if (handle != INVALID_SAMPLE_HANDLE) Audio.Mark_Announcement(handle);
	DebugString("WDT: voice %s played (handle %d)\n", name, handle);
	return(handle);
}


/// <summary>
/// Speaks the original tour's line for the territory in focus, as Selection::Select_Territory
/// did on the mouse coming onto a territory: TerritoryWin over the player's ground,
/// TerritoryLose over the enemy's, TerritoryDraw over a contested one, and TerritorySelect when
/// the mouse leaves the territories. The launch lines go first.
/// </summary>
void WdtScreenClass::Territory_Voice_AI(DWORD now)
{
	if (Choosing() || Deploying) return;
	int focus = HoverRegion;
	if (focus < 0 && !Overview && Selected >= 0) focus = Front[Selected];
	if (focus != VoiceFocus) {
		bool first = VoiceFocus == -2;
		VoiceFocus = focus;
		VoiceDue = !first;
		VoiceAt = now + 500;
		if (VoiceHandle != INVALID_SAMPLE_HANDLE) {
			Audio.Stop_Sample(VoiceHandle);
			VoiceHandle = INVALID_SAMPLE_HANDLE;
		}
		if (!first && focus >= 0) Play_Sound("EnterRegion");
	}
	if (!VoiceDue || (int)(now - VoiceAt) < 0) return;
	if (!LaunchVoices.empty() || (LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle))) return;
	VoiceDue = false;

	CCFileClass file("WDTMAP.INI");
	if (!file.Is_Available()) return;
	INIClass ini;
	ini.Load(file);
	int const side = Tour.Side == 3 ? 3 : 2;
	std::string entry = side == 3 ? "NOD" : "GDI";
	entry += VoiceFocus >= 0 ? WDT_Territory_Line(std::clamp(Tour.Territory[VoiceFocus].Owner, 0, 2), side) : "TerritorySelect";
	char list[64];
	ini.Get_String("VoiceOvers", entry.c_str(), "", list, sizeof(list));
	std::vector<int> numbers;
	for (char * token = strtok(list, ","); token != nullptr; token = strtok(nullptr, ",")) {
		numbers.push_back(atoi(token));
	}
	if (numbers.empty()) return;
	char name[32];
	// A presentation pick, not the simulation's random numbers.
	snprintf(name, sizeof(name), side == 3 ? "01-W%03d.v01" : "00-W%03d.v00", numbers[now % numbers.size()]);
	DebugString("WDT: territory line %s for %d\n", entry.c_str(), VoiceFocus);
	VoiceHandle = Play_Tour_Line(name, VoiceData);
}


// Plays one of the campaign map's sounds (MAPSEL.INI) for the side on tour.
void WdtScreenClass::Play_Sound(char const * name)
{
	int const side = Tour.Side == 3 ? 3 : 2;
	if (side != SoundSide) {
		SoundSide = side;
		Sounds.clear();
		CCFileClass file("MAPSEL.INI");
		INIClass ini;
		if (file.Is_Available() && ini.Load(file)) {
			char section[64];
			if (ini.Get_String(side == 3 ? "Nod" : "GDI", "Sounds", "", section, sizeof(section)) > 0) {
				for (int index = 0; index < ini.Entry_Count(section); index++) {
					char const * entry = ini.Get_Entry(section, index);
					char buffer[128];
					if (entry != nullptr && ini.Get_String(section, entry, "", buffer, sizeof(buffer)) > 0) {
						std::unique_ptr<MSSfxEntry> sfx = std::make_unique<MSSfxEntry>(entry, buffer);
						if (sfx->Get_Name() != nullptr) Sounds.push_back(std::move(sfx));
					}
				}
			}
		}
	}
	for (std::unique_ptr<MSSfxEntry> & sfx : Sounds) {
		if (_stricmp(sfx->Get_Name(), name) == 0) {
			sfx->Play();
			DebugString("WDT: sound %s\n", name);
			return;
		}
	}
}


void WdtScreenClass::Reload(void)
{
	WDT_Tour_Read(Tour);
	TipSlot = -1;
	if (Holo) {
		Log = HoloTour::Decode_Log(Tour.Log);
		Holo_Load_Territories(Tour, Log, HoloShellClass::Get().Territories());
	}
	Front.clear();
	memset(Counts, 0, sizeof(Counts));
	memset(PartCounts, 0, sizeof(PartCounts));
	for (int region = 0; region < WDT_REGIONS; region++) {
		int owner = std::clamp(Tour.Territory[region].Owner, 0, 2);
		Counts[owner]++;
		PartCounts[region / WDT_TOUR_SLICE][owner]++;
		if (owner == 0) Front.push_back(region);
	}
	// The overview keeps the full list visible until a territory is selected.
	Selected = (Front.empty() || (Holo && Selected < 0)) ? -1 : std::clamp(Selected, 0, (int)Front.size() - 1);
	Territory = TerritoryType();
	EarthSelected = -2;
	if (HaveMap && !Holo) Build_Territory();
	Dirty = true;
}


std::string WdtScreenClass::Code(int region) const
{
	return(WDT_Slot_Tag(region));
}


// The enemy commanders and style a battle there meets on the tour's side: "OPPOSED BY BROTHER MALACHI . RUSHER".
std::string WdtScreenClass::Opponent_Line(int region) const
{
	if (region < 0 || region >= WDT_TOUR_SLOTS) {
		return(std::string());
	}
	WDTTourTerritoryType const & info = Tour.Territory[region];
	char const * names = Tour.Side == 3 ? info.Opponents[1] : (Tour.Side == 2 ? info.Opponents[0] : "");
	std::string line = names[0] != '\0' ? std::string("OPPOSED BY ") + names : std::string();
	if (info.Style[0] != '\0') {
		line += line.empty() ? std::string("ENEMY STYLE ") : std::string(" " SHELL_DOT " ");
		line += info.Style;
	}
	return(Shell_Upper(line.c_str()));
}


// The battle's challenge (wdtchallenge.h): "CHALLENGE . LOSE NO STRUCTURE", ". MET" once met this cycle.
std::string WdtScreenClass::Challenge_Line(int region) const
{
	if (region < 0 || region >= WDT_TOUR_SLOTS || Tour.Territory[region].Challenge[0] == '\0') {
		return(std::string());
	}
	WDTTourTerritoryType const & info = Tour.Territory[region];
	return(std::string("CHALLENGE " SHELL_DOT " ") + info.Challenge + (info.ChallengeMet ? " " SHELL_DOT " MET" : ""));
}


// Challenges met this cycle in one theatre, or in the whole tour (part -1).
int WdtScreenClass::Challenges_Met(int part) const
{
	if (part < 0) {
		return(Tour.ChallengesMet);
	}
	int met = 0;
	for (int i = 0; i < WDT_TOUR_SLICE && part * WDT_TOUR_SLICE + i < WDT_TOUR_SLOTS; i++) {
		met += Tour.Territory[part * WDT_TOUR_SLICE + i].ChallengeMet ? 1 : 0;
	}
	return(met);
}


// Frames every territory of every theatre inside the map band left of the list. In the plate carree
// (test only) the tour spans the whole world, more than ZOOM_MIN shows, so this framing alone may
// zoom out further (WDT_Frame_Bounds).
CameraType WdtScreenClass::Frame_All(void) const
{
	if (EqualMode != 0) {
		// Equal Earth: the whole world, Antarctica included, between the left margin and the list, in the middle of
		// the map band.
		CameraType camera;
		camera.Zoom = EqualEarth::Zoom_For_Width(std::min((double)ANCHOR_X - SHELL_MARGIN, (double)LIST_X - 40.0 - ANCHOR_X));
		double const s = camera.Zoom / EqualEarth::PER_DEGREE;
		double const yc = EqualEarth::Clamp_Centre_Y(0.0, s, ANCHOR_Y - MAP_TOP, MAP_BOTTOM - ANCHOR_Y);
		camera.Lat = EqualEarth::Lat_From_Theta(EqualEarth::Theta_From_Y(yc));
		camera.Lon = EqualMeridian;
		return(camera);
	}
	double latmin = 90.0, latmax = -90.0, lonmin = 180.0, lonmax = -180.0;
	for (WdtGeoType const & region : Geo) {
		for (std::vector<float> const & ring : region.Rings) {
			for (size_t i = 0; i + 1 < ring.size(); i += 2) {
				latmin = std::min(latmin, (double)ring[i]);
				latmax = std::max(latmax, (double)ring[i]);
				lonmin = std::min(lonmin, (double)ring[i + 1]);
				lonmax = std::max(lonmax, (double)ring[i + 1]);
			}
		}
	}
	CameraType camera;
	if (latmax < latmin) {
		camera.Zoom = ZOOM_MIN;
		return(camera);
	}
	WDTFrameType frame;
	frame.AnchorY = ANCHOR_Y;
	frame.MapTop = MAP_TOP;
	frame.MapBottom = MAP_BOTTOM;
	frame.HalfW = FRAME_HALF_W;
	frame.HalfH = FRAME_HALF_H;
	frame.ZoomMin = ZOOM_HOME_MIN;
	frame.ZoomMax = ZOOM_MAX;
	WDT_Frame_Bounds(frame, latmin, latmax, lonmin, lonmax, camera.Lat, camera.Lon, camera.Zoom);
	return(camera);
}


void WdtScreenClass::Region_Centre(int region, double & lat, double & lon) const
{
	if (Holo && region >= 0 && region < HOLO_TERRITORIES) {
		HoloTerritoryType const & t = HoloShellClass::Get().Territory(region);
		if (t.Placed) {
			lat = t.Lat;
			lon = t.Lon;
			return;
		}
		WDTTheatreType const & th = WDT_Slot_Theatre(region);
		lat = th.MarkLat;
		lon = th.MarkLon;
		return;
	}
	if (Geo[region].Placed) {
		lat = Geo[region].Lat;
		lon = Geo[region].Lon;
		return;
	}
	// A territory cut at the antimeridian has rings at both edges: its longitudes are taken near its first point.
	double latmin = 90.0, latmax = -90.0, lonmin = 1e9, lonmax = -1e9;
	double const ref = Geo[region].Rings.empty() || Geo[region].Rings[0].size() < 2 ? 0.0 : Geo[region].Rings[0][1];
	for (std::vector<float> const & ring : Geo[region].Rings) {
		for (size_t i = 0; i + 1 < ring.size(); i += 2) {
			double const east = WDT_Unwrap_Longitude(ring[i + 1], ref);
			latmin = std::min(latmin, (double)ring[i]);
			latmax = std::max(latmax, (double)ring[i]);
			lonmin = std::min(lonmin, east);
			lonmax = std::max(lonmax, east);
		}
	}
	lat = latmax < latmin ? Home.Lat : (latmin + latmax) / 2.0;
	lon = latmax < latmin ? Home.Lon : WDT_Wrap_Longitude((lonmin + lonmax) / 2.0);
}


// The middle of a theatre's territories (WDT_Mean_Longitude, so one across the antimeridian is met in its own
// middle); false when none of them is on the map.
bool WdtScreenClass::Theatre_Centre(int part, double & lat, double & lon) const
{
	double lats[WDT_TOUR_SLICE];
	double lons[WDT_TOUR_SLICE];
	int n = 0;
	for (int region = part * WDT_TOUR_SLICE; region < (part + 1) * WDT_TOUR_SLICE && region < WDT_REGIONS; region++) {
		if (!Holo && !Geo[region].Placed && Geo[region].Rings.empty()) continue;
		Region_Centre(region, lats[n], lons[n]);
		n++;
	}
	if (n == 0) return(false);
	double sum = 0.0;
	for (int i = 0; i < n; i++) sum += lats[i];
	lat = sum / n;
	lon = WDT_Mean_Longitude(lons, n);
	return(true);
}


// A gentle zoom centred between the selected territory and the middle of its theatre. The zoom
// is eased back until a contested territory of another theatre is still on the map.
CameraType WdtScreenClass::Frame_Selection(void) const
{
	if (Selected < 0) return(Home);
	int region = Front[Selected];
	int first = region / WDT_TOUR_SLICE * WDT_TOUR_SLICE;
	double lat, lon;
	Region_Centre(region, lat, lon);
	// The theatre's longitudes are taken within half a turn of its middle, so one across the antimeridian keeps one box.
	double clat = 0.0;
	double ref = lon;
	Theatre_Centre(first / WDT_TOUR_SLICE, clat, ref);
	double latmin = 90.0, latmax = -90.0, lonmin = 1e9, lonmax = -1e9;
	for (int other = first; other < first + WDT_TOUR_SLICE && other < WDT_REGIONS; other++) {
		for (std::vector<float> const & ring : Geo[other].Rings) {
			for (size_t i = 0; i + 1 < ring.size(); i += 2) {
				double const east = WDT_Unwrap_Longitude(ring[i + 1], ref);
				latmin = std::min(latmin, (double)ring[i]);
				latmax = std::max(latmax, (double)ring[i]);
				lonmin = std::min(lonmin, east);
				lonmax = std::max(lonmax, east);
			}
		}
	}
	CameraType camera = Home;
	if (latmax >= latmin) {
		camera.Lat = (lat + (latmin + latmax) / 2.0) / 2.0;
		camera.Lon = lon + Wrap180((lonmin + lonmax) / 2.0 - lon) / 2.0;
	} else {
		camera.Lat = lat;
		camera.Lon = lon;
	}

	for (int step = 9; step >= 0; step--) {
		camera.Zoom = std::clamp(Home.Zoom * (1.0 + step * 0.05), ZOOM_MIN, ZOOM_MAX);
		if (EqualMode != 0) {
			// The pole lines stay out of the map band; a world lower than the band sits in its middle.
			double const s = camera.Zoom / EqualEarth::PER_DEGREE;
			double const yc = EqualEarth::Clamp_Centre_Y(EqualEarth::Y_Of(EqualEarth::Theta(camera.Lat)), s, ANCHOR_Y - MAP_TOP, MAP_BOTTOM - ANCHOR_Y);
			camera.Lat = EqualEarth::Lat_From_Theta(EqualEarth::Theta_From_Y(yc));
		} else {
			double top = 86.0 - (ANCHOR_Y - MAP_TOP) / camera.Zoom;
			double bottom = -86.0 + (MAP_BOTTOM - ANCHOR_Y) / camera.Zoom;
			if (top >= bottom) camera.Lat = std::clamp(camera.Lat, bottom, top);
		}
		camera.Lon = Wrap180(camera.Lon);

		bool others = false;
		bool visible = false;
		for (int near_region : Front) {
			if (near_region / WDT_TOUR_SLICE == region / WDT_TOUR_SLICE) continue;
			others = true;
			double rlat, rlon;
			Region_Centre(near_region, rlat, rlon);
			float x, y;
			Project(camera, rlat, rlon, x, y);
			if (x > 120.0f && x < LIST_X - 120.0f && y > MAP_TOP + 80.0f && y < MAP_BOTTOM - 80.0f) visible = true;
		}
		if (!others || visible) break;
	}
	return(camera);
}


void WdtScreenClass::Fly_To(CameraType const & target)
{
	FlyFrom = View;
	FlyTo = target;
	FlyStart = GetTickCount();
	Flying = FlyFrom != FlyTo;
}


void WdtScreenClass::Go_Overview(void)
{
	if (Holo) {
		// O / Home: zoom 1.0 on the current theatre (brief 3.2).
		Overview = true;
		HoloZoom = 1.0;
		Holo_Theatre(HoloTheatre);
		return;
	}
	Overview = true;
	Fly_To(Home);
	Dirty = true;
}


// Lays the whole tour onto one raster: GDI ground 1, Nod ground 2, and each contested territory its own code, 3 plus
// its place in Front (Front_Code), which an 8-bit cell holds for any slot of the tour.
void WdtScreenClass::Build_Territory(void)
{
	GeoStageType stage;
	for (int region = 0; region < WDT_REGIONS; region++) {
		for (std::vector<float> const & points : Geo[region].Rings) {
			GeoRingType ring;
			ring.Layer = 'T';
			ring.Key = region;
			ring.Points = points;
			stage.Rings.push_back(std::move(ring));
		}
	}
	// The tour spans the whole world: 8000 cells across keep the three-theatre tour's 0.045-degree cell and its coasts.
	Size_Grid(Territory.New, &stage, 8000.0);
	if (Territory.New.Empty()) return;

	std::vector<GeoRingType const *> gdi;
	std::vector<GeoRingType const *> nod;
	std::vector<GeoRingType const *> own[WDT_TOUR_SLOTS];
	for (GeoRingType const & ring : stage.Rings) {
		int owner = std::clamp(Tour.Territory[ring.Key].Owner, 0, 2);
		if (owner == 1) gdi.push_back(&ring);
		else if (owner == 2) nod.push_back(&ring);
		else own[ring.Key].push_back(&ring);
	}
	Rasterize(Territory.New, gdi, 1);
	Rasterize(Territory.New, nod, 2);
	for (int region : Front) {
		int const code = Front_Code(region);
		if (code >= 0) Rasterize(Territory.New, own[region], (uint8_t)code);
	}
	Territory.Any = true;
}


// The hold raster's code of a contested territory; -1 when it is not on the front or lies past what a cell holds.
int WdtScreenClass::Front_Code(int region) const
{
	auto const at = std::find(Front.begin(), Front.end(), region);
	int const code = 3 + (int)(at - Front.begin());
	return(at != Front.end() && code < OLD_TARGET ? code : -1);
}


void WdtScreenClass::Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const
{
	chosen = Selected >= 0 && Selected < (int)Front.size() ? Front_Code(Front[Selected]) : -1;
	hovered = HoverRegion >= 0 && HoverRegion < WDT_REGIONS && Tour.Territory[HoverRegion].Owner == 0 ? Front_Code(HoverRegion) : -1;
	origin_lat = 0.0;
	origin_lon = 0.0;
}


void WdtScreenClass::Select(int index)
{
	if (Front.empty()) return;
	index = (index % (int)Front.size() + (int)Front.size()) % (int)Front.size();
	if (index == Selected && !Overview) return;
	Selected = index;
	if (Holo) {
		Overview = false;
		InfoRegion = -1;
		Holo_Aim(Front[Selected]);
		HoloTheatre = Front[Selected] / WDT_TOUR_SLICE;
		Play_Sound("TargetFlyIn");
	} else if (HaveMap) {
		Overview = false;
		Fly_To(Frame_Selection());
		Play_Sound("TargetFlyIn");
	}
	if (RowsShown > 0) {
		if (Selected < Scroll) Scroll = Selected;
		if (Selected >= Scroll + RowsShown) Scroll = Selected - RowsShown + 1;
	}
	Dirty = true;
}


int WdtScreenClass::Region_At(float x, float y) const
{
	if (EqualMode != 0 && !Equal_Inside(View, x, y)) return(-1);
	for (int region = WDT_REGIONS - 1; region >= 0; region--) {
		bool inside = false;
		for (std::vector<float> const & ring : Shapes[region]) {
			size_t count = ring.size() / 2;
			for (size_t i = 0, j = count - 1; i < count; j = i++) {
				float yi = ring[i * 2 + 1];
				float yj = ring[j * 2 + 1];
				if ((yi > y) != (yj > y)) {
					float xi = ring[i * 2];
					float xj = ring[j * 2];
					if (x < xj + (y - yj) / (yi - yj) * (xi - xj)) inside = !inside;
				}
			}
		}
		if (inside) return(region);
	}
	return(-1);
}


void WdtScreenClass::Generation_Frame(void)
{
	DWORD now = GetTickCount();
	if (now - GenLastFrame < 40) return;
	GenLastFrame = now;
	Dirty = true;
	Redraw();
}


int WdtScreenClass::Deploy(void)
{
	if (Deploying || Choosing() || Selected < 0) return(-1);
	Deploying = true;
	Status.clear();
	GeneratingTour = this;
	Dirty = true;
	Redraw();

	bool built = WDT_Tour_Deploy(Front[Selected], Wdt_Call_Back);

	GeneratingTour = nullptr;
	Deploying = false;
	Keyboard->Clear();
	if (built) return(1);
	Status = "THE BATTLEFIELD COULD NOT BE BUILT";
	Reload();
	return(-1);
}


// The territory whose battlefield the screen shows, or -1.
int WdtScreenClass::Shown_Region(void) const
{
	int shown = Selected >= 0 && Selected < (int)Front.size() ? Front[Selected] : -1;
	if (Holo && InfoRegion >= 0) shown = InfoRegion;
	if ((!Holo || shown < 0) && HoverRegion >= 0) shown = HoverRegion;
	return(shown);
}


// Has the preview process made this territory's picture since the screen last looked?
bool WdtScreenClass::Find_Preview(int region)
{
	if (region < 0 || PreviewReady[region] || PreviewPaths[region][0] == '\0') return(false);
	if (GetFileAttributesA(PreviewPaths[region]) == INVALID_FILE_ATTRIBUTES) return(false);
	PreviewReady[region] = true;
	if (PreviewShown == region) PreviewShown = -1;
	return(true);
}


// The battlefields are made by the preview process, so that the map never waits for one. Only when no such process
// is at work does the screen make a missing one itself, and then only the one it shows.
bool WdtScreenClass::Preview_Step(DWORD now)
{
	if ((int)(now - PreviewNext) < 0) return(false);
	if (ModeMaps::Worker_Running()) {
		PreviewWorker = true;
		PreviewNext = now + 250;
		return(Find_Preview(Shown_Region()));
	}
	if (PreviewWorker) {
		PreviewWorker = false;
		bool found = false;
		for (int region = 0; region < WDT_REGIONS; region++) {
			if (Find_Preview(region)) found = true;
		}
		return(found);
	}
	int const shown = Shown_Region();
	if (shown < 0 || PreviewReady[shown] || PreviewPaths[shown][0] == '\0') return(false);
	Render_Preview(shown);
	return(true);
}


// Generates one territory's battlefield and caches its picture. The screen keeps drawing through the progress callback.
void WdtScreenClass::Render_Preview(int region)
{
	PreviewBusy = region;
	GeneratingTour = this;
	Dirty = true;
	Redraw();

	bool made = WDT_Tour_Render_Preview(region, Wdt_Call_Back);

	GeneratingTour = nullptr;
	PreviewBusy = -1;
	if (made) {
		PreviewReady[region] = true;
	} else {
		// Not tried again this visit.
		PreviewPaths[region][0] = '\0';
	}
	if (PreviewShown == region) PreviewShown = -1;
	PreviewNext = GetTickCount() + 150;
	Dirty = true;
}


void WdtScreenClass::Load_Preview(int region)
{
	if (region == PreviewShown) return;
	PreviewShown = region;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	memset(PreviewStarts, 0, sizeof(PreviewStarts));
	if (region < 0 || !PreviewReady[region]) return;

	MapPreviewClass preview;
	XSurface * surface = preview.Read_Raw(PreviewPaths[region]) ? preview.Get_Preview_Surface() : nullptr;
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2 || surface->Get_Width() <= 0 || surface->Get_Height() <= 0) {
		// An unreadable picture is made again.
		PreviewReady[region] = false;
		return;
	}
	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) return;
	PreviewWidth = surface->Get_Width();
	PreviewHeight = surface->Get_Height();
	PreviewPixels.assign((size_t)PreviewWidth * PreviewHeight, 0xFF000000u);
	bool is565 = Shell_Surface_Is_565();
	int stride = surface->Stride();
	for (int y = 0; y < PreviewHeight; y++) {
		uint16_t const * row = (uint16_t const *)(base + y * stride);
		uint32_t * out = &PreviewPixels[(size_t)y * PreviewWidth];
		for (int x = 0; x < PreviewWidth; x++) {
			unsigned p = row[x];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	surface->Unlock();
	memcpy(PreviewStarts, preview.Waypoints, sizeof(PreviewStarts));
}


// The battlefield in the skirmish picker's style: viewfinder corners, the full-colour picture and its numbered starts.
void WdtScreenClass::Draw_Preview(ShellCanvasClass & canvas, int region, float x, float y, float w, float h)
{
	float tick = 30.0f;
	float frame[][4] = {
		{x, y, x + tick, y}, {x, y, x, y + tick},
		{x + w, y, x + w - tick, y}, {x + w, y, x + w, y + tick},
		{x, y + h, x + tick, y + h}, {x, y + h, x, y + h - tick},
		{x + w, y + h, x + w - tick, y + h}, {x + w, y + h, x + w, y + h - tick},
	};
	for (auto const & line : frame) {
		canvas.Line(line[0], line[1], line[2], line[3], 3.0f, SHELL_WHITE);
	}

	float imagex = x + 18.0f;
	float imagey = y + 18.0f;
	float imagew = w - 36.0f;
	float imageh = h - 36.0f;
	float cx = imagex + imagew / 2.0f;
	float cy = imagey + imageh / 2.0f;
	if (region == PreviewBusy) {
		float t = GetTickCount() / 1000.0f;
		float r = std::min(60.0f, imageh / 4.0f);
		unsigned const progress = Holo_Nod() ? Holo_Palette(true).Hot : SHELL_GREEN;
		canvas.Ellipse_Outline(cx, cy - r, r, r, 3.0f, SHELL_RULE2);
		canvas.Arc(cx, cy - r, r, r, std::fmod(t * 240.0f, 360.0f), 90.0f, 6.0f, progress);
		canvas.Text(cx, cy + 16.0f, "GENERATING PREVIEW", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.14f);
		float barw = imagew * 0.6f;
		float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
		canvas.Fill(cx - barw / 2.0f, cy + 56.0f, barw, 6.0f, SHELL_RULE);
		canvas.Fill(cx - barw / 2.0f, cy + 56.0f, barw * fraction, 6.0f, progress);
		return;
	}

	Load_Preview(region);
	if (PreviewPixels.empty()) {
		char const * line = PreviewPaths[region][0] == '\0' ? "NO SET BATTLEFIELD" : (PreviewStopped ? "PREVIEW NOT MADE" : "PREVIEW PENDING");
		canvas.Text(cx, cy - 12.0f, line, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	float scale = std::min(imagew / PreviewWidth, imageh / PreviewHeight);
	float dw = PreviewWidth * scale;
	float dh = PreviewHeight * scale;
	float dx = imagex + (imagew - dw) / 2.0f;
	float dy = imagey + (imageh - dh) / 2.0f;
	canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, dx, dy, dw, dh);
	canvas.Frame(dx, dy, dw, dh, 2.0f, SHELL_RULE2);
	for (int index = 0; index < MapPreviewClass::MAX_PREVIEW_WAYPOINTS; index++) {
		if (!PreviewStarts[index].Valid) continue;
		float px = dx + PreviewStarts[index].NormX * dw;
		float py = dy + PreviewStarts[index].NormY * dh;
		canvas.Fill(px - 14.0f, py - 14.0f, 28.0f, 28.0f, SHELL_BLACK, 200);
		canvas.Frame(px - 14.0f, py - 14.0f, 28.0f, 28.0f, 3.0f, SHELL_WHITE);
		char label[8];
		snprintf(label, sizeof(label), "%d", index + 1);
		canvas.Fill(px + 20.0f, py - 14.0f, canvas.Measure(label, SHELL_FONT_MONO, 20.0f) + 14.0f, 28.0f, SHELL_BLACK, 200);
		canvas.Text(px + 27.0f, py - 11.0f, label, SHELL_FONT_MONO, 20.0f, SHELL_WHITE);
	}
}


// Both choices stay local until the player starts the tour.
int WdtScreenClass::Setup_Click(int id, int arg)
{
	Status.clear();
	if (id != HIT_START_TOUR) ConfirmReset = false;
	switch (id) {
		case HIT_BACK:
			if (!Replacing) return(0);
			Replacing = false;
			break;
		case HIT_GDI:
		case HIT_NOD:
			SetupSide = id == HIT_GDI ? 2 : 3;
			break;
		case HIT_DIFFICULTY:
			SetupDifficulty = std::clamp(arg, (int)DIFF_EASY, (int)DIFF_HARD);
			break;
		case HIT_START_TOUR:
			if (!SetupSide) break;
			if (Replacing && !ConfirmReset && !Front.empty()) {
				ConfirmReset = true;
				break;
			}
			ConfirmReset = false;
			if (!WDT_Tour_Start(SetupSide, SetupDifficulty, Replacing)) {
				Status = "Could not save the new tour.";
				break;
			}
			Replacing = false;
			Selected = -1;
			HoloTheatre = Scroll = 0;
			Reload();
			Go_Overview();
			Play_Sound("Overlay");
			Queue_Launch_Voices();
			break;
	}
	Dirty = true;
	return(-1);
}


bool WdtScreenClass::Tick(DWORD now)
{
	if (MouseX != PreviewX || MouseY != PreviewY || GlobeDrag || (Holo && PreviewZoom != HoloZoom)) {
		PreviewX = MouseX;
		PreviewY = MouseY;
		PreviewZoom = HoloZoom;
		LastMotion = now;
	}
	Theme.Play_Screen_Song(Theme.From_Name(ThemePlan::Screen_Score(Choosing() ? ThemePlan::SCREEN_TOUR_SIDE : ThemePlan::SCREEN_TOUR_MAP, true)));

	if (Choosing()) return(false);

	// The last battle's result; the shell has no speech loop, so it is driven here for a few seconds.
	static DWORD line_until = 0;
	VoxType line = WDT_Take_Pending_Line();
	if (line == VOX_WDT_CONTINENT_LOST) {
		line = Extended_Voice_Or(VOX_WDT_CONTINENT_LOST, VOX_WDT_TERRITORY_LOST);
	} else if ((line == VOX_WDT_CONTINENT_WON || line == VOX_WDT_TERRITORY_WON) && Front.empty()) {
		line = Extended_Voice_Or(VOX_WDT_TOUR_WON, line);
	}
	if (line != VOX_NONE) {
		Speak(line, true);
		line_until = now + 6000;
	}
	if (line_until != 0) {
		Speak_AI();
		if ((int)(now - line_until) >= 0) {
			line_until = 0;
		}
	} else {
		Launch_Voice_AI(now);
		Duck_For_Lines();
	}
	Discord_Presence("World Domination Tour", "On the strategic map");
	if (Holo) {
		if (line_until == 0) Territory_Voice_AI(now);
		return(Holo_Tick(now));
	}

	bool moved = Flying;
	if (Flying) {
		double t = std::clamp((GetTickCount() - FlyStart) / 1000.0, 0.0, 1.0);
		double e = t * t * (3.0 - 2.0 * t);
		if (t >= 1.0) {
			View = FlyTo;
			Flying = false;
		} else {
			View.Lat = FlyFrom.Lat + (FlyTo.Lat - FlyFrom.Lat) * e;
			View.Lon = Wrap180(FlyFrom.Lon + Wrap180(FlyTo.Lon - FlyFrom.Lon) * e);
			View.Zoom = exp(log(FlyFrom.Zoom) + (log(FlyTo.Zoom) - log(FlyFrom.Zoom)) * e);
		}
	}
	int hover = -1;
	if (HaveMap && !Deploying && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
		hover = Region_At(MouseX, MouseY);
	}
	for (int index = 0; index < (int)Front.size(); index++) {
		if (Is_Hover(HIT_MARKER, index) || Is_Hover(HIT_ROW, index)) hover = Front[index];
	}
	bool changed = hover != HoverRegion || moved;
	HoverRegion = hover;
	if (line_until == 0) Territory_Voice_AI(now);

	// The side picker shows no preview, so none is looked for under it.
	if (!PreviewStopped && !Deploying && !Flying && now - LastMotion >= 400 && !Choosing() && PreviewBusy < 0 && Preview_Step(now)) {
		changed = true;
	}

	if (changed || now - LastFrame >= 50) {
		LastFrame = now;
		return(true);
	}
	return(false);
}


void WdtScreenClass::Wheel(int id, int, int steps)
{
	if (Choosing()) return;
	if (Holo && id == HIT_GLOBE) {
		HoloZoom = std::clamp(HoloZoom * (steps > 0 ? 1.12 : 0.89), 1.0, 2.4);
		return;
	}
	if (id != HIT_ROW && !(Holo && id == HIT_FRONT_PANEL)) return;
	int most = std::max(0, (int)Front.size() - RowsShown);
	Scroll = std::clamp(Scroll - steps, 0, most);
}


int WdtScreenClass::Click(int id, int arg, int direction)
{
	if (Deploying) return(-1);
	if (Choosing()) return(Setup_Click(id, arg));
	Status.clear();

	if (Holo && id == HIT_GLOBE) {
		// A press on the globe: a drag rotates it, a click (under 5 css px of travel) picks (Holo_Tick).
		GlobeDrag = true;
		HoverRegion = -1;
		DragLastX = MouseX;
		DragLastY = MouseY;
		DragMoved = 0.0f;
		return(-1);
	}
	if (Holo && id == HIT_THEATRE) {
		Holo_Theatre(arg);
		return(-1);
	}

	// A click on the map lands in a territory rather than on a widget.
	if (id == -1 && !Holo && HaveMap && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
		int region = Region_At(MouseX, MouseY);
		for (int index = 0; region >= 0 && index < (int)Front.size(); index++) {
			if (Front[index] == region) {
				id = HIT_MARKER;
				arg = index;
			}
		}
	}

	switch (id) {
		case HIT_ROW:
		case HIT_MARKER:
			if (arg == Selected && !Overview) return(Deploy());
			Select(arg);
			return(-1);

		case HIT_DEPLOY:
			return(Deploy());

		case HIT_BACK:
			return(0);

		case HIT_NEW_TOUR:
			Replacing = true;
			SetupSide = 0;
			SetupDifficulty = DIFF_NORMAL;
			GlobeDrag = PendingDeploy = false;
			HoloHover = HoverRegion = -1;
			Dirty = true;
			return(-1);
	}
	return(-1);
}


int WdtScreenClass::Key(int code, int key)
{
	if (Deploying) return(-1);
	if (Choosing()) {
		switch (code) {
			case VK_ESCAPE:
				if (!ConfirmReset) return(Setup_Click(HIT_BACK, 0));
				ConfirmReset = false;
				Dirty = true;
				return(-1);
			case 'G': case VK_LEFT: return(Setup_Click(HIT_GDI, 0));
			case 'N': case VK_RIGHT: return(Setup_Click(HIT_NOD, 0));
			case '1': case '2': case '3': return(Setup_Click(HIT_DIFFICULTY, code - '1'));
			case VK_UP: return(Setup_Click(HIT_DIFFICULTY, SetupDifficulty - 1));
			case VK_DOWN: return(Setup_Click(HIT_DIFFICULTY, SetupDifficulty + 1));
			case VK_RETURN: case VK_SPACE: return(Setup_Click(HIT_START_TOUR, 0));
		}
		return(-1);
	}
	switch (code) {
		case VK_ESCAPE:
			return(0);

		case VK_LEFT:
		case VK_UP:
			Select(Selected - 1);
			return(-1);

		case VK_RIGHT:
		case VK_DOWN:
		case VK_TAB:
			Select(Selected + 1);
			return(-1);

		case VK_RETURN:
		case VK_SPACE:
			return(Deploy());

		case 'O':
		case VK_HOME:
			if (HaveMap || Holo) Go_Overview();
			return(-1);

		case VK_F1:
		case VK_F2:
		case VK_F3:
		case VK_F4:
		case VK_F5:
		case VK_F6:
		case VK_F7:
		case VK_F8:
		case VK_F9:
		case VK_F10:
		case VK_F11:
		case VK_F12:
			// The theatres on the function keys in table order, so 1-9 keep picking front rows (brief 9 item 7, owner
			// question 2).
			if (Holo && (key & (WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT)) == 0 && code - VK_F1 < WDT_TOUR_CONTINENTS) {
				Holo_Theatre(code - VK_F1);
			}
			return(-1);

		case VK_PRIOR:
		case VK_NEXT:
			// The previous and the next theatre, round the table.
			if (Holo) Holo_Theatre((HoloTheatre + (code == VK_NEXT ? 1 : WDT_TOUR_CONTINENTS - 1)) % WDT_TOUR_CONTINENTS);
			return(-1);

		case 'R':
			if (!Choosing()) return(Click(HIT_NEW_TOUR, 0, 1));
			return(-1);
	}
	if (code >= '1' && code <= '9' && code - '1' < (int)Front.size()) {
		Select(code - '1');
	}
	return(-1);
}


// Outlines the held ground and the contested territories, and keeps their shapes on screen for the mouse to find.
// The chosen territory pulses, so it is drawn every frame (chosen_only), over the rest, which a still view keeps
// in the map base; with FullBorders every outline is drawn in one pass, in territory order, as the first build did.
// Projects one territory ring into Shapes[region] in Equal Earth. The ring is moved a whole turn to lie nearest the
// central meridian; a ring that then crosses the world's edge meridian is also drawn a turn the other way, and each
// copy is cut at the edge, so the outline, the fill and the mouse agree on both sides. 'box' is the ring's
// latitude and longitude bounds (Geo[].Bounds) for the off-screen test. 'yk' is the ring's point cache
// (WdtGeoType::EqualYK), filled here the first time.
void WdtScreenClass::Equal_Ring(std::vector<float> const & ring, float const * box, int region, std::vector<double> & yk)
{
	EqualFrameType const f = Equal_Frame(View);
	size_t const count = ring.size() / 2;
	if (count < 3) return;
	double lonmin = 1e9, lonmax = -1e9, latmin = 1e9, latmax = -1e9;
	if (box != nullptr) {
		latmin = box[0]; latmax = box[1]; lonmin = box[2]; lonmax = box[3];
	} else {
		for (size_t i = 0; i < count; i++) {
			latmin = std::min(latmin, (double)ring[i * 2]);
			latmax = std::max(latmax, (double)ring[i * 2]);
			lonmin = std::min(lonmin, (double)ring[i * 2 + 1]);
			lonmax = std::max(lonmax, (double)ring[i * 2 + 1]);
		}
	}
	double const centre = (lonmin + lonmax) * 0.5 - f.LonC;
	double const shift = Wrap180(centre) - centre;
	double const lo = lonmin - f.LonC + shift;
	double const hi = lonmax - f.LonC + shift;
	double shifts[2] = {shift, 0.0};
	int copies = 1;
	if (lo < -180.0) {shifts[1] = shift + 360.0; copies = 2;}
	else if (hi > 180.0) {shifts[1] = shift - 360.0; copies = 2;}
	bool const cut = copies == 2;

	double const t0 = EqualEarth::Theta(latmin);
	double const t1 = EqualEarth::Theta(latmax);
	double const kfar = std::min(EqualEarth::K_Of(t0), EqualEarth::K_Of(t1)) * EqualEarth::DEGREE;
	double const knear = (latmin <= 0.0 && latmax >= 0.0 ? EqualEarth::K_Of(0.0) : std::max(EqualEarth::K_Of(t0), EqualEarth::K_Of(t1))) * EqualEarth::DEGREE;
	double const ytop = ANCHOR_Y - (EqualEarth::Y_Of(t1) - f.Yc) * f.S;
	double const ybottom = ANCHOR_Y - (EqualEarth::Y_Of(t0) - f.Yc) * f.S;

	std::vector<double> & lat = RingLat;
	std::vector<double> & east = RingEast;
	std::vector<double> & clipped_lat = ClipLat;
	std::vector<double> & clipped_east = ClipEast;
	std::vector<float> & points = RingPoints;
	for (int copy = 0; copy < copies; copy++) {
		double const a = std::max(lo + shifts[copy] - shift, -180.0);
		double const b = std::min(hi + shifts[copy] - shift, 180.0);
		if (!FullBorders) {
			double const x0 = ANCHOR_X + (std::min(a * knear, a * kfar) - f.Xc) * f.S;
			double const x1 = ANCHOR_X + (std::max(b * knear, b * kfar) - f.Xc) * f.S;
			if (x1 < -16.0 || x0 > SHELL_DESIGN_WIDTH + 16.0 || ybottom < -16.0 || ytop > SHELL_DESIGN_HEIGHT + 16.0) continue;
		}
		if (!cut) {
			// The ring's own points: plane height and X per radian from the cache, the same arithmetic as Forward.
			if (yk.size() != count * 2) {
				yk.resize(count * 2);
				for (size_t i = 0; i < count; i++) {
					double const t = EqualEarth::Theta(ring[i * 2]);
					yk[i * 2] = EqualEarth::Y_Of(t);
					yk[i * 2 + 1] = EqualEarth::K_Of(t);
				}
			}
			points.clear();
			float lastx = 0.0f;
			float lasty = 0.0f;
			for (size_t i = 0; i < count; i++) {
				double const e = ring[i * 2 + 1] - f.LonC + shifts[copy];
				float const x = (float)(ANCHOR_X + (yk[i * 2 + 1] * e * EqualEarth::DEGREE - f.Xc) * f.S);
				float const y = (float)(ANCHOR_Y - (yk[i * 2] - f.Yc) * f.S);
				if (!FullBorders && i > 0 && i + 1 < count && fabs(x - lastx) < 1.0f && fabs(y - lasty) < 1.0f) continue;
				points.push_back(x);
				points.push_back(y);
				lastx = x;
				lasty = y;
			}
			Shapes[region].push_back(points);
			continue;
		}
		lat.clear();
		east.clear();
		for (size_t i = 0; i < count; i++) {
			lat.push_back(ring[i * 2]);
			east.push_back(ring[i * 2 + 1] - f.LonC + shifts[copy]);
		}
		if (cut) {
			// Sutherland-Hodgman against east <= 180 and east >= -180, in the latitude-longitude plane.
			for (int side = -1; side <= 1; side += 2) {
				double const limit = 180.0 * side;
				auto inside = [side, limit](double e) {return(side > 0 ? e <= limit : e >= limit);};
				clipped_lat.clear();
				clipped_east.clear();
				size_t const n = lat.size();
				for (size_t i = 0; i < n; i++) {
					size_t const j = (i + n - 1) % n;
					bool const in_i = inside(east[i]);
					bool const in_j = inside(east[j]);
					if (in_i != in_j) {
						double const u = (limit - east[j]) / (east[i] - east[j]);
						clipped_lat.push_back(lat[j] + (lat[i] - lat[j]) * u);
						clipped_east.push_back(limit);
					}
					if (in_i) {
						clipped_lat.push_back(lat[i]);
						clipped_east.push_back(east[i]);
					}
				}
				lat.swap(clipped_lat);
				east.swap(clipped_east);
				if (lat.size() < 3) break;
			}
			if (lat.size() < 3) continue;
		}
		points.clear();
		float lastx = 0.0f;
		float lasty = 0.0f;
		size_t const n = lat.size();
		for (size_t i = 0; i < n; i++) {
			double px, py;
			EqualEarth::Forward(lat[i], east[i], px, py);
			float const x = (float)(ANCHOR_X + (px - f.Xc) * f.S);
			float const y = (float)(ANCHOR_Y - (py - f.Yc) * f.S);
			if (!FullBorders && i > 0 && i + 1 < n && fabs(x - lastx) < 1.0f && fabs(y - lasty) < 1.0f) continue;
			points.push_back(x);
			points.push_back(y);
			lastx = x;
			lasty = y;
		}
		Shapes[region].push_back(points);
	}
}


void WdtScreenClass::Draw_Borders(ShellCanvasClass & canvas, bool chosen_only)
{
	float pulse = 0.5f + 0.5f * (float)sin((GetTickCount() % 1600) / 1600.0 * 2.0 * PI);
	float wrap = (float)(180.0 * View.Zoom_X());
	double const zoom_x = View.Zoom_X();
	int chosen_region = Selected >= 0 ? Front[Selected] : -1;
	auto stroke = [&](int region, std::vector<float> const & points) {
		int count = (int)(points.size() / 2);
		int owner = Tour.Territory[region].Owner;
		if (owner == 0) {
			bool chosen = region == chosen_region;
			bool hover = region == HoverRegion;
			float thick = chosen ? 6.0f : (hover ? 5.0f : 4.0f);
			int alpha = (int)(chosen ? 170 + 85 * pulse : (hover ? 240 : 190));
			canvas.Polyline(points.data(), count, thick, chosen ? SHELL_WHITE : SHELL_GREEN, alpha, true);
			if (chosen) canvas.Polyline(points.data(), count, 3.0f, SHELL_GREEN, 255, true);
		} else {
			canvas.Polyline(points.data(), count, region == HoverRegion ? 4.0f : 2.0f, owner == 1 ? SHELL_AMBER : SHELL_RED, region == HoverRegion ? 230 : 150, true);
		}
	};
	if (chosen_only) {
		if (FullBorders || chosen_region < 0) return;
		for (std::vector<float> const & points : Shapes[chosen_region]) stroke(chosen_region, points);
		return;
	}

	// The coast-fitted rings hold about 60,000 points over the tour. Each is drawn from the coarsest
	// simplified copy that stays within WDT_RING_UNITS design units at this zoom; a ring wholly off
	// the screen is neither drawn nor kept for the mouse; and a point within a design unit of the last
	// one kept adds nothing at any display size.
	int level = -1;
	for (int at = 0; at < WDT_RING_LEVELS && !FullBorders; at++) {
		if (WDT_RING_TOLERANCE[at] * View.Zoom <= WDT_RING_UNITS) level = at;
	}
	std::vector<float> points;
	for (int region = 0; region < WDT_REGIONS; region++) {
		Shapes[region].clear();
		size_t first_shape = 0;
		WdtGeoType const & geo = Geo[region];
		for (size_t index = 0; index < geo.Rings.size(); index++) {
			bool simple = level >= 0 && index < geo.Simple[level].size();
			std::vector<float> const & ring = simple ? geo.Simple[level][index] : geo.Rings[index];

			if (EqualMode != 0) {
				std::vector<std::vector<double>> & cache = Geo[region].EqualYK[simple ? level + 1 : 0];
				if (cache.size() != geo.Rings.size()) cache.resize(geo.Rings.size());
				Equal_Ring(ring, index * 4 + 3 < geo.Bounds.size() ? &geo.Bounds[index * 4] : nullptr, region, cache[index]);
				if (region != chosen_region || FullBorders) {
					for (size_t at = first_shape; at < Shapes[region].size(); at++) stroke(region, Shapes[region][at]);
				}
				first_shape = Shapes[region].size();
				continue;
			}
			if (!FullBorders && index * 4 + 3 < geo.Bounds.size()) {
				float const * box = &geo.Bounds[index * 4];
				double half = (box[3] - box[2]) / 2.0;
				double east = Wrap180((box[2] + box[3]) / 2.0 - View.Lon);
				double x0 = ANCHOR_X + (east - half) * zoom_x;
				double x1 = ANCHOR_X + (east + half) * zoom_x;
				double y0 = ANCHOR_Y - (box[1] - View.Lat) * View.Zoom;
				double y1 = ANCHOR_Y - (box[0] - View.Lat) * View.Zoom;
				if (x1 < -16.0 || x0 > SHELL_DESIGN_WIDTH + 16.0 || y1 < -16.0 || y0 > SHELL_DESIGN_HEIGHT + 16.0) continue;
			}
			points.clear();
			size_t count = ring.size() / 2;
			float firstx = 0.0f;
			float lastx = 0.0f;
			float lasty = 0.0f;
			for (size_t i = 0; i < count; i++) {
				float x = 0.0f;
				float y = 0.0f;
				Project(View, ring[i * 2], ring[i * 2 + 1], x, y);
				if (i == 0) firstx = x;
				if (fabs(x - firstx) > wrap) x += x > firstx ? -2.0f * wrap : 2.0f * wrap;
				if (!FullBorders && i > 0 && i + 1 < count && fabs(x - lastx) < 1.0f && fabs(y - lasty) < 1.0f) continue;
				points.push_back(x);
				points.push_back(y);
				lastx = x;
				lasty = y;
			}
			Shapes[region].push_back(points);
			if (region != chosen_region || FullBorders) stroke(region, points);
		}
	}
}


// The Earth, the graticule and the outlines but the chosen one. A still view copies them in from
// the last frame; any change of view, display size, focus, side or holder draws them again.
void WdtScreenClass::Draw_Map_Base(ShellCanvasClass & canvas)
{
	BaseKeyType key;
	key.Width = canvas.Get_Width();
	key.Height = canvas.Get_Height();
	key.View = View;
	key.Chosen = Selected >= 0 ? Front[Selected] : -1;
	key.Hover = HoverRegion;
	key.Side = Tour.Side;
	for (int region = 0; region < WDT_REGIONS; region++) {
		key.Owners = key.Owners * 31u + (unsigned)(Tour.Territory[region].Owner + 1);
	}
	size_t const count = (size_t)key.Width * key.Height;
	if (!FullBorders && key == BaseKey && BaseCache.size() == count) {
		canvas.Sync();
		memcpy(canvas.Get_Pixels(), BaseCache.data(), count * sizeof(uint32_t));
		return;
	}
	Draw_Earth(canvas, View, 1e9);
	Draw_Graticule(canvas, View);
	canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
	Draw_Borders(canvas, false);
	canvas.Clear_Clip();
	if (FullBorders) {
		BaseKey = BaseKeyType();
		return;
	}
	canvas.Sync();
	BaseCache.assign(canvas.Get_Pixels(), canvas.Get_Pixels() + count);
	BaseKey = key;
}


void WdtScreenClass::Draw_Markers(ShellCanvasClass & canvas)
{
	unsigned accent = Accent();
	float pulse = 0.5f + 0.5f * (float)sin((GetTickCount() % 1600) / 1600.0 * 2.0 * PI);

	FlatLabels.Markers.clear();
	FlatLabels.Labels.clear();
	struct SpotType {int Index; float X; float Y;};
	std::vector<SpotType> spots;
	for (int index = 0; index < (int)Front.size(); index++) {
		int region = Front[index];
		if (!Geo[region].Placed) continue;
		float x = 0.0f;
		float y = 0.0f;
		if (!Project(View, Geo[region].Lat, Geo[region].Lon, x, y)) continue;
		FlatLabels.Markers.push_back({x, y, 85});
		spots.push_back({index, x, y});
	}
	std::stable_partition(spots.begin(), spots.end(), [this](SpotType const & spot) {return(spot.Index != Selected);});

	for (auto it = spots.rbegin(); it != spots.rend(); ++it) {
		int const index = it->Index, region = Front[index];
		bool const chosen = index == Selected;
		bool const hover = Is_Hover(HIT_MARKER, index) || Is_Hover(HIT_ROW, index) || HoverRegion == region;
		Draw_Map_Tag(canvas, FlatLabels, it->X, it->Y, 42, Code(region),
			chosen ? Shell_Upper(Tour.Territory[region].Name) : "", chosen ? accent : (hover ? SHELL_WHITE : SHELL_SOFT), 255);
	}
	for (SpotType const & spot : spots) {
		int index = spot.Index;
		int region = Front[index];
		float x = spot.X;
		float y = spot.Y;

		bool chosen = index == Selected;
		bool hover = Is_Hover(HIT_MARKER, index) || Is_Hover(HIT_ROW, index) || HoverRegion == region;
		unsigned ink = chosen ? accent : (hover ? SHELL_WHITE : SHELL_SOFT);
		float r = chosen ? 34.0f + 8.0f * pulse : 26.0f;
		canvas.Ellipse_Outline(x, y, r, r, chosen ? 5.0f : 3.0f, ink);
		float tick = r + 18.0f;
		canvas.Line(x - tick, y, x - r + 6.0f, y, 3.0f, ink);
		canvas.Line(x + r - 6.0f, y, x + tick, y, 3.0f, ink);
		canvas.Line(x, y - tick, x, y - r + 6.0f, 3.0f, ink);
		canvas.Line(x, y + r - 6.0f, x, y + tick, 3.0f, ink);
		canvas.Ellipse(x, y, chosen ? 9.0f : 7.0f, chosen ? 9.0f : 7.0f, ink);
		Hit(x - 60.0f, y - 60.0f, 120.0f, 120.0f, HIT_MARKER, index);
	}
}


// Names the territory under the cursor, held or not, in the plate along the bottom of the map.
void WdtScreenClass::Draw_Plate(ShellCanvasClass & canvas)
{
	if (HoverRegion < 0) return;
	WDTTourTerritoryType const & info = Tour.Territory[HoverRegion];
	unsigned ink = info.Owner == 1 ? SHELL_AMBER : (info.Owner == 2 ? SHELL_RED : SHELL_WHITE);
	char const * holder = info.Owner == 1 ? "GDI HELD" : (info.Owner == 2 ? "NOD HELD" : "CONTESTED");
	float const h = 120.0f;
	ShellTip::Box const bounds = Map_Card_Bounds(false);
	ShellTip::Box box = {bounds.X, bounds.Y + bounds.H - h, bounds.W * 0.5f, h};
	for (float share : {1.0f, 0.5f, 0.35f}) {
		if (FlatLabels.Place_Card(bounds, bounds.W * share, h, box)) break;
	}
	float const x = box.X, y = box.Y, w = box.W;
	canvas.Fill(x, y, w, h, SHELL_BLACK, 225);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);
	canvas.Fill(x, y, 10.0f, h, ink);
	std::string head = Code(HoverRegion) + "  " SHELL_DOT "  " + Continent(HoverRegion) + "  " SHELL_DOT "  " + holder;
	canvas.Text(x + 34.0f, y + 20.0f, Fit(canvas, head.c_str(), SHELL_FONT_MONO, 22.0f, w - 70.0f, 0.14f).c_str(), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(x + 34.0f, y + 58.0f, Fit(canvas, Shell_Upper(info.Name).c_str(), SHELL_FONT_DISPLAY, 38.0f, w - 70.0f, 0.06f).c_str(), SHELL_FONT_DISPLAY, 38.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
}


float WdtScreenClass::Draw_List(ShellCanvasClass & canvas, float x, float y, float w, float maxh)
{
	unsigned accent = Accent();
	float rowh = 132.0f;
	float headh = 70.0f;
	RowsShown = std::max(1, (int)((maxh - headh - 24.0f) / rowh));
	int shown = std::min((int)Front.size(), RowsShown);
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Front.size() - RowsShown));
	float h = headh + rowh * std::max(shown, 1) + 24.0f;
	Panel(canvas, x, y, w, h);

	char title[64];
	snprintf(title, sizeof(title), "CONTESTED TERRITORIES (%d)", (int)Front.size());
	float ry = Panel_Head(canvas, x, y, w, "FRONT", title, accent) + 12.0f;
	if (Front.empty()) {
		canvas.Text(x + 36.0f, ry + 30.0f, "NO CONTESTED TERRITORY LEFT", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		return(y + h);
	}

	// The list holds more rows than it shows: a scroll bar in the right margin says where it stands.
	if ((int)Front.size() > shown) {
		float track = rowh * shown - 12.0f;
		float thumb = std::max(40.0f, track * shown / (float)Front.size());
		float at = (track - thumb) * Scroll / (float)std::max(1, (int)Front.size() - shown);
		canvas.Fill(x + w - 11.0f, ry, 4.0f, track, SHELL_RULE);
		canvas.Fill(x + w - 11.0f, ry + at, 4.0f, thumb, accent);
	}

	for (int row = 0; row < shown; row++) {
		int index = Scroll + row;
		int region = Front[index];
		WDTTourTerritoryType const & info = Tour.Territory[region];
		bool chosen = index == Selected;
		bool hover = Is_Hover(HIT_ROW, index) || Is_Hover(HIT_MARKER, index) || HoverRegion == region;
		float rx = x + 16.0f;
		float rw = w - 32.0f;
		float rh = rowh - 12.0f;
		if (chosen) {
			canvas.Fill(rx, ry, rw, rh, SHELL_PANEL2);
			canvas.Fill(rx, ry, 8.0f, rh, accent);
		} else if (hover) {
			canvas.Fill(rx, ry, rw, rh, SHELL_PANEL2, 160);
		}
		if (hover) canvas.Frame(rx, ry, rw, rh, 2.0f, SHELL_RULE2);
		Hit(rx, ry, rw, rh, HIT_ROW, index);

		float tx = rx + 36.0f;
		float tw = rw - 64.0f;
		canvas.Text(tx, ry + 14.0f, Code(region).c_str(), SHELL_FONT_MONO, 22.0f, chosen ? accent : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string profile = Shell_Upper(info.Profile);
		canvas.Text(tx + tw, ry + 14.0f, Fit(canvas, profile.c_str(), SHELL_FONT_MONO, 20.0f, tw - 330.0f, 0.12f).c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		Marquee(canvas, tx, ry + 46.0f, tw, Shell_Upper(info.Name).c_str(), SHELL_FONT_DISPLAY, 34.0f, chosen ? SHELL_WHITE : SHELL_SOFT, 0.06f);
		char facts[96];
		snprintf(facts, sizeof(facts), "TECH %d  " SHELL_DOT "  %d CR  " SHELL_DOT "  %s", info.Tech, info.Credits, info.Players >= 4 ? "2 V 2" : "1 V 1");
		canvas.Text(tx, ry + 92.0f, facts, SHELL_FONT_MONO, 20.0f, chosen ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		ry += rowh;
	}
	return(y + h);
}


void WdtScreenClass::Draw_Setup(ShellCanvasClass & canvas)
{
	constexpr float centre = SHELL_DESIGN_WIDTH / 2.0f;
	constexpr float left = centre - 1060.0f;
	canvas.Fill(-Band_X(), -Band_Y(), SHELL_DESIGN_WIDTH + 2.0f * Band_X(), SHELL_DESIGN_HEIGHT + 2.0f * Band_Y(), 0x05080A, Holo ? 98 : 255);
	canvas.Text(centre, 244, "WORLD DOMINATION TOUR", SHELL_FONT_DISPLAY, 74, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.06f);
	canvas.Text(centre, 424, "CHOOSE YOUR SIDE", SHELL_FONT_MONO, 36, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.15f);
	for (int i = 0; i < 2; ++i) {
		bool const nod = i == 1;
		int const id = nod ? HIT_NOD : HIT_GDI;
		bool const chosen = SetupSide == 2 + i;
		bool const hover = Is_Hover_Id(id);
		unsigned const ink = nod ? 0xFF5652 : 0xFFCA55;
		float const x = left + i * 1080;
		float const cx = x + 520;
		float const size = 456;
		canvas.Fill(x, 530, 1040, 766, 0x070A0C, 186);
		canvas.Fill_Radial_Gradient(cx, 850, 520, 500, ink, chosen ? 128 : hover ? 90 : 54, chosen ? 50 : 24, 0.5f);
		canvas.Fill(x, 1290, 1040, 6, ink, chosen ? 255 : hover ? 180 : 64);
		if (chosen) {
			canvas.Frame(x, 530, 1040, 766, 3, ink);
			Icon(canvas, SHELL_ICON_ONLINE, x + 975, 595, 27, ink);
		}
		if (!PageLogos.Add(canvas, i, Holo_Side_Spin(nod), cx - size / 2, 620, size, chosen || hover)) {
			auto const mark = nod ? HOLO_MARK_NOD : HOLO_MARK_GDI;
			Holo_Draw_Mark(canvas, mark, cx - Holo_Mark_Width(mark, size) / 2, 620, size, ink);
		}
		canvas.Text(cx, 1152, nod ? "BROTHERHOOD OF NOD" : "GDI", SHELL_FONT_DISPLAY, 44, chosen || hover ? ink : SHELL_WHITE, SHELL_ALIGN_CENTER, 0.04f);
		Hit(x, 530, 1040, 766, id);
	}

	canvas.Text(centre, 1396, "DIFFICULTY", SHELL_FONT_MONO, 34, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.15f);
	char const * const difficulty[] = {"EASY", "MEDIUM", "HARD"};
	for (int i = 0; i < 3; ++i) {
		float const x = left + i * 716;
		// The holotable's tour page is unskinned, so the chosen tab takes the scheme's lit mark.
		bool const on = SetupDifficulty == i;
		ShellFocusInkType const mark = on && Holo ? Shell_Focus(canvas, x, 1484, 688, 122, Holo_Focus_Palette(Holo_Palette(Holo_Nod())))
			: Shell_Open_Tab(canvas, x, 1484, 688, 122, on, Is_Hover(HIT_DIFFICULTY, i));
		canvas.Text(x + 344, 1522, difficulty[i], SHELL_FONT_DISPLAY, 38, mark.Ink, SHELL_ALIGN_CENTER, 0.06f);
		Hit(x, 1484, 688, 122, HIT_DIFFICULTY, i);
	}
	if (ConfirmReset || !Status.empty()) {
		canvas.Text(centre, 1680, ConfirmReset ? "Replace your current tour?" : Status.c_str(), SHELL_FONT_BODY_BOLD, 40, SHELL_AMBER, SHELL_ALIGN_CENTER);
	}
	Button(canvas, left, 1800, 548, 116, "BACK", HIT_BACK, 0, false);
	Button(canvas, centre + 380, 1800, 680, 116, ConfirmReset ? "CONFIRM" : "START TOUR", HIT_START_TOUR, 0, true, SetupSide != 0);
}


float WdtScreenClass::Draw_Pills(ShellCanvasClass & canvas, float x, float y, float w, std::vector<std::pair<std::string, bool>> const & pills)
{
	float cx = x;
	float cy = y;
	for (auto const & pill : pills) {
		float pw = canvas.Measure(pill.first.c_str(), SHELL_FONT_MONO, 20.0f, 0.12f) + 36.0f;
		if (cx + pw > x + w) {
			cx = x;
			cy += 56.0f;
		}
		canvas.Fill(cx, cy, pw, 44.0f, SHELL_PANEL2);
		canvas.Frame(cx, cy, pw, 44.0f, 2.0f, SHELL_RULE);
		canvas.Text(cx + 18.0f, cy + 12.0f, pill.first.c_str(), SHELL_FONT_MONO, 20.0f, pill.second ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		cx += pw + 10.0f;
	}
	return(cy + 44.0f);
}


void WdtScreenClass::Draw_Inspector(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	if (h < 260.0f) return;
	Panel(canvas, x, y, w, h);
	int region = HoverRegion >= 0 ? HoverRegion : (Selected >= 0 ? Front[Selected] : -1);
	float ry = Panel_Head(canvas, x, y, w, "INFO", region >= 0 ? "TERRITORY" : "THE TOUR", SHELL_SOFT) + 20.0f;
	float tx = x + 36.0f;
	float tw = w - 72.0f;

	if (region >= 0) {
		WDTTourTerritoryType const & info = Tour.Territory[region];
		unsigned ink = info.Owner == 1 ? SHELL_AMBER : (info.Owner == 2 ? SHELL_RED : SHELL_MUTED);
		char const * holder = info.Owner == 1 ? "GDI HELD" : (info.Owner == 2 ? "NOD HELD" : "CONTESTED");
		std::string head = Code(region) + "  " SHELL_DOT "  " + Continent(region) + "  " SHELL_DOT "  " + holder;
		canvas.Text(tx, ry, Fit(canvas, head.c_str(), SHELL_FONT_MONO, 22.0f, tw, 0.14f).c_str(), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
		ry += 40.0f;
		Marquee(canvas, tx, ry, tw, Shell_Upper(info.Name).c_str(), SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, 0.06f);
		ry += 64.0f;
		if (info.Profile[0] != '\0') {
			canvas.Text(tx, ry, Fit(canvas, Shell_Upper(info.Profile).c_str(), SHELL_FONT_MONO, 22.0f, tw, 0.14f).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.14f);
			ry += 40.0f;
		}
		std::string const opposed = Opponent_Line(region);
		if (!opposed.empty()) {
			canvas.Text(tx, ry, Fit(canvas, opposed.c_str(), SHELL_FONT_MONO, 20.0f, tw, 0.14f).c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			ry += 36.0f;
		}
		std::string const challenge = Challenge_Line(region);
		if (!challenge.empty()) {
			canvas.Text(tx, ry, Fit(canvas, challenge.c_str(), SHELL_FONT_MONO, 20.0f, tw, 0.14f).c_str(), SHELL_FONT_MONO, 20.0f, info.ChallengeMet ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			ry += 36.0f;
		}
		if (info.Summary[0] != '\0') {
			std::vector<std::string> lines = Shell_Wrap(canvas, info.Summary, SHELL_FONT_BODY, 26.0f, tw);
			for (int line = 0; line < (int)lines.size() && line < 3; line++) {
				canvas.Text(tx, ry, lines[line].c_str(), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
				ry += 36.0f;
			}
			ry += 8.0f;
		}

		char tech[24];
		snprintf(tech, sizeof(tech), "TECH %d", info.Tech);
		char credits[24];
		snprintf(credits, sizeof(credits), "%d CR", info.Credits);
		char units[24];
		snprintf(units, sizeof(units), "%d UNITS", info.Units);
		std::vector<std::pair<std::string, bool>> pills = {
			{tech, true}, {credits, true}, {info.Players >= 4 ? "2 V 2" : "1 V 1", true}, {units, true},
			{info.Bases ? "BASES" : "NO BASES", info.Bases},
			{info.AllowMCV ? "MCV" : "NO MCV", info.AllowMCV},
			{info.Superweapons ? "SUPERWEAPONS" : "NO SUPERWEAPONS", info.Superweapons},
		};
		if (info.IonStorms) pills.push_back({"ION STORMS", true});
		if (info.Capital) pills.push_back({"CAPITAL", true});
		ry = Draw_Pills(canvas, tx, ry, tw, pills) + 24.0f;
	}

	// The battlefield takes the room left; the theatre subtotals close up beneath it, or give way when it is short.
	float totalsh = 38.0f + 56.0f * (WDT_TOUR_CONTINENTS - 1);
	float gap = 56.0f;
	if (region < 0 && ry + totalsh - 10.0f >= y + h) {
		totalsh = 24.0f + 36.0f * WDT_TOUR_CONTINENTS;
		gap = 36.0f;
	}
	if (region >= 0) {
		float room = y + h - 24.0f - ry;
		float minimum = 240.0f;
		if (room - (24.0f + 36.0f * WDT_TOUR_CONTINENTS) >= minimum) {
			totalsh = 24.0f + 36.0f * WDT_TOUR_CONTINENTS;
			gap = 36.0f;
		} else {
			totalsh = 0.0f;
		}
		float ph = room - totalsh - (totalsh > 0.0f ? 24.0f : 0.0f);
		if (ph >= minimum) {
			Draw_Preview(canvas, region, x + 24.0f, ry, w - 48.0f, ph);
			ry += ph + 24.0f;
		} else {
			totalsh = 38.0f + 56.0f * WDT_TOUR_CONTINENTS;
			gap = 56.0f;
		}
	}

	// One tour over every theatre, with each theatre's share as secondary text.
	if (totalsh > 0.0f && ry + totalsh - 10.0f < y + h) {
		float sy = y + h - totalsh;
		canvas.Fill(x + 24.0f, sy - 12.0f, w - 48.0f, 2.0f, SHELL_RULE);
		for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
			char line[128];
			canvas.Text(tx, sy + part * gap, Continent(part * WDT_TOUR_SLICE), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			snprintf(line, sizeof(line), "GDI %d   NOD %d   FRONT %d   CH %d", PartCounts[part][1], PartCounts[part][2], PartCounts[part][0], Challenges_Met(part));
			canvas.Text(tx + tw, sy + part * gap, line, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.14f);
		}
	}
}


void WdtScreenClass::Draw_Generating(ShellCanvasClass & canvas)
{
	canvas.Fill(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SHELL_BLACK, 200);
	float cx = SHELL_DESIGN_WIDTH / 2.0f;
	float cy = SHELL_DESIGN_HEIGHT / 2.0f;
	float t = GetTickCount() / 1000.0f;
	unsigned const progress = Holo_Nod() ? Holo_Palette(true).Hot : SHELL_GREEN;
	canvas.Ellipse_Outline(cx, cy - 60.0f, 120.0f, 120.0f, 3.0f, SHELL_RULE2);
	canvas.Arc(cx, cy - 60.0f, 120.0f, 120.0f, std::fmod(t * 240.0f, 360.0f), 90.0f, 8.0f, progress);
	canvas.Text(cx, cy + 100.0f, "GENERATING TERRAIN", SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.12f);
	float barw = 900.0f;
	float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
	canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw, 8.0f, SHELL_RULE);
	canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw * fraction, 8.0f, progress);
	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", RMGProgressPercent);
	canvas.Text(cx, cy + 200.0f, percent, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
}


void WdtScreenClass::Draw_Footer(ShellCanvasClass & canvas)
{
	bool won = Front.empty();
	bool ready = Selected >= 0;
	float y = SHELL_FOOT_Y;
	float h = SHELL_FOOT_H;
	float x = SHELL_MARGIN;

	Button(canvas, x, y, SHELL_BACK_W, h, "MAIN MENU", HIT_BACK, 0, false);
	x += SHELL_BACK_W + 24.0f;

	float newtourw = SHELL_SECOND_W;
	float deployw = SHELL_MAIN_W;
	float statusw = SHELL_CONTENT_W - SHELL_BACK_W - newtourw - deployw - 3 * 24.0f;
	Panel(canvas, x, y, statusw, h);

	std::string status;
	bool error = !Status.empty();
	if (error) {
		status = Status;
	} else if (won && Counts[1] == Counts[2]) {
		status = "THE WORLD IS DIVIDED  " SHELL_DOT "  START A NEW TOUR";
	} else if (won) {
		status = std::string(Counts[1] > Counts[2] ? "GDI" : "NOD") + " HOLDS THE WORLD  " SHELL_DOT "  START A NEW TOUR";
	} else if (PreviewBusy >= 0) {
		status = "PREPARING THE BATTLEFIELD PREVIEW";
	} else {
		status = "SELECT A CONTESTED TERRITORY";
	}
	bool warn = error;
	Icon(canvas, warn ? SHELL_ICON_WARNING : (ready ? SHELL_ICON_ONLINE : SHELL_ICON_WAITING), x + 50.0f, y + h / 2.0f, 15.0f, warn ? SHELL_AMBER : (ready ? SHELL_GREEN : SHELL_MUTED));

	// The key for whatever is under the cursor.
	char const * key = nullptr;
	if (Is_Hover_Id(HIT_BACK)) key = "ESC";
	else if (Is_Hover_Id(HIT_DEPLOY)) key = "ENTER";
	else if (Is_Hover_Id(HIT_NEW_TOUR)) key = "R";
	else if (Is_Hover_Id(HIT_ROW) || Is_Hover_Id(HIT_MARKER)) key = "1" SHELL_EN_DASH "9";
	float keyw = 0.0f;
	if (key != nullptr) {
		float keytext = canvas.Measure(key, SHELL_FONT_MONO, 24.0f, 0.14f);
		keyw = keytext + 120.0f;
		canvas.Text(x + statusw - 24.0f, y + 40.0f, key, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(x + statusw - 24.0f - keytext - 18.0f, y + 42.0f, "KEY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	}
	Marquee(canvas, x + 86.0f, y + 40.0f, statusw - 110.0f - keyw, status.c_str(), SHELL_FONT_MONO, 22.0f, warn ? SHELL_AMBER : SHELL_SOFT, 0.14f);
	x += statusw + 24.0f;

	Button(canvas, x, y, newtourw, h, "NEW TOUR", HIT_NEW_TOUR, 0, won, true);
	x += newtourw + 24.0f;

	Button(canvas, x, y, deployw, h, "DEPLOY", HIT_DEPLOY, 0, true, ready);
}


void WdtScreenClass::Render(ShellCanvasClass & canvas)
{
	if (Choosing()) {
		Draw_Setup(canvas);
		return;
	}
	if (Holo) {
		Render_Holo(canvas);
		return;
	}
	canvas.Fill(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SHELL_BLACK);
	if (HaveMap) {
		Draw_Map_Base(canvas);
		canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
		Draw_Borders(canvas, true);
		Draw_Markers(canvas);
		canvas.Clear_Clip();
		Draw_Plate(canvas);

		Map_Bands(canvas);
	}

	char gdi[16], nod[16], front[16];
	snprintf(gdi, sizeof(gdi), "%d", Counts[1]);
	snprintf(nod, sizeof(nod), "%d", Counts[2]);
	snprintf(front, sizeof(front), "%d", Counts[0]);
	std::vector<ShellTileType> tiles = {
		{"GDI", gdi, SHELL_AMBER, SHELL_BLACK},
		{"NOD", nod, SHELL_RED, SHELL_BLACK},
		{"FRONT", front, SHELL_WHITE, SHELL_BLACK},
	};
	Header_Emblem(canvas, "WORLD DOMINATION TOUR", Header_Nod(), "", tiles);

	float top = SHELL_BODY_Y;
	float available = MAP_BOTTOM - top;
	if (HaveMap) {
		float y = Draw_List(canvas, LIST_X, top, LIST_W, std::min(available, 70.0f + 24.0f + 132.0f * 4));
		Draw_Inspector(canvas, LIST_X, y + 24.0f, LIST_W, MAP_BOTTOM - y - 24.0f);
	} else {
		float lw = 1700.0f;
		Draw_List(canvas, SHELL_MARGIN, top, lw, available);
		float ix = SHELL_MARGIN + lw + 24.0f;
		Draw_Inspector(canvas, ix, top, SHELL_MARGIN + SHELL_CONTENT_W - ix, available);
	}

	Draw_Footer(canvas);
	if (Deploying) Draw_Generating(canvas);
}


//---------------------------------------------------------------------------------------
// Holotable (shellholo.h, brief items 13-16): the tour as the approved preview draws it
// (template.html:124-169, 210-232, 656-735), in design units (CSS pixels x 2), over the dome.
//---------------------------------------------------------------------------------------

namespace {

HoloDome::RectType const TOUR_CLIP = HoloDome::Layout_Tour(1.0).Clip;
float const TOUR_PANEL_X = 2720.0f;
float const TOUR_PANEL_W = 960.0f;
HoloRectType const TOUR_SIDEBAR = {TOUR_PANEL_X, 340.0f, TOUR_PANEL_W, 1560.0f};
float const TOUR_ROW_H = 132.0f;
float const TOUR_HEAD_H = 72.0f;

// The aggregate front includes both pressing sides, irrespective of theme.
void Holo_Hatch(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	if (w <= 0.0f || h <= 0.0f) return;
	canvas.Fill(x, y, w, h, 0x14171B);
	canvas.Set_Clip(x, y, w, h);
	for (float s = -h; s < w + h; s += 16.0f) {
		canvas.Line(x + s, y + h, x + s + h, y, 3.0f, HoloTour::Front_Ink(HoloTour::GDI));
		canvas.Line(x + s, y, x + s + h, y + h, 3.0f, HoloTour::Front_Ink(HoloTour::NOD));
	}
	canvas.Clear_Clip();
}

// The three parts of a force strip: GDI amber, the front hatched, Nod red.
void Holo_Force(ShellCanvasClass & canvas, HoloPaletteType const & pal, float x, float y, float w, float h, HoloTour::CountsType const & c, float gap)
{
	int const total = std::max(1, c.Gdi + c.Front + c.Nod);
	int const parts = (c.Gdi > 0) + (c.Front > 0) + (c.Nod > 0);
	float const room = w - gap * std::max(0, parts - 1);
	float const g = room * c.Gdi / total;
	float const f = room * c.Front / total;
	float const n = room - g - f;
	float at = x;
	if (c.Gdi > 0) {canvas.Fill(at, y, g, h, pal.Gdi); at += g + gap;}
	if (c.Front > 0) {Holo_Hatch(canvas, at, y, f, h); at += f + gap;}
	if (c.Nod > 0) {canvas.Fill(at, y, n, h, pal.Red);}
}

}


bool WdtScreenClass::Holo_Nod(void) const
{
	if (HoloShotScheme >= 0) return(HoloShotScheme == 1);
	return(Wdt_Locked_Theme(Tour.Side, Options.ShellTheme) == SHELL_THEME_NOD);
}


int WdtScreenClass::Lean(int region) const
{
	int const code = HoloShellClass::Get().Territory(std::clamp(region, 0, HOLO_TERRITORIES - 1)).Code;
	return(code == 3 ? HoloTour::GDI : HoloTour::NOD);
}


void WdtScreenClass::Holo_Aim(int region)
{
	double lat = 0.0;
	double lon = 0.0;
	Region_Centre(region, lat, lon);
	HoloShellClass::Get().Aim(lat, lon);
}


// A theatre card, F1-F12 or Page Up/Down: the dome turns to the middle of the theatre (template.html:663), and
// the FRONT list scrolls to the theatre's first contested territory.
void WdtScreenClass::Holo_Theatre(int theatre)
{
	// A change of theatre leaves no armed target on the far side of the globe.
	Selected = -1;
	InfoRegion = -1;
	Overview = true;
	HoloTheatre = std::clamp(theatre, 0, WDT_TOUR_CONTINENTS - 1);
	double lat = 0.0;
	double lon = 0.0;
	if (Theatre_Centre(HoloTheatre, lat, lon)) HoloShellClass::Get().Aim(lat, lon);
	int const first = Front_Index_In(HoloTheatre);
	if (first >= 0) Scroll = std::clamp(first, 0, std::max(0, (int)Front.size() - std::max(1, RowsShown)));
	Dirty = true;
}


// A click on the globe (under 5 css px of travel, template.html:723): a front territory is selected,
// the selected one deploys as a second click does on the flat map, a held one shows in INFO, the
// ocean clears the selection.
void WdtScreenClass::Holo_Globe_Click(int slot)
{
	Status.clear();
	if (slot >= 0) {
		for (int index = 0; index < (int)Front.size(); index++) {
			if (Front[index] != slot) continue;
			if (index == Selected && !Overview) {
				PendingDeploy = true;
			} else {
				Select(index);
			}
			return;
		}
		InfoRegion = slot;
		Selected = -1;
		HoloTheatre = slot / WDT_TOUR_SLICE;
		Holo_Aim(slot);
		Play_Sound("TargetFlyIn");
	} else if (slot == -1) {
		InfoRegion = -1;
		Selected = -1;
		Overview = true;
	}
	Dirty = true;
}


bool WdtScreenClass::Holo_Tick(DWORD now)
{
	HoloShellClass & holo = HoloShellClass::Get();
	bool changed = TourMarquees.Page_Due(holo.Now());

	if (GlobeDrag) {
		if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
			float const dx = MouseX - DragLastX;
			float const dy = MouseY - DragLastY;
			if (dx != 0.0f || dy != 0.0f) {
				holo.Rotate(dx, dy);
				DragMoved += std::fabs(dx) + std::fabs(dy);
				DragLastX = MouseX;
				DragLastY = MouseY;
			}
		} else {
			GlobeDrag = false;
			if (DragMoved < 10.0f && !Deploying) {
				Holo_Globe_Click(holo.Pick(MouseX, MouseY));
				changed = true;
			}
		}
	}

	int hover = -1;
	HoloHover = -1;
	if (!Deploying && !GlobeDrag && Is_Hover_Id(HIT_GLOBE)) {
		int const slot = holo.Pick(MouseX, MouseY);
		if (slot >= 0) hover = HoloHover = slot;
	}
	for (int index = 0; index < (int)Front.size(); index++) {
		if (Is_Hover(HIT_ROW, index)) hover = Front[index];
	}
	// Highlight and tip are immediate. Only rebuild the full sidebar page for
	// a stable territory, or an explicit FRONT row hover.
	if (PendingHover != hover) {
		PendingHover = hover;
		HoverSince = now;
	}
	bool const settled = !GlobeDrag && holo.Globe_Settled();
	if (!settled) LastMotion = now;
	if (hover != HoverRegion && (Is_Hover_Id(HIT_ROW) ||
		(settled && now - HoverSince >= 120 && now - LastMotion >= 120))) {
		HoverRegion = hover;
		changed = true;
	}

	// The battlefield previews, as on the flat map.
	if (settled && now - LastMotion >= 400 && !PreviewStopped && !Deploying && !Choosing() && PreviewBusy < 0 && Preview_Step(now)) {
		changed = true;
	}
	return(changed);
}


int WdtScreenClass::Poll(void)
{
	if (PendingDeploy && !Choosing()) {
		PendingDeploy = false;
		return(Deploy());
	}
	return(-1);
}


double WdtScreenClass::Holo_Page_Fade(void)
{
	double const fade = HoloSchemeFade ? 0.5 : 0.0;
	HoloSchemeFade = false;
	return(fade);
}


void WdtScreenClass::Holo_Frame(double dt)
{
	HoloShellClass & holo = HoloShellClass::Get();
	if (Choosing()) {
		holo.Set_Pointer(MouseX, MouseY);
		holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, SHELL_THEME_UNASSIGNED, 0.45f);
		holo.Add_Page();
		return;
	}
	holo.Set_View_Mode(HOLO_VIEW_TOUR);
	bool const nod = Holo_Nod();
	if ((int)nod != HoloSchemeNod) {
		// The side changed: the page is drawn again in the other colours over .5 s.
		HoloSchemeFade = HoloSchemeNod >= 0;
		HoloSchemeNod = (int)nod;
		Dirty = true;
	}
	holo.Set_Scheme_Theme(nod ? SHELL_THEME_NOD : SHELL_THEME_GDI);
	int const selected = (Selected >= 0 && Selected < (int)Front.size()) ? Front[Selected] : -1;
	int const focus = InfoRegion >= 0 ? InfoRegion : selected;
	holo.Set_Highlight(focus, Is_Hover_Id(HIT_ROW) ? HoverRegion : HoloHover);
	holo.Set_Pointer(MouseX, MouseY);
	holo.Step_Globe(dt, HoloDome::Layout_Tour(HoloZoom), false, nod);
	holo.Fill_Globe(selected);

	HoloHudType hud;
	hud.Menu = false;
	hud.Nod = nod;
	hud.Selected = focus;
	if (HoloHover >= 0 && !Deploying) {
		WDTTourTerritoryType const & t = Tour.Territory[HoloHover];
		int const lean = Lean(HoloHover);
		bool const front = t.Owner == HoloTour::CONTESTED;
		hud.Tip = HoloHover;
		hud.TipX = MouseX;
		hud.TipY = MouseY;
		if (TipSlot != HoloHover) {
			TipSlot = HoloHover;
			TipHeader = front ? HoloTour::Front_Label(lean) : (t.Owner == HoloTour::GDI ? "GDI HELD" : "NOD HELD");
		}
		hud.TipHead = TipHeader;
		hud.TipName = t.Name;
		hud.TipRgb = front ? HoloTour::Front_Ink(lean) : (t.Owner == HoloTour::GDI ? 0xD4A134 : Holo_Palette(true).Red);
	}
	holo.Draw_Hud(hud);
	if (Options.MenuScanlines) {
		HoloDrawType scan;
		scan.Kind = HOLO_DRAW_SCAN;
		scan.Rect = {(float)TOUR_CLIP.X, (float)TOUR_CLIP.Y, (float)TOUR_CLIP.W, (float)TOUR_CLIP.H};
		holo.Add_Draw(scan);
	}
	holo.Add_Page();
	TourMarquees.Pass();
	if (Shell_Has_Spin_Emblem(nod)) {
		holo.Add_Spinning_Emblem(15, nod, OpsMapDress::TOUR_EMBLEM_X, OpsMapDress::TOUR_EMBLEM_Y, OpsMapDress::TOUR_EMBLEM_H, false, 1.0f);
	}
}


// One title per panel. Only the news dispatch carries a station mark.
float WdtScreenClass::Holo_Panel(ShellCanvasClass & canvas, HoloPaletteType const & pal, float x, float y, float w, float h, char const * title, bool news)
{
	Motion_Panel(x, y, w, h);
	canvas.Fill(x, y, w, h, pal.Pr, 152);
	canvas.Fill(x, y, w, 2.0f, pal.Amber, 175);
	canvas.Fill(x, y + h - 2.0f, w, 2.0f, pal.Hair, 210);
	canvas.Fill(x + 2.0f, y + 66.0f, w - 4.0f, 2.0f, pal.Hair);
	float tagw = 0.0f;
	if (news) {
		// Gemini's W3N mark in place of the letters (decision 24), on the W3N box's own dark fill: its brass
		// cannot be read on an accent block. In the Nod scheme (decision 27) the box's Nod panel fill and the
		// copper-orange mark.
		bool const nod = pal.Hot != 0;
		float const mh = 36.0f;
		tagw = Holo_Mark_Width(Holo_W3N_Mark(nod), mh) + 32.0f;
		canvas.Fill(x + 2.0f, y + 2.0f, tagw, 64.0f, nod ? pal.Panel : 0x080C0F);
		Holo_Draw_Mark(canvas, Holo_W3N_Mark(nod), x + 2.0f + 16.0f, y + 2.0f + (64.0f - mh) / 2.0f, mh);
	}
	std::string t = Shell_Upper(title);
	Holo_Tour_Line(canvas, x + 2.0f + tagw + 24.0f, Holo_Css_Text(y + 2.0f + (64.0f - 30.0f) / 2.0f, 24.0f), w - tagw - 60.0f, t.c_str(), SHELL_FONT_DISPLAY, 24.0f,
		HoloText::FLOOR_NAME, pal.White, 0.08f);
	return(y + 68.0f);
}


// A line of the tour that is never cut (decision 31): shrunk to its floor, then scrolled on the holotable's clock in
// a sprite of its own.
float WdtScreenClass::Holo_Tour_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
	unsigned rgb, float tracking, ShellAlignType align, int alpha, bool digits)
{
	return(TourMarquees.Line(canvas, x, y, room, text, font, size, floor, rgb, tracking, align, alpha, digits));
}


float WdtScreenClass::Holo_Tour_Wrap(ShellCanvasClass & canvas, float x, float y, float width, char const * text, ShellFontType font, float size, int lines,
	float lead, unsigned rgb, float tracking, bool css)
{
	std::vector<std::string> wrapped;
	float const fitted = Holo_Wrap_Fit(canvas, text, font, size, HoloText::FLOOR_NAME, width, lines, lead, wrapped);
	float at = y;
	for (std::string const & line : wrapped) {
		canvas.Text(x, css ? Holo_Css_Text(at, fitted) : at, line.c_str(), font, fitted, rgb, SHELL_ALIGN_LEFT, tracking);
		at += lead * fitted;
	}
	return(at - y);
}


// A .btn of the footer bar (template.html:163-166).
void WdtScreenClass::Holo_Button(ShellCanvasClass & canvas, HoloPaletteType const & pal, float x, float w, char const * label, int id, bool primary, bool enabled, int flags)
{
	float const y = SHELL_FOOT_Y + 8.0f;
	float const h = SHELL_FOOT_H;
	bool const hover = enabled && Is_Hover_Id(id);
	ShellFocusInkType mark = {pal.Ink, pal.InkSoft, hover ? Holo_Hi(pal, pal.Rule2) : pal.Rule};
	if (primary && enabled) {
		// The primary button is drawn by the focus mark (queue/w2/holopages-2520.md item 9): a call to action, its
		// accent bar along the bottom (decision 32); hovered, its border turns the accent.
		mark = Shell_Focus(canvas, x, y, w, h, Holo_Focus_Palette(pal), true);
		if (hover) mark.Border = mark.Accent;
	} else {
		canvas.Fill(x, y, w, h, 0x040708, 168);
	}
	Shell_Focus_Frame(canvas, x, y, w, h, 2.0f, mark);
	// A disabled button's label keeps about 3:1 on its ground (decision 31).
	unsigned const ink = !enabled ? pal.Muted : (primary ? mark.Ink : pal.White);
	Holo_Tour_Line(canvas, x + 20.0f, Holo_Css_Text(y + (h - 26.0f * 1.25f) / 2.0f, 26.0f), w - 40.0f, label, SHELL_FONT_DISPLAY, 26.0f, HoloText::FLOOR_NAME, ink, 0.1f,
		SHELL_ALIGN_CENTER, enabled ? 255 : HOLO_DISABLED_ALPHA);
	if (enabled) Hit(x, y, w, h, id, 0, flags);
}


void WdtScreenClass::Render_Holo(ShellCanvasClass & canvas)
{
	bool const nod = Holo_Nod();
	TourMarquees.Begin(HoloShellClass::Get().Now());
	// A tip, an open list or the deploy overlay drawn over the page would sit under a line's sprite: those lines stay on
	// the page while one shows.
	TourMarquees.Open = !Tip_Shown() && !Dropdown_Open() && !Deploying;
	HoloPaletteType const & pal = Holo_Palette(nod);

	// The globe's hit first, so every control sits on top of it.
	Hit((float)TOUR_CLIP.X, (float)TOUR_CLIP.Y, (float)TOUR_CLIP.W, (float)TOUR_CLIP.H, HIT_GLOBE, 0, HOLO_HIT_ZOOM);

	float const eh = OpsMapDress::TOUR_EMBLEM_H;
	float ew = eh;
	if (!Shell_Has_Spin_Emblem(nod)) {
		char const * const emblem = nod ? "NOD.PNG" : "GDI.PNG";
		int iw = 0;
		int ih = 0;
		if (Shell_Image_Size(emblem, iw, ih) && iw > 0 && ih > 0) {
			ew = eh * iw / ih;
			canvas.Draw_Image(emblem, OpsMapDress::TOUR_EMBLEM_X, OpsMapDress::TOUR_EMBLEM_Y, ew, eh);
		} else {
			Holo_Draw_Mark(canvas, nod ? HOLO_MARK_NOD : HOLO_MARK_GDI, OpsMapDress::TOUR_EMBLEM_X, OpsMapDress::TOUR_EMBLEM_Y, eh, nod ? pal.Red : pal.Gdi);
		}
	}
	OpsMapDress::TitleType const title = OpsMapDress::Title_Beside(OpsMapDress::TOUR_EMBLEM_X, OpsMapDress::TOUR_EMBLEM_Y, ew, eh, 44.0f);
	canvas.Text(title.X, Holo_Css_Text(title.Top, 44.0f), "WORLD DOMINATION TOUR", SHELL_FONT_DISPLAY, 44.0f, pal.White, SHELL_ALIGN_LEFT, 0.08f);
	Holo_Status(canvas, pal);
	// The build line (decision 28) in the menu's footer-link style, right-aligned to the page's right edge, in the
	// bottom margin under the footer buttons (they end at SHELL_FOOT_Y + 8 + SHELL_FOOT_H = 2060): its line box
	// is centred in the 100 left to the bottom.
	float const build_top = SHELL_FOOT_Y + 8.0f + SHELL_FOOT_H + (2160.0f - (SHELL_FOOT_Y + 8.0f + SHELL_FOOT_H) - 20.0f * 1.25f) / 2.0f;
	canvas.Text(3680.0f, Holo_Css_Text(build_top, 20.0f), "BUILD " OPENTS_VERSION_DISPLAY, SHELL_FONT_MONO, 20.0f, pal.Muted, SHELL_ALIGN_RIGHT, 0.2f);

	int const region = InfoRegion >= 0 ? InfoRegion : (Selected >= 0 && Selected < (int)Front.size() ? Front[Selected] : -1);
	bool const preview = region >= 0 && (PreviewReady[region] || (!PreviewStopped && PreviewPaths[region][0] != '\0'));
	int const rows = HoloTour::Front_Rows(Choosing(), region >= 0, preview, Log.size());
	Holo_Theatres(canvas, pal);
	Holo_Front(canvas, pal, rows);
	if (region >= 0 || !Log.empty()) Holo_Info(canvas, pal, region, preview);
	Holo_Footer(canvas, pal);
	TourMarquees.End();
	if (Deploying) Draw_Generating(canvas);
}


void WdtScreenClass::Holo_Status(ShellCanvasClass & canvas, HoloPaletteType const & pal)
{
	float const top = 96.0f;
	canvas.Fill(TOUR_SIDEBAR.X, top, TOUR_SIDEBAR.W, 112.0f, pal.Panel);
	canvas.Frame(TOUR_SIDEBAR.X, top, TOUR_SIDEBAR.W, 112.0f, 2.0f, pal.StatusBorder);
	int owners[HoloTour::SLOTS] = {};
	for (int region = 0; region < WDT_TOUR_SLOTS && region < HoloTour::SLOTS; region++) owners[region] = Tour.Territory[region].Owner;
	HoloTour::CountsType const c = HoloTour::Counts(owners);
	char gdi[24];
	char front[24];
	char nodt[24];
	snprintf(gdi, sizeof(gdi), "GDI %d", c.Gdi);
	snprintf(front, sizeof(front), "FRONT %d", c.Front);
	snprintf(nodt, sizeof(nodt), "NOD %d", c.Nod);
	float const bx = TOUR_SIDEBAR.X + (TOUR_SIDEBAR.W - 840.0f) * 0.5f;
	float const ky = top + (112.0f - (19.0f * 1.3f + 10.0f + 32.0f)) / 2.0f;
	// The counts change as the tour goes on: their digits sit in cells of one width (decision 31).
	Holo_Number(canvas, bx, Holo_Css_Text(ky, 19.0f), gdi, SHELL_FONT_MONO, 19.0f, pal.Gdi, SHELL_ALIGN_LEFT, 0.16f);
	Holo_Number(canvas, bx + 420.0f, Holo_Css_Text(ky, 19.0f), front, SHELL_FONT_MONO, 19.0f, pal.Muted, SHELL_ALIGN_CENTER, 0.16f);
	Holo_Number(canvas, bx + 840.0f, Holo_Css_Text(ky, 19.0f), nodt, SHELL_FONT_MONO, 19.0f, pal.Red, SHELL_ALIGN_RIGHT, 0.16f);
	float const by = ky + 19.0f * 1.3f + 10.0f;
	Holo_Force(canvas, pal, bx + 2.0f, by + 2.0f, 836.0f, 28.0f, c, 0.0f);
	canvas.Frame(bx, by, 840.0f, 32.0f, 2.0f, pal.Rule);
}


// Every theatre keeps the same hit area as focus changes. Show exact counts on demand.
void WdtScreenClass::Holo_Theatres(ShellCanvasClass & canvas, HoloPaletteType const & pal)
{
	int owners[HoloTour::SLOTS] = {};
	for (int region = 0; region < WDT_TOUR_SLOTS && region < HoloTour::SLOTS; region++) owners[region] = Tour.Territory[region].Owner;
	float const x = 160.0f;
	float const y = 340.0f;
	float const w = 432.0f;
	float const h = TOUR_SIDEBAR.H / WDT_TOUR_CONTINENTS;
	canvas.Fill(x, y, w, h * WDT_TOUR_CONTINENTS, pal.Pr, 175);
	for (int t = 0; t < WDT_TOUR_CONTINENTS; t++) {
		float const top = y + t * h;
		bool const on = t == HoloTheatre;
		bool const hover = Is_Hover(HIT_THEATRE, t);
		unsigned keyink = pal.Muted;
		if (on) {
			keyink = Shell_Focus(canvas, x, top, w, h, Holo_Focus_Palette(pal)).Accent;
		} else if (hover) {
			canvas.Fill(x, top, w, h, pal.White, 18);
			keyink = pal.White;
		}
		char key[8];
		snprintf(key, sizeof(key), "F%d", t + 1);
		float const ty = top + 24.0f;
		canvas.Text(x + 24.0f, Holo_Css_Text(ty, 20.0f), key, SHELL_FONT_MONO, 20.0f, keyink, SHELL_ALIGN_LEFT, 0.08f);
		Holo_Tour_Line(canvas, x + 90.0f, Holo_Css_Text(ty, 22.0f), w - 114.0f, WDT_Theatre(t).Upper, SHELL_FONT_MONO,
			22.0f, HoloText::FLOOR_MONO, pal.White, 0.10f);
		HoloTour::CountsType const c = HoloTour::Counts(owners, t);
		Holo_Force(canvas, pal, x + 24.0f, top + 68.0f, w - 48.0f, 7.0f, c, 2.0f);
		if (on || hover) {
			char line[80];
			snprintf(line, sizeof(line), "GDI %d " SHELL_DOT " FRONT %d " SHELL_DOT " NOD %d " SHELL_DOT " CH %d", c.Gdi, c.Front, c.Nod, Challenges_Met(t));
			Holo_Tour_Line(canvas, x + 24.0f, Holo_Css_Text(top + 87.0f, 18.0f), w - 48.0f, line, SHELL_FONT_MONO, 18.0f, HoloText::FLOOR_MONO, pal.Soft, 0.04f);
		}
		canvas.Fill(x, top + h - 2.0f, w, 2.0f, pal.Hair);
		Hit(x, top, w, h, HIT_THEATRE, t);
	}
}


// Keep the selection in view when the inspector opens below the list.
void WdtScreenClass::Holo_Front(ShellCanvasClass & canvas, HoloPaletteType const & pal, int rows)
{
	auto const [x, y, w, height] = TOUR_SIDEBAR;
	float const h = InfoRegion >= 0 || Selected >= 0 || !Log.empty() ? TOUR_HEAD_H + rows * TOUR_ROW_H : height;
	char title[64];
	snprintf(title, sizeof(title), "CONTESTED TERRITORIES (%d)", (int)Front.size());
	Hit(x, y, w, h, HIT_FRONT_PANEL, 0);
	float ry = Holo_Panel(canvas, pal, x, y, w, h, title);
	float const rowh = TOUR_ROW_H;
	if (rows < RowsShown && Selected >= Scroll + rows) Scroll = Selected - rows + 1;
	RowsShown = rows;
	int const shown = std::min((int)Front.size(), RowsShown);
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Front.size() - RowsShown));
	if (Front.empty()) {
		canvas.Text(x + 32.0f, Holo_Css_Text(ry + 36.0f, 20.0f), "NO CONTESTED TERRITORY LEFT", SHELL_FONT_MONO, 20.0f, pal.Muted, SHELL_ALIGN_LEFT, 0.14f);
		return;
	}
	if ((int)Front.size() > shown) {
		float const track = rowh * shown - 16.0f;
		float const thumb = std::max(40.0f, track * shown / (float)Front.size());
		float const at = (track - thumb) * Scroll / (float)std::max(1, (int)Front.size() - shown);
		canvas.Fill(x + w - 12.0f, ry + 8.0f + at, 6.0f, thumb, 0x3A3F46);
	}
	for (int row = 0; row < shown; row++) {
		int const index = Scroll + row;
		int const region = Front[index];
		WDTTourTerritoryType const & info = Tour.Territory[region];
		bool const on = index == Selected;
		bool const hover = Is_Hover(HIT_ROW, index) || HoverRegion == region;
		int const lean = Lean(region);
		unsigned const leanrgb = HoloTour::Front_Ink(lean);
		float const rx = x + 2.0f;
		float const rw = w - 4.0f - ((int)Front.size() > shown ? 18.0f : 0.0f);
		unsigned subink = pal.Soft;
		if (on) {
			subink = Shell_Focus(canvas, rx, ry, rw, rowh - 2.0f, Holo_Focus_Palette(pal)).InkSoft;
		} else {
			if (hover) canvas.Fill(rx, ry, rw, rowh, pal.White, 18);
			canvas.Fill(rx, ry, 6.0f, rowh - 2.0f, leanrgb);
		}
		canvas.Fill(rx, ry + rowh - 2.0f, rw, 2.0f, pal.Hair);
		Hit(rx, ry, rw, rowh, HIT_ROW, index);

		float const tx = rx + 32.0f;
		float const right = rx + rw - 28.0f;
		float const ty = ry + 24.0f;
		Holo_Tour_Line(canvas, tx, Holo_Css_Text(ty, 30.0f), right - tx, Shell_Upper(info.Name).c_str(), SHELL_FONT_DISPLAY, 30.0f, HoloText::FLOOR_NAME, on || hover ? pal.White : pal.Soft, 0.05f);
		float const sy = Holo_Css_Text(ty + 52.0f, 20.0f);
		float const labelw = canvas.Text(tx, sy, HoloTour::Front_Label(lean), SHELL_FONT_MONO, 20.0f, leanrgb, SHELL_ALIGN_LEFT, 0.12f);
		Holo_Tour_Line(canvas, tx + labelw + 24.0f, sy, right - tx - labelw - 24.0f, Continent(region), SHELL_FONT_MONO, 20.0f, HoloText::FLOOR_MONO, subink, 0.12f, SHELL_ALIGN_RIGHT);
		ry += rowh;
	}
}


HoloRectType WdtScreenClass::Navigation_Region(void) const
{
	return Choosing() ? HoloRectType{860, 224, 2120, 1704} : TOUR_SIDEBAR;
}


// A selected territory stays pinned while the pointer moves across other fronts.
void WdtScreenClass::Holo_Info(ShellCanvasClass & canvas, HoloPaletteType const & pal, int region, bool preview)
{
	float const x = TOUR_SIDEBAR.X;
	float const y = TOUR_SIDEBAR.Y + TOUR_HEAD_H + RowsShown * TOUR_ROW_H + 28.0f;
	float const w = TOUR_SIDEBAR.W;
	float const h = TOUR_SIDEBAR.Y + TOUR_SIDEBAR.H - y;
	float const bx = x + 36.0f;
	float const bw = w - 72.0f;
	float const bottom = y + h - 32.0f;

	if (region >= 0) {
		WDTTourTerritoryType const & info = Tour.Territory[region];
		bool const front = info.Owner == HoloTour::CONTESTED;
		char const * title = front && info.Profile[0] != '\0' ? info.Profile : info.Name;
		float by = Holo_Panel(canvas, pal, x, y, w, h, title) + 32.0f;
		if (!front) {
			std::string holder = info.Owner == HoloTour::GDI ? "GDI HELD" : "NOD HELD";
			holder += " " SHELL_DOT " ";
			holder += Continent(region);
			Holo_Tour_Line(canvas, bx, Holo_Css_Text(by, 22.0f), bw, holder.c_str(), SHELL_FONT_MONO, 22.0f, HoloText::FLOOR_MONO, pal.White, 0.12f);
			by += 44.0f;
		}
		std::string const opposed = Opponent_Line(region);
		if (!opposed.empty()) {
			Holo_Tour_Line(canvas, bx, Holo_Css_Text(by, 19.0f), bw, opposed.c_str(), SHELL_FONT_MONO, 19.0f, HoloText::FLOOR_MONO, pal.Soft, 0.14f);
			by += 19.0f * 1.3f + 16.0f;
		}
		std::string const challenge = Challenge_Line(region);
		if (!challenge.empty()) {
			Holo_Tour_Line(canvas, bx, Holo_Css_Text(by, 19.0f), bw, challenge.c_str(), SHELL_FONT_MONO, 19.0f, HoloText::FLOOR_MONO, info.ChallengeMet ? pal.White : pal.Soft, 0.14f);
			by += 19.0f * 1.3f + 16.0f;
		}
		if (info.Summary[0] != '\0') {
			by += Holo_Tour_Wrap(canvas, bx, by, bw, info.Summary, SHELL_FONT_BODY, 28.0f, 3, 38.0f / 28.0f, pal.Soft);
			by += 24.0f;
		}
		// Battle settings are read-only. Keep the details together, leaving room for the map.
		char setup[96];
		snprintf(setup, sizeof(setup), "%s " SHELL_DOT " TECH %d " SHELL_DOT " %d CR " SHELL_DOT " %d UNITS",
			info.Players >= 4 ? "2 V 2" : "1 V 1", info.Tech, info.Credits, info.Units);
		std::string rules = info.Bases ? "BASES" : "NO BASES";
		rules += info.AllowMCV ? " " SHELL_DOT " MCV" : " " SHELL_DOT " NO MCV";
		rules += info.Superweapons ? " " SHELL_DOT " SUPERWEAPONS" : " " SHELL_DOT " NO SUPERWEAPONS";
		if (info.IonStorms) rules += " " SHELL_DOT " ION STORMS";
		std::string terrain = Shell_Upper(info.Biome);
		if (info.Time[0] != '\0') {
			if (!terrain.empty()) terrain += " " SHELL_DOT " ";
			terrain += Shell_Upper(info.Time);
		}
		if (info.Capital) {
			if (!terrain.empty()) terrain += " " SHELL_DOT " ";
			terrain += "CAPITAL";
		}
		auto detail = [&](char const * text) {
			Holo_Tour_Line(canvas, bx, Holo_Css_Text(by, 19.0f), bw, text, SHELL_FONT_MONO, 19.0f, HoloText::FLOOR_MONO, pal.Soft, 0.08f);
			by += 36.0f;
		};
		detail(setup);
		detail(rules.c_str());
		if (!terrain.empty()) detail(terrain.c_str());
		by += 16.0f;
		// Make room only for an available or pending preview.
		float const ph = bottom - by;
		if (preview && ph >= 200.0f) {
			canvas.Fill(bx, by, bw, ph, 0x07090B);
			Draw_Preview(canvas, region, bx, by, bw, ph);
		}
		return;
	}

	// The battle log is decoded and range checked on reload. Keep the newest result and four earlier battles.
	float by = Holo_Panel(canvas, pal, x, y, w, h, "Battle report", true) + 32.0f;
	auto side_name = [](int winner) {return(winner == HoloTour::GDI ? "GDI" : "NOD");};
	HoloTour::LogEntryType const & latest = Log.front();
	std::string const headline = Shell_Upper(Tour.Territory[latest.Slot].Name) + " TAKEN BY " + side_name(latest.Winner);
	Holo_Tour_Line(canvas, bx, Holo_Css_Text(by, 30.0f), bw, headline.c_str(), SHELL_FONT_DISPLAY, 30.0f, HoloText::FLOOR_NAME, pal.White, 0.04f);
	by += 56.0f;
	std::string body;
	for (int opened : latest.Opened) {
		body += body.empty() ? "New fronts in " : ", ";
		body += Tour.Territory[opened].Name;
	}
	if (!body.empty()) body += ".";
	if (Tour.Territory[latest.Slot].ChallengeMet && latest.Winner == (Tour.Side == 3 ? HoloTour::NOD : HoloTour::GDI)) {
		body += body.empty() ? "Challenge met." : " Challenge met.";
	}
	if (!body.empty()) {
		by += Holo_Tour_Wrap(canvas, bx, by, bw, body.c_str(), SHELL_FONT_BODY, 27.0f, 4, 38.0f / 27.0f, pal.Soft);
		by += 24.0f;
	}
	for (size_t i = 1; i < Log.size() && i < 5; i++) {
		HoloTour::LogEntryType const & e = Log[i];
		std::string const line = Shell_Upper(Tour.Territory[e.Slot].Name) + " TAKEN BY " + side_name(e.Winner);
		canvas.Fill(bx, by, bw, 2.0f, pal.Hair);
		Holo_Tour_Line(canvas, bx, Holo_Css_Text(by + 16.0f, 22.0f), bw, line.c_str(), SHELL_FONT_MONO, 22.0f, HoloText::FLOOR_MONO, pal.Soft, 0.1f);
		by += 66.0f;
	}
}


void WdtScreenClass::Holo_Footer(ShellCanvasClass & canvas, HoloPaletteType const & pal)
{
	bool const won = Front.empty();
	bool const ready = Selected >= 0;
	float x = SHELL_MARGIN;
	float const y = SHELL_FOOT_Y + 8.0f;
	float const h = SHELL_FOOT_H;
	float const gap = 24.0f;
	float const newtourw = SHELL_SECOND_W;
	float const deployw = SHELL_MAIN_W;
	float const statusw = SHELL_CONTENT_W - SHELL_BACK_W - newtourw - deployw - 3.0f * gap;

	Holo_Button(canvas, pal, x, SHELL_BACK_W, "MAIN MENU", HIT_BACK, false, true);
	x += SHELL_BACK_W + gap;

	std::string status;
	bool const error = !Status.empty();
	if (error) {
		status = Status;
	} else if (won && Counts[1] == Counts[2]) {
		status = "THE WORLD IS DIVIDED  " SHELL_DOT "  START A NEW TOUR";
	} else if (won) {
		status = std::string(Counts[1] > Counts[2] ? "GDI" : "NOD") + " HOLDS THE WORLD  " SHELL_DOT "  START A NEW TOUR";
	} else if (PreviewBusy >= 0) {
		status = "PREPARING THE BATTLEFIELD PREVIEW";
	} else if (ready) {
		status = "READY TO DEPLOY  " SHELL_DOT "  " + Shell_Upper(Tour.Territory[Front[Selected]].Name);
	} else if (InfoRegion >= 0) {
		status = "NOT ON THE FRONT  " SHELL_DOT "  SELECT A CONTESTED TERRITORY";
	} else {
		status = "SELECT A CONTESTED TERRITORY";
	}
	bool const warn = error;
	canvas.Fill(x, y, statusw, h, 0x040708, 172);
	canvas.Fill(x, y, statusw, 2.0f, pal.Hair, 210);
	canvas.Fill(x, y + h - 2.0f, statusw, 2.0f, pal.Hair, 210);
	Icon(canvas, warn ? SHELL_ICON_WARNING : (ready ? SHELL_ICON_ONLINE : SHELL_ICON_WAITING), x + 50.0f, y + h / 2.0f, 15.0f, warn ? pal.Amber : (ready ? pal.Green : pal.Muted));

	char number[2] = {};
	char const * key = nullptr;
	if (Is_Hover_Id(HIT_BACK)) key = "ESC";
	else if (Is_Hover_Id(HIT_DEPLOY)) key = "ENTER";
	else if (Is_Hover_Id(HIT_NEW_TOUR)) key = "R";
	else if (Is_Hover_Id(HIT_ROW)) {
		for (int i = 0; i < 9; i++) {
			if (!Is_Hover(HIT_ROW, i)) continue;
			number[0] = (char)('1' + i);
			key = number;
			break;
		}
	}
	float keyw = 0.0f;
	float const ty = Holo_Css_Text(y + (h - 20.0f * 1.3f) / 2.0f, 20.0f);
	if (key != nullptr) {
		float const keytext = canvas.Measure(key, SHELL_FONT_MONO, 22.0f, 0.14f);
		keyw = keytext + 120.0f;
		canvas.Text(x + statusw - 32.0f, ty, key, SHELL_FONT_MONO, 22.0f, pal.White, SHELL_ALIGN_RIGHT, 0.14f);
		canvas.Text(x + statusw - 32.0f - keytext - 18.0f, ty, "KEY", SHELL_FONT_MONO, 20.0f, pal.Muted, SHELL_ALIGN_RIGHT, 0.14f);
	}
	// The status line shrinks, then scrolls on the holotable's clock (decision 31); its count keeps its digits in cells.
	Holo_Tour_Line(canvas, x + 86.0f, ty, statusw - 118.0f - keyw, status.c_str(), SHELL_FONT_MONO, 20.0f, HoloText::FLOOR_MONO, warn ? pal.Amber : pal.Soft, 0.16f,
		SHELL_ALIGN_LEFT, 255, true);
	x += statusw + gap;

	Holo_Button(canvas, pal, x, newtourw, "NEW TOUR", HIT_NEW_TOUR, won, true);
	x += newtourw + gap;
	Holo_Button(canvas, pal, x, deployw, "DEPLOY", HIT_DEPLOY, true, ready);
}


static double Test_Clock_Ms(void);


// Test only (HoloShot): the tour's holotable states at a frozen clock, then the screen closes.
void WdtScreenClass::Holo_Shoot(char const * folder)
{
	HoloShellClass & holo = HoloShellClass::Get();
	Begin();
	PreviewStopped = true;
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	auto shoot = [&](char const * name, int passes, double at = 0.0) {
		Dirty = true;
		holo.Freeze(Holo_Shot_Clock() + at - passes / 60.0);
		for (int pass = 0; pass < passes; pass++) {
			Windows_Message_Handler();
			Redraw_Holo_Screen(true);
		}
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		for (int pass = 0; pass < 3; pass++) {
			Windows_Message_Handler();
			Redraw_Holo_Screen(true);
		}
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: %s %s\n", name, asked && written ? "saved" : "FAILED");
	};
	if (Holo_Shot_Logos()) {
		Click(HIT_NEW_TOUR, 0, 1);
		SetupSide = 2;
		Shot_Hover(HIT_NOD, 0);
		shoot("logos_tour", 24);
		End();
		return;
	}
	// Wave 3300: the tour at global scale. The opening view, every theatre on its card (the dome's hit-test of each
	// in the log), a contested territory of the last theatre in both schemes, the side choice; pass times of the
	// opening view and of the last theatre, the page drawn anew each pass and not.
	if (Holo_Shot_World()) {
		auto timed = [&](char const * name, bool page) {
			double const t0 = Test_Clock_Ms();
			for (int pass = 0; pass < 60; pass++) {
				if (page) Dirty = true;
				Windows_Message_Handler();
				Redraw_Holo_Screen(true);
			}
			DebugString("HoloShot: %s %s passes %.2f ms each\n", name, page ? "page" : "still", (Test_Clock_Ms() - t0) / 60.0);
		};
		shoot("w3300_open", 123);
		timed("w3300_open", false);
		timed("w3300_open", true);
		HoloZoom = 1.0;
		for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
			Holo_Theatre(part);
			std::string const name = "w3300_theatre_" + WDT_Theatre_File_Name(part);
			shoot(name.c_str(), 123);
			Holo_Probe_Hits(part);
		}
		std::string const last = "w3300_theatre_" + WDT_Theatre_File_Name(WDT_TOUR_CONTINENTS - 1);
		timed(last.c_str(), false);
		timed(last.c_str(), true);
		HoloZoom = 1.4;
		int const index = Front_Index_In(WDT_TOUR_CONTINENTS - 1);
		if (index >= 0) {
			Select(index);
			shoot(("w3300_selected_" + WDT_Theatre_File_Name(WDT_TOUR_CONTINENTS - 1) + "_gdi").c_str(), 123);
			DebugString("HoloShot: %s for GDI: %s\n", Tour.Territory[Front[index]].Name, Opponent_Line(Front[index]).c_str());
			DebugString("HoloShot: %s %s; %d met this cycle\n", Tour.Territory[Front[index]].Name, Challenge_Line(Front[index]).c_str(), Challenges_Met(-1));
			Tour.Side = 3;
			shoot(("w3300_selected_" + WDT_Theatre_File_Name(WDT_TOUR_CONTINENTS - 1) + "_nod").c_str(), 123);
			DebugString("HoloShot: %s for Nod: %s\n", Tour.Territory[Front[index]].Name, Opponent_Line(Front[index]).c_str());
			Tour.Side = 2;
		}
		Selected = -1;
		InfoRegion = -1;
		HoverRegion = -1;
		int const difficulty = Tour.Difficulty;
		Key('D', 0);
		Key('C', 0);
		bool const locked = !Choosing() && Tour.Side == 2 && Tour.Difficulty == difficulty;
		Click(HIT_NEW_TOUR, 0, 1);
		shoot("w3300_choose", 60);
		bool const focus = GameInFocus;
		GameInFocus = true;
		bool const picked = Shot_Click(HIT_NOD, 0) == -1 && Shot_Click(HIT_DIFFICULTY, DIFF_HARD) == -1
			&& SetupSide == 3 && SetupDifficulty == DIFF_HARD;
		shoot("w3300_choose_nod", 30);
		bool const back = Shot_Click(HIT_BACK, 0) == -1 && !Choosing() && Tour.Side == 2 && Tour.Difficulty == difficulty;
		GameInFocus = focus;
		DebugString("HoloInput: tour choices locked and cancel preserves tour: %s\n", locked && picked && back ? "ok" : "FAILED");
		End();
		return;
	}
	if (Holo_Shot_Globe()) {
		if (!Front.empty()) Select(0);
		Tour.Side = 2;
		shoot("s3001_globe_gdi_tour", 123);
		Tour.Side = 3;
		shoot("s3001_globe_nod_tour", 123);
		End();
		return;
	}
	// Round 6: the tour in both schemes with the first front selected (the focus mark, decision 32).
	if (Holo_Shot_Round6()) {
		if (!Front.empty()) Select(0);
		Tour.Side = 2;
		shoot("r6_gdi_tour", 123);
		Tour.Side = 3;
		shoot("r6_nod_tour", 123);
		End();
		return;
	}
	// Round 5: the tour in the Nod scheme with the first front selected; then (review step) with nothing selected, so the
	// dispatch rows that scroll show, and while choosing a side (disabled buttons, the side cards' wrapped lines). Each
	// still logs its pass time, and the dispatch also the time of a pass that draws the whole page.
	if (Holo_Shot_Round5()) {
		auto timed = [&](char const * name, bool page) {
			LARGE_INTEGER freq, t0, t1;
			QueryPerformanceFrequency(&freq);
			QueryPerformanceCounter(&t0);
			for (int pass = 0; pass < 60; pass++) {
				if (page) Dirty = true;
				Windows_Message_Handler();
				Redraw_Holo_Screen(true);
			}
			QueryPerformanceCounter(&t1);
			DebugString("HoloShot: %s %s passes %.2f ms each\n", name, page ? "page" : "scroll", (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart / 60.0);
		};
		Tour.Side = 3;
		if (!Front.empty()) Select(0);
		shoot("r5_tour_nod", 123);
		timed("r5_tour_nod", false);
		Selected = -1;
		InfoRegion = -1;
		HoverRegion = -1;
		shoot("r5_tour_nod_dispatch", 123);
		timed("r5_tour_nod_dispatch", true);
		// A status line longer than its box (test only: nothing in the tour's own lines overflows at this profile), so the
		// tour's scrolling path is seen and timed: shrunk to its floor, scrolling in its sprite, its count in digit cells.
		Status = "TEST ONLY " SHELL_DOT " PREPARING BATTLEFIELD PREVIEWS FOR EVERY FRONT TERRITORY OF EVERY THEATRE " SHELL_DOT " 12 LEFT " SHELL_DOT " ESC TO STOP";
		shoot("r5_tour_nod_scroll", 123);
		timed("r5_tour_nod_scroll", false);
		shoot("r5_tour_nod_scroll_b", 123, 2.0);
		Status.clear();
		Tour.SideConfirmed = false;
		shoot("r5_tour_nod_choose", 123);
		Tour.SideConfirmed = true;
		End();
		return;
	}
	// Round 4: the tour in both schemes with nothing selected, so the INFO panel's W3N tag shows, and the build
	// line in the bottom margin.
	if (Holo_Shot_Round4()) {
		Selected = -1;
		InfoRegion = -1;
		HoverRegion = -1;
		shoot("r4_tour_gdi", 123);
		Tour.Side = 3;
		shoot("r4_tour_nod", 123);
		End();
		return;
	}
	// Round 3: the tour in the Nod scheme with the first front selected.
	if (Holo_Shot_Round3()) {
		Tour.Side = 3;
		if (!Front.empty()) Select(0);
		shoot("r3_tour_nod_strong", 123);
		// Nothing selected: the INFO panel shows the W3N dispatch, its tag the W3N mark.
		Selected = -1;
		InfoRegion = -1;
		HoverRegion = -1;
		shoot("r3_tour_nod_dispatch", 123);
		// The side choice (Nod preset, not confirmed): the falcon and scorpion on the two cards.
		Tour.SideConfirmed = false;
		shoot("r3_tour_nod_choose", 123);
		Tour.SideConfirmed = true;
		End();
		return;
	}
	// The menu crossfading into the tour (.4 s, 0.2 s in), then the settled opening view.
	shoot("holo_tour_enter", 12);
	shoot("holo_tour_overview", 123);
	if (!Front.empty()) {
		Select(0);
		shoot("holo_tour_sel", 123);
		HoloZoom = 2.4;
		shoot("holo_tour_zoom", 123);
		HoloZoom = 1.4;
	}
	for (int region = 0; region < WDT_TOUR_SLOTS; region++) {
		if (Tour.Territory[region].Owner == HoloTour::GDI && HoloShellClass::Get().Territory(region).Placed) {
			Holo_Globe_Click(region);
			shoot("holo_tour_held", 123);
			break;
		}
	}
	InfoRegion = -1;
	Selected = -1;
	Tour.Side = 0;
	Tour.SideConfirmed = false;
	shoot("holo_tour_choose", 123);
	Tour.Side = 3;
	Tour.SideConfirmed = true;
	if (!Front.empty()) Select(0);
	shoot("holo_tour_nod", 123);
	End();
}


void WdtScreenClass::Holo_Probe_Hits(int part)
{
	HoloShellClass const & holo = HoloShellClass::Get();
	int hits = 0;
	int placed = 0;
	int hidden = 0;
	for (int region = part * WDT_TOUR_SLICE; region < (part + 1) * WDT_TOUR_SLICE && region < HOLO_TERRITORIES; region++) {
		HoloTerritoryType const & t = holo.Territory(region);
		if (!t.Placed) continue;
		placed++;
		HoloDome::PointType const p = HoloDome::Project(holo.Dome(), t.Lat, t.Lon);
		int const hit = p.Visible ? holo.Pick(p.X, p.Y) : -2;
		if (hit == -2) hidden++;
		if (hit == region) hits++;
		DebugString("WDT: holo hit-test %s reticle at %.0f,%.0f -> %s\n", Code(region).c_str(), p.X, p.Y,
			hit >= 0 ? Code(hit).c_str() : (hit == -1 ? "no territory" : "off the dome"));
	}
	DebugString("WDT: holo hit-test %s: %d of %d reticles hit their own territory, %d off the dome or its clip\n", Continent(part * WDT_TOUR_SLICE),
		hits, placed, hidden);
}


void WdtScreenClass::Shoot(char const * path, double lat, double lon, double zoom, int select, int width, int height)
{
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	PreviewStopped = true;
	HoverRegion = -1;
	Selected = Front.empty() ? -1 : std::clamp(select, -1, (int)Front.size() - 1);
	Overview = Selected < 0;
	if (Selected >= 0) {
		View = Frame_Selection();
	} else if (lat < -90.0) {
		View = Home;
	} else {
		View.Lat = lat;
		View.Lon = lon;
		View.Zoom = std::clamp(zoom, ZOOM_MIN, ZOOM_MAX);
	}
	Flying = false;
	Dirty = true;
	Snapshot(path, width, height);
}


int WdtScreenClass::Shot_Deploy(void)
{
	Begin();
	int result = -1;
	int const index = Front_Index_In(WDT_TOUR_CONTINENTS - 1);
	if (Choosing() || index < 0) {
		DebugString("HoloShot: tour battle: nothing to deploy (side %s, contested in the last theatre %d)\n", Choosing() ? "not chosen" : "chosen", index);
	} else {
		Select(index);
		DebugString("HoloShot: tour battle: deploying territory %d, %s\n", Front[index], Tour.Territory[Front[index]].Name);
		result = Deploy();
	}
	End();
	return(result);
}


int WdtScreenClass::Front_Index_In(int part) const
{
	for (size_t index = 0; index < Front.size(); index++) {
		if (Front[index] / WDT_TOUR_SLICE == part) return((int)index);
	}
	return(-1);
}


void WdtScreenClass::Probe_Hits(int part)
{
	int hits = 0;
	int placed = 0;
	for (int region = part * WDT_TOUR_SLICE; region < (part + 1) * WDT_TOUR_SLICE && region < WDT_REGIONS; region++) {
		if (!Geo[region].Placed) continue;
		float x = 0.0f;
		float y = 0.0f;
		if (!Project(View, Geo[region].Lat, Geo[region].Lon, x, y)) continue;
		placed++;
		int hit = Region_At(x, y);
		if (hit == region) hits++;
		DebugString("WDT: hit-test %s reticle at %.0f,%.0f -> %s\n", Code(region).c_str(), x, y, hit >= 0 ? Code(hit).c_str() : "none");
	}
	DebugString("WDT: hit-test %s: %d of %d reticles hit their own territory\n", Continent(part * WDT_TOUR_SLICE), hits, placed);
}


bool WdtScreenClass::Make_Front_Preview(int index)
{
	if (index < 0 || index >= (int)Front.size()) return(false);
	int region = Front[index];
	if (PreviewReady[region]) return(true);
	if (PreviewPaths[region][0] == '\0') return(false);
	bool made = WDT_Tour_Render_Preview(region, nullptr);
	PreviewReady[region] = made;
	PreviewShown = -1;
	DebugString("WDT: preview of %s %s\n", Code(region).c_str(), made ? "made" : "not made");
	return(made);
}


// Test only (-SHELLSHOT=): milliseconds on the high-resolution clock, for the timing hooks below.
static double Test_Clock_Ms(void)
{
	LARGE_INTEGER frequency, now;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&now);
	return(now.QuadPart * 1000.0 / frequency.QuadPart);
}


void WdtScreenClass::Time_Frames(char const * name, int width, int height, int frames, bool full_borders)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return;
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	FullBorders = full_borders;

	// The first frame resamples the Earth for this view; a still view then copies it, as the screen does between moves.
	canvas.Clear(SHELL_BLACK);
	Shell_Draw_Grid(canvas);
	Render(canvas);
	canvas.Sync();
	DebugString("WDT: timing %s %dx%d borders=%s frames=%d start\n", name, width, height, full_borders ? "full" : "simplified", frames);
	double const start = Test_Clock_Ms();
	for (int frame = 0; frame < frames; frame++) {
		canvas.Clear(SHELL_BLACK);
		Shell_Draw_Grid(canvas);
		Render(canvas);
		canvas.Sync();
	}
	DebugString("WDT: timing %s %dx%d borders=%s frames=%d end: %.2f ms per frame\n", name, width, height, full_borders ? "full" : "simplified", frames,
		(Test_Clock_Ms() - start) / std::max(frames, 1));
	FullBorders = false;
}


void WdtScreenClass::Set_Projection(int mode, double meridian)
{
	EqualMode = mode;
	EqualMeridian = meridian;
	Home = Frame_All();
	View = Home;
	EarthFrame.clear();
	BaseCache.clear();
	BaseKey = BaseKeyType();
}


// The camera at a fraction of the flight from one framing to another, as Tick moves it.
static CameraType Flight_At(CameraType const & from, CameraType const & to, double fraction)
{
	double const t = std::clamp(fraction, 0.0, 1.0);
	double const e = t * t * (3.0 - 2.0 * t);
	CameraType camera = to;
	if (t >= 1.0) return(camera);
	camera.Lat = from.Lat + (to.Lat - from.Lat) * e;
	camera.Lon = Wrap180(from.Lon + Wrap180(to.Lon - from.Lon) * e);
	camera.Zoom = exp(log(from.Zoom) + (log(to.Zoom) - log(from.Zoom)) * e);
	return(camera);
}


void WdtScreenClass::Shoot_Flight(char const * path, int select, double fraction, int width, int height)
{
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	PreviewStopped = true;
	HoverRegion = -1;
	Selected = Front.empty() ? -1 : std::clamp(select, -1, (int)Front.size() - 1);
	Overview = Selected < 0;
	View = Flight_At(Home, Frame_Selection(), fraction);
	Flying = false;
	Dirty = true;
	Snapshot(path, width, height);
	DebugString("WDT: flight picture %s mode %d at %.2f: lat %.3f lon %.3f zoom %.3f\n", path, EqualMode, fraction, View.Lat, View.Lon, View.Zoom);
}


void WdtScreenClass::Probe_View(char const * name, int part, int width, int height)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return;
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	canvas.Clear(SHELL_BLACK);
	Render(canvas);
	int hits = 0;
	int reachable = 0;
	int away = 0;
	for (int region = part * WDT_TOUR_SLICE; region < (part + 1) * WDT_TOUR_SLICE && region < WDT_REGIONS; region++) {
		if (!Geo[region].Placed) continue;
		float x = 0.0f;
		float y = 0.0f;
		Project(View, Geo[region].Lat, Geo[region].Lon, x, y);
		// Tick asks Region_At only for the map band left of the list.
		if (x < 0.0f || x >= LIST_X || y <= MAP_TOP || y >= MAP_BOTTOM) {
			away++;
			continue;
		}
		reachable++;
		int hit = Region_At(x, y);
		if (hit == region) {
			hits++;
		} else {
			DebugString("WDT: probe %s mode %d %dx%d: reticle of %s at %.0f,%.0f picks %s\n", name, EqualMode, width, height, Code(region).c_str(), x, y, hit >= 0 ? Code(hit).c_str() : "none");
		}
	}
	DebugString("WDT: probe %s mode %d %dx%d %s: %d of %d reticles in the map band hit their own territory (%d outside the band or under the list)\n",
		name, EqualMode, width, height, Continent(part * WDT_TOUR_SLICE), hits, reachable, away);
}


void WdtScreenClass::Probe_Agreement(char const * name, int points)
{
	// The territory whose outline holds a latitude and longitude, as the raster fill paints it (even-odd per ring).
	// Each ring is unwrapped from its first point and moved a whole turn to lie nearest the point.
	std::vector<double> xs;
	auto holder = [this, &xs](double lat, double lon) {
		for (int region = WDT_REGIONS - 1; region >= 0; region--) {
			bool inside = false;
			for (std::vector<float> const & ring : Geo[region].Rings) {
				size_t const count = ring.size() / 2;
				if (count < 3) continue;
				xs.resize(count);
				double low = 1e9, high = -1e9;
				for (size_t i = 0; i < count; i++) {
					xs[i] = i == 0 ? Wrap180(ring[1] - lon) : xs[i - 1] + Wrap180(ring[i * 2 + 1] - ring[(i - 1) * 2 + 1]);
					low = std::min(low, xs[i]);
					high = std::max(high, xs[i]);
				}
				double const middle = (low + high) * 0.5;
				double const turn = Wrap180(middle) - middle;
				for (size_t i = 0, j = count - 1; i < count; j = i++) {
					double const yi = ring[i * 2];
					double const yj = ring[j * 2];
					if ((yi > lat) != (yj > lat)) {
						double const xi = xs[i] + turn;
						double const xj = xs[j] + turn;
						if (0.0 < xj + (lat - yj) / (yi - yj) * (xi - xj)) inside = !inside;
					}
				}
			}
			if (inside) return(region);
		}
		return(-1);
	};
	auto truth = [&](float x, float y) {
		double lat, lon;
		if (EqualMode != 0) {
			EqualFrameType const f = Equal_Frame(View);
			double east;
			if (!EqualEarth::Inverse(f.Xc + (x - ANCHOR_X) / f.S, f.Yc + (ANCHOR_Y - y) / f.S, lat, east)) return(-1);
			lon = Wrap180(f.LonC + east);
		} else {
			lat = View.Lat + (ANCHOR_Y - y) / View.Zoom;
			lon = Wrap180(View.Lon + (x - ANCHOR_X) / View.Zoom_X());
			if (fabs(lat) > 90.0) return(-1);
		}
		return(holder(lat, lon));
	};
	uint32_t seed = 12345u;
	auto next = [&seed]() {seed = seed * 1664525u + 1013904223u; return((seed >> 8) / 16777216.0);};
	int agree = 0;
	int border = 0;
	int elsewhere = 0;
	int land = 0;
	for (int at = 0; at < points; at++) {
		float const x = (float)(next() * (LIST_X - 1.0));
		float const y = (float)(MAP_TOP + 1.0 + next() * (MAP_BOTTOM - MAP_TOP - 2.0));
		int const want = truth(x, y);
		int const got = Region_At(x, y);
		if (want >= 0) land++;
		if (want == got) {
			agree++;
			continue;
		}
		// Within a few design units of a border the simplified outline may differ from the raster.
		bool by_border = false;
		float const d = 6.0f;
		float const offsets[4][2] = {{d, 0.0f}, {-d, 0.0f}, {0.0f, d}, {0.0f, -d}};
		for (auto const & o : offsets) {
			if (truth(x + o[0], y + o[1]) != want || Region_At(x + o[0], y + o[1]) == want) by_border = true;
		}
		if (by_border) {
			border++;
		} else {
			elsewhere++;
			if (elsewhere <= 5) DebugString("WDT: agreement %s mode %d: at %.0f,%.0f the mouse picks %s, the outline holds %s\n", name, EqualMode, x, y,
				got >= 0 ? Code(got).c_str() : "none", want >= 0 ? Code(want).c_str() : "none");
		}
	}
	DebugString("WDT: agreement %s mode %d: %d of %d points agree (%d on a territory), %d differ within 6 units of a border, %d differ elsewhere\n",
		name, EqualMode, agree, points, land, border, elsewhere);
}


void WdtScreenClass::Time_Flight(char const * name, int select, int width, int height, int frames)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return;
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	PreviewStopped = true;
	HoverRegion = -1;
	Selected = Front.empty() ? -1 : std::clamp(select, -1, (int)Front.size() - 1);
	Overview = false;
	Flying = false;
	CameraType const to = Frame_Selection();
	double const start = Test_Clock_Ms();
	for (int frame = 0; frame < frames * 2; frame++) {
		double const t = (frame % frames + 1) / (double)frames;
		View = frame < frames ? Flight_At(Home, to, t) : Flight_At(to, Home, t);
		canvas.Clear(SHELL_BLACK);
		Shell_Draw_Grid(canvas);
		Render(canvas);
		canvas.Sync();
	}
	double const ms = (Test_Clock_Ms() - start) / (frames * 2);
	DebugString("WDT: timing flight %s mode %d %dx%d frames %d: %.2f ms per frame\n", name, EqualMode, width, height, frames * 2, ms);
	View = Home;
	Selected = -1;
	Overview = true;
}


void WdtScreenClass::Time_Phases(char const * name, int select, int width, int height, int frames)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return;
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	PreviewStopped = true;
	HoverRegion = -1;
	Selected = Front.empty() ? -1 : std::clamp(select, -1, (int)Front.size() - 1);
	Overview = false;
	Flying = false;
	CameraType const to = Frame_Selection();
	double earth = 0.0;
	double graticule = 0.0;
	double borders = 0.0;
	for (int frame = 0; frame < frames * 2; frame++) {
		double const t = (frame % frames + 1) / (double)frames;
		View = frame < frames ? Flight_At(Home, to, t) : Flight_At(to, Home, t);
		canvas.Clear(SHELL_BLACK);
		canvas.Sync();
		double const t0 = Test_Clock_Ms();
		Draw_Earth(canvas, View, 1e9);
		canvas.Sync();
		double const t1 = Test_Clock_Ms();
		Draw_Graticule(canvas, View);
		canvas.Sync();
		double const t2 = Test_Clock_Ms();
		canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
		Draw_Borders(canvas, false);
		canvas.Clear_Clip();
		canvas.Sync();
		double const t3 = Test_Clock_Ms();
		earth += t1 - t0;
		graticule += t2 - t1;
		borders += t3 - t2;
	}
	int const n = frames * 2;
	DebugString("WDT: phases flight %s mode %d %dx%d frames %d: earth %.2f graticule %.2f outlines %.2f ms per frame\n", name, EqualMode, width, height, n,
		earth / n, graticule / n, borders / n);
	View = Home;
	Selected = -1;
	Overview = true;
}


void WdtScreenClass::Time_Hover(char const * name, int width, int height, int frames)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) return;
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	PreviewStopped = true;
	Selected = -1;
	Overview = true;
	Flying = false;
	View = Home;
	// The mouse steps through the contested territories, one a frame; each step changes the map base's key.
	HoverRegion = -1;
	canvas.Clear(SHELL_BLACK);
	Render(canvas);
	canvas.Sync();
	double const start = Test_Clock_Ms();
	for (int frame = 0; frame < frames; frame++) {
		HoverRegion = Front.size() >= 2 ? Front[frame % Front.size()] : (frame % 2 == 0 ? (Front.empty() ? 0 : Front[0]) : -1);
		canvas.Clear(SHELL_BLACK);
		Shell_Draw_Grid(canvas);
		Render(canvas);
		canvas.Sync();
	}
	double const ms = (Test_Clock_Ms() - start) / std::max(frames, 1);
	DebugString("WDT: timing hover %s mode %d %dx%d frames %d: %.2f ms per frame\n", name, EqualMode, width, height, frames, ms);
	HoverRegion = -1;
}


/// <summary>
/// Plays a territory line and steps the screen's loop for a third of a second: Call_Back's
/// Announce_Duck_Update (ShellScreenClass::Pump, before Tick), Tick's duck calls, then the time
/// a redraw takes. Three ways: Tick's two calls of the first build alone, the same two calls with
/// Call_Back, and the one call Tick makes now with Call_Back. Logs how far the duck went down.
/// </summary>
void WdtScreenClass::Probe_Duck(void)
{
	Overview = true;
	Selected = -1;
	Deploying = false;
	Tour.Side = 2;
	Tour.SideConfirmed = true;
	LaunchVoices.clear();
	if (LaunchHandle != INVALID_SAMPLE_HANDLE) {
		Audio.Stop_Sample(LaunchHandle);
		LaunchHandle = INVALID_SAMPLE_HANDLE;
	}
	int const saved = Tour.Territory[0].Owner;
	Tour.Territory[0].Owner = 1;
	// The duck is a player option; the probe measures it switched on, as it is by default.
	bool const duck_option = Options.IsAnnouncerDuck;
	Options.IsAnnouncerDuck = true;
	char const * const ways[3] = {"two calls a frame, no Call_Back", "two calls a frame, with Call_Back", "one call a frame, with Call_Back"};
	for (int way = 0; way < 3; way++) {
		Announce_Duck_Reset();
		DWORD now = 1000;
		VoiceFocus = -1;
		HoverRegion = 0;
		Territory_Voice_AI(now);
		now += 600;
		Territory_Voice_AI(now);
		bool sounding = VoiceHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(VoiceHandle);
		for (int frame = 0; frame < 16; frame++) {
			if (way > 0) Announce_Duck_Update();
			if (way < 2) Announce_Duck_Briefing(LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle));
			Duck_For_Lines();
			Sleep(20);
		}
		DebugString("WDT: duck probe, %s: territory line %s, audio device %s, duck amount %.2f\n", ways[way], sounding ? "sounding" : "silent", Audio_Available() ? "open" : "not open", Announce_Duck_Amount());
		if (VoiceHandle != INVALID_SAMPLE_HANDLE) {
			Audio.Stop_Sample(VoiceHandle);
			VoiceHandle = INVALID_SAMPLE_HANDLE;
		}
	}
	Announce_Duck_Reset();
	Options.IsAnnouncerDuck = duck_option;
	HoverRegion = -1;
	Tour.Territory[0].Owner = saved;
}


void WdtScreenClass::Probe_Voices(void)
{
	Overview = true;
	Selected = -1;
	Deploying = false;
	int const saved[3] = {Tour.Territory[0].Owner, Tour.Territory[1].Owner, Tour.Territory[2].Owner};
	Tour.Territory[0].Owner = 1;
	Tour.Territory[1].Owner = 2;
	Tour.Territory[2].Owner = 0;
	// A made-up clock: the probe steps it by hand past each half-second wait.
	DWORD now = 1000;
	for (int side = 2; side <= 3; side++) {
		Tour.Side = side;
		Tour.SideConfirmed = true;
		LaunchVoices.clear();
		if (LaunchHandle != INVALID_SAMPLE_HANDLE) {
			Audio.Stop_Sample(LaunchHandle);
			LaunchHandle = INVALID_SAMPLE_HANDLE;
		}
		VoiceFocus = -2;
		int const focus[] = {-1, 0, 1, 2, -1};
		for (int region : focus) {
			HoverRegion = region;
			Territory_Voice_AI(now);
			now += 600;
			Territory_Voice_AI(now);
			if (VoiceHandle != INVALID_SAMPLE_HANDLE) {
				Audio.Stop_Sample(VoiceHandle);
				VoiceHandle = INVALID_SAMPLE_HANDLE;
			}
			now += 100;
		}
	}
	HoverRegion = -1;
	for (int index = 0; index < 3; index++) {
		Tour.Territory[index].Owner = saved[index];
	}
}

}


void Shell_WDT_Holo_Shoot(char const * folder)
{
	std::unique_ptr<MFCD> mapmix;
	if (!CCFileClass("WDTMAP.INI").Is_Available() && CCFileClass("WDT.MIX").Is_Available()) {
		mapmix = std::make_unique<MFCD>("WDT.MIX", &FastKey);
	}
	double const t0 = Test_Clock_Ms();
	WdtScreenClass screen;
	DebugString("HoloShot: the tour screen was built in %.1f ms\n", Test_Clock_Ms() - t0);
	if (!screen.Is_Holo()) {
		DebugString("HoloShot: the tour is not on the holotable; no tour stills\n");
		return;
	}
	screen.Holo_Shoot(folder);
}


// Test only (-SHELLSHOT=): pictures of the tour map over every theatre, and a log of the territory lines.
void Shell_WDT_Shoot(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') return;
	std::unique_ptr<MFCD> mapmix;
	std::unique_ptr<MFCD> voxmix;
	if (!CCFileClass("WDTMAP.INI").Is_Available() && CCFileClass("WDT.MIX").Is_Available()) {
		mapmix = std::make_unique<MFCD>("WDT.MIX", &FastKey);
	}
	if (!CCFileClass("00-W000.v00").Is_Available() && CCFileClass("WDTVOX.MIX").Is_Available()) {
		voxmix = std::make_unique<MFCD>("WDTVOX.MIX", &FastKey);
	}
	struct {
		char const * Name;
		double Lat;
		double Lon;
		double Width;			// Degrees of longitude across the 3840-unit design width, 0 for the whole tour.
	} const views[] = {
		{"wdt_overview", -100.0, 0.0, 0.0},
		{"wdt_na_west_coast", 41.0, -119.0, 26.0},
		{"wdt_north_america", 38.0, -96.0, 80.0},
		{"wdt_europe", 48.0, 15.0, 80.0},
		{"wdt_east_asia", 33.0, 113.0, 85.0},
	};
	WdtScreenClass screen(false);
	// Files in the working folder choose what a test run takes (players never reach this function):
	//   wdt_shoot_before.flag  everything in the plate carree of the earlier builds (the "before" pictures);
	//   wdt_shoot_lite.flag    the East Asia pictures only (border variants);
	//   wdt_shoot_full.flag    also the projection's question pictures (q1_*), the mouse-against-outline agreement
	//                          probes and the 4K timing rounds of both projections;
	//   wdt_shoot_timing.flag  also the 4K timing rounds, without the q1_* pictures and the agreement probes.
	// With none of them the run takes the tour pictures, the reticle probes and the still-frame timing only.
	bool const before = GetFileAttributesA("wdt_shoot_before.flag") != INVALID_FILE_ATTRIBUTES;
	bool const lite = GetFileAttributesA("wdt_shoot_lite.flag") != INVALID_FILE_ATTRIBUTES;
	bool const full = GetFileAttributesA("wdt_shoot_full.flag") != INVALID_FILE_ATTRIBUTES;
	bool const timing = full || GetFileAttributesA("wdt_shoot_timing.flag") != INVALID_FILE_ATTRIBUTES;
	if (before) screen.Set_Projection(0, 11.0);
	for (auto const & view : views) {
		if (lite && strcmp(view.Name, "wdt_east_asia") != 0) continue;
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/%s.bmp", folder, view.Name);
		double zoom = view.Width > 0.0 ? 3840.0 / view.Width : 0.0;
		screen.Shoot(path, view.Lat, view.Lon, zoom, -1, 3840, 2160);
		// The mouse over each reticle of the theatre in view, through the outlines just drawn.
		if (strcmp(view.Name, "wdt_north_america") == 0) screen.Probe_Hits(0);
		if (strcmp(view.Name, "wdt_europe") == 0) screen.Probe_Hits(1);
		if (strcmp(view.Name, "wdt_east_asia") == 0) screen.Probe_Hits(2);
	}
	// The theatres after the compiled three, each framed on its middle 100 degrees across.
	for (int part = WDT_TOUR_COMPILED_THEATRES; part < WDT_TOUR_CONTINENTS && !lite; part++) {
		double lat = 0.0;
		double lon = 0.0;
		if (!screen.Theatre_Middle(part, lat, lon)) continue;
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/wdt_%s.bmp", folder, WDT_Theatre_File_Name(part).c_str());
		screen.Shoot(path, lat, lon, 3840.0 / 100.0, -1, 3840, 2160);
		screen.Probe_Hits(part);
	}

	// The whole-tour view the screen opens on, and the first contested territory of each theatre chosen with its
	// battlefield and the tour's totals in the inspector, at 4K and at 1080p. At each, the mouse at every reticle of
	// every theatre, and at random points of the map band against the outlines' own latitudes and longitudes.
	int const sizes[2][2] = {{3840, 2160}, {1920, 1080}};
	for (auto const & size : sizes) {
		char path[MAX_PATH];
		if (!lite) {
			snprintf(path, sizeof(path), "%s/wdt_overview_%dx%d.bmp", folder, size[0], size[1]);
			screen.Shoot(path, -100.0, 0.0, 0.0, -1, size[0], size[1]);
			for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) screen.Probe_View("overview", part, size[0], size[1]);
			if (size[0] == 3840 && full) screen.Probe_Agreement("overview", 4000);
		}
		for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
			if (lite && part != 2) continue;
			int const index = screen.Front_Index_In(part);
			if (index < 0) continue;
			screen.Make_Front_Preview(index);
			// The first contested territory keeps the name the earlier pictures used.
			if (index == 0) {
				snprintf(path, sizeof(path), "%s/wdt_selected_%dx%d.bmp", folder, size[0], size[1]);
			} else {
				snprintf(path, sizeof(path), "%s/wdt_selected_%s_%dx%d.bmp", folder, WDT_Theatre_File_Name(part).c_str(), size[0], size[1]);
			}
			screen.Shoot(path, -100.0, 0.0, 0.0, index, size[0], size[1]);
			char name[64];
			snprintf(name, sizeof(name), "selected_%s", WDT_Theatre_File_Name(part).c_str());
			for (int other = 0; other < WDT_TOUR_CONTINENTS; other++) screen.Probe_View(name, other, size[0], size[1]);
			if (size[0] == 3840 && full) screen.Probe_Agreement(name, 4000);
		}
	}
	int const asia = screen.Front_Index_In(2);
	if (lite || before) return;

	// Owner question: the views players reach (the whole tour, a chosen territory, and the middle of the one-second
	// flight between them) in Equal Earth on 11E (the screen's own), Equal Earth on the camera's meridian, and the
	// plate carree of the earlier builds. Mid-flight frames a quarter and three quarters in are probed too: on the
	// camera's meridian the world's edge sweeps across the tour there.
	struct {int Mode; char const * Name;} const modes[] = {{1, "ee1"}, {2, "ee2"}, {0, "pc"}};
	for (auto const & mode : modes) {
		if (!full) break;
		screen.Set_Projection(mode.Mode, 11.0);
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/q1_%s_overview.bmp", folder, mode.Name);
		screen.Shoot(path, -100.0, 0.0, 0.0, -1, 3840, 2160);
		for (int part = 0; part < WDT_TOUR_CONTINENTS; part += 2) {
			int const index = screen.Front_Index_In(part);
			if (index < 0) continue;
			snprintf(path, sizeof(path), "%s/q1_%s_selected_%s.bmp", folder, mode.Name, WDT_Theatre_File_Name(part).c_str());
			screen.Shoot(path, -100.0, 0.0, 0.0, index, 3840, 2160);
			for (double fraction : {0.25, 0.5, 0.75}) {
				snprintf(path, sizeof(path), "%s/q1_%s_flight%02d_%s.bmp", folder, mode.Name, (int)(fraction * 100.0), WDT_Theatre_File_Name(part).c_str());
				screen.Shoot_Flight(path, index, fraction, fraction == 0.5 ? 3840 : 640, fraction == 0.5 ? 2160 : 360);
				char name[64];
				snprintf(name, sizeof(name), "flight%02d_%s", (int)(fraction * 100.0), WDT_Theatre_File_Name(part).c_str());
				screen.Probe_Agreement(name, 4000);
			}
		}
	}

	// The cost of the frames players see while the camera moves: the flight to a chosen territory and back, every
	// frame drawn anew at 4K; of a still 4K frame; and of a 4K frame after the mouse moved to another territory.
	// Today's plate carree against Equal Earth, six rounds in the order AB BA AB BA AB BA, then where the time of a
	// flight frame goes (the Earth, the graticule, the outlines) in each projection.
	int const na = screen.Front_Index_In(0);
	for (int round = 0; round < 6 && timing; round++) {
		int const order[2] = {round % 2 == 0 ? 0 : 1, round % 2 == 0 ? 1 : 0};
		for (int mode : order) {
			screen.Set_Projection(mode, 11.0);
			DebugString("WDT: timing round %d mode %d\n", round + 1, mode);
			if (na >= 0) screen.Time_Flight("north_america", na, 3840, 2160, 30);
			if (asia >= 0) screen.Time_Flight("east_asia", asia, 3840, 2160, 30);
			char path[MAX_PATH];
			snprintf(path, sizeof(path), "%s/timing_still_%d.bmp", folder, mode);
			screen.Shoot(path, -100.0, 0.0, 0.0, -1, 640, 360);
			char name[32];
			snprintf(name, sizeof(name), "overview_still_mode%d", mode);
			screen.Time_Frames(name, 3840, 2160, 30, false);
			screen.Time_Hover("overview", 3840, 2160, 30);
		}
	}
	for (int round = 0; round < 2 && timing; round++) {
		for (int mode : {0, 1}) {
			screen.Set_Projection(mode, 11.0);
			if (na >= 0) screen.Time_Phases("north_america", na, 3840, 2160, 30);
			if (asia >= 0) screen.Time_Phases("east_asia", asia, 3840, 2160, 30);
		}
	}
	screen.Set_Projection(1, 11.0);

	// The cost of a still 4K frame, every ring drawn in full (as the first build did) and simplified and culled.
	struct {
		char const * Name;
		double Lat;
		double Lon;
		double Width;
	} const timed[] = {
		{"overview", -100.0, 0.0, 0.0},
		{"north_america", 38.0, -96.0, 80.0},
		{"east_asia", 33.0, 113.0, 85.0},
	};
	for (auto const & view : timed) {
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/timing_%s.bmp", folder, view.Name);
		screen.Shoot(path, view.Lat, view.Lon, view.Width > 0.0 ? 3840.0 / view.Width : 0.0, -1, 640, 360);
		for (int round = 0; round < 3; round++) {
			screen.Time_Frames(view.Name, 3840, 2160, 30, true);
			screen.Time_Frames(view.Name, 3840, 2160, 30, false);
		}
	}

	screen.Probe_Voices();
	screen.Probe_Duck();
}


/// <summary>
/// Runs the v2 World Domination Tour screen in place of the side, continent, territory and map dialogs.
/// </summary>
/// <returns>Returns 1 if a battle is ready, 0 if the player went back, and -1 if the shell is
/// unavailable at this resolution and the old dialogs should be used.</returns>
static bool _WdtFrontSelect = false;


void Shell_WDT_Request_Front_Select(bool on)
{
	_WdtFrontSelect = on;
}


int Shell_WDT_Screen(void)
{
	// Taken here so that a request is never left over for a later visit by the early return below.
	bool const front_select = _WdtFrontSelect;
	_WdtFrontSelect = false;
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
		Shell_Holo_Hand_Over();
		Shell_Holo_Release();
		Enter_Menu_Display_Mode();
		return(-1);
	}

	// The original tour archives hold the voice-over lists (WDTMAP.INI) and the EVA and CABAL lines.
	std::unique_ptr<MFCD> mapmix;
	std::unique_ptr<MFCD> voxmix;
	if (!CCFileClass("WDTMAP.INI").Is_Available() && CCFileClass("WDT.MIX").Is_Available()) {
		mapmix = std::make_unique<MFCD>("WDT.MIX", &FastKey);
	}
	if (!CCFileClass("00-W000.v00").Is_Available() && CCFileClass("WDTVOX.MIX").Is_Available()) {
		voxmix = std::make_unique<MFCD>("WDTVOX.MIX", &FastKey);
	}

	int result = 0;
	{
		WdtScreenClass screen;
		Shell_Mark_Transition("tour map");
		if (front_select) {
			screen.Select_First_Front();
		}
		result = Holo_Shot_World_Battle() ? screen.Shot_Deploy() : screen.Run();
	}
	if (result != 1) {
		Theme.Play_Song(Fetch_Main_Menu_Theme());
		Enter_Menu_Display_Mode();
		return(0);
	}
	// Deploying: the holotable fades out over the battle's loading and its GPU layers go.
	Shell_Holo_Hand_Over();
	Shell_Holo_Release();
	Theme.Stop(true);
	return(1);
}
