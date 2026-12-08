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
#include "addon.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "discordrpc.h"
#include "announceduckgame.h"
#include "campaignsteps.h"
#include "dsaudio.h"
#include "fsmapsel.h"
#include "globals.h"
#include "goptions.h"
#include "houstype.h"
#include "ini.h"
#include "mixfile.h"
#include "_keyboar.h"
#include "conquer.h"
#include "keyboard.h"
#include "mainopt.h"
#include "mapgen.h"
#include "mschoice.h"
#include "preview.h"
#include "profile.h"
#include "rawfile.h"
#include "scenario.h"
#include "shelldraw.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "surface.h"
#include "theme.h"
#include "themeplan.h"
#include "vox.h"
#include "worlddom.h"
#include "xsurface.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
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
	char const * Source;
	char const * ListCode;
	char const * List;
	char const * LogCode;
	char const * Log;
	char const * Plotting;
	char const * Ready;
	char const * Confirm;
	char const * Voice;
};

// Dressed like the briefing that follows: GDI's EVA operations map, Nod's CABAL directive.
// The third is Nod's map once CABAL has turned on the Brotherhood (Firestorm, from Nod mission 5).
SideThemeType const _Themes[3] = {
	{SHELL_AMBER, "GDI", "OPERATIONS MAP", "GDI COMMAND " SHELL_DOT " EVA STRATEGIC UPLINK",
		"OPS", "AVAILABLE OPERATIONS", "LOG", "CAMPAIGN RECORD",
		"PLOTTING COURSE" SHELL_ELLIPSIS, "SELECT THE NEXT OPERATION", "PROCEED", "EVA"},
	{SHELL_RED, "NOD", "DIRECTIVE MAP", "BROTHERHOOD OF NOD " SHELL_DOT " CABAL RELAY",
		"TGT", "CHOOSE YOUR TARGET", "REC", "THE PATH SO FAR",
		"CABAL IS CALCULATING" SHELL_ELLIPSIS, "CHOOSE THE PATH OF NOD", "EXECUTE", "CABAL"},
	{SHELL_RED, "NOD", "DIRECTIVE MAP", "BROTHERHOOD OF NOD " SHELL_DOT " FIELD RELAY",
		"TGT", "CHOOSE YOUR TARGET", "REC", "THE PATH SO FAR",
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


std::string Format_Position(double lat, double lon)
{
	char text[64];
	snprintf(text, sizeof(text), "%.1f" SHELL_DEGREE "%c %.1f" SHELL_DEGREE "%c",
		fabs(lat), lat >= 0.0 ? 'N' : 'S', fabs(lon), lon >= 0.0 ? 'E' : 'W');
	return(text);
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
**	The original map-selection screens, georeferenced: Shell\CAMPAIGNMAP.TXT, written by
**	modernization\tools\mapsel\extract_mapsel.py. Each stage holds the GDI and Nod
**	territory, the selectable regions by click map colour, and where each reticle stood.
*/
struct GeoRingType
{
	char Layer = 0;				// 'G', 'N' or 'T'.
	int Key = -1;				// For a target region, its click map colour.
	std::vector<float> Points;	// lat, lon pairs.
};


struct GeoTargetType
{
	int Key = -1;
	double Lat = 0.0;
	double Lon = 0.0;
	std::string Leads;			// The stage the selection leads to.
};


struct GeoStageType
{
	std::string Label;
	std::string Movie;
	int FitKm = 0;
	std::vector<GeoRingType> Rings;
	std::vector<GeoTargetType> Targets;

	GeoTargetType const * Target_Leading_To(std::string const & label) const
	{
		for (GeoTargetType const & target : Targets) {
			if (_stricmp(target.Leads.c_str(), label.c_str()) == 0) return(&target);
		}
		return(nullptr);
	}

	GeoTargetType const * Target_Key(int key) const
	{
		for (GeoTargetType const & target : Targets) {
			if (target.Key == key) return(&target);
		}
		return(nullptr);
	}
};


std::vector<GeoStageType> Load_Campaign_Map(void)
{
	std::vector<GeoStageType> stages;

	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\CAMPAIGNMAP.TXT");
	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) {
		DebugString("MapSelect: Shell\\CAMPAIGNMAP.TXT is missing; no territories\n");
		return(stages);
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
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty() || line[0] == '#') continue;

		char const * cursor = line.c_str();
		char word[64] = "";
		int used = 0;
		if (sscanf(cursor, "%63s%n", word, &used) != 1) continue;
		cursor += used;

		if (strcmp(word, "stage") == 0) {
			char label[64] = "";
			char movie[64] = "";
			sscanf(cursor, "%63s %63s", label, movie);
			stages.emplace_back();
			stages.back().Label = label;
			stages.back().Movie = movie;
		} else if (stages.empty()) {
			continue;
		} else if (strcmp(word, "fit") == 0) {
			sscanf(cursor, "%d", &stages.back().FitKm);
		} else if (strcmp(word, "target") == 0) {
			GeoTargetType target;
			char leads[64] = "";
			if (sscanf(cursor, "%d %lf %lf %63s", &target.Key, &target.Lat, &target.Lon, leads) >= 3) {
				target.Leads = leads;
				stages.back().Targets.push_back(target);
			}
		} else if (strcmp(word, "ring") == 0) {
			char layer[16] = "";
			if (sscanf(cursor, "%15s%n", layer, &used) != 1) continue;
			cursor += used;
			GeoRingType ring;
			ring.Layer = layer[0];
			if (ring.Layer == 'T') ring.Key = atoi(layer + 1);
			while (*cursor != '\0') {
				char * next = nullptr;
				float value = strtof(cursor, &next);
				if (next == cursor) break;
				ring.Points.push_back(value);
				cursor = next;
			}
			if (ring.Points.size() >= 6 && (ring.Points.size() & 1) == 0) {
				stages.back().Rings.push_back(std::move(ring));
			}
		}
	}
	return(stages);
}


GeoStageType const * Find_Geo(std::vector<GeoStageType> const & stages, std::string const & label)
{
	for (GeoStageType const & stage : stages) {
		if (_stricmp(stage.Label.c_str(), label.c_str()) == 0) return(&stage);
	}
	return(nullptr);
}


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
void Size_Grid(HoldGridType & raster, GeoStageType const * stage)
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
	raster.Cell = std::max(0.006, std::max(top - bottom, right - left) / 4000.0);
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

	// Mods and corrections: Shell\MISSIONMAP.INI [Locations] Map=lat,lon,Place
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\MISSIONMAP.INI");
	wchar_t key[64];
	MultiByteToWideChar(CP_ACP, 0, place.Map.c_str(), -1, key, 64);
	wchar_t value[256] = L"";
	if (GetPrivateProfileStringW(L"Locations", key, L"", value, 256, path) > 0) {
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

		void Load_Earth_Maps(void);
		bool Project(CameraType const & camera, double lat, double lon, float & x, float & y) const;
		void Draw_Earth(ShellCanvasClass & canvas, CameraType const & camera, double radius);
		void Draw_Graticule(ShellCanvasClass & canvas, CameraType const & camera);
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
		TerritoryType Territory;

		// The vector Earth, and this frame's land edges and strokes in device pixels.
		VecEarthType Vec;
		bool HaveVec = false;
		std::vector<EdgeType> FrameEdges;
		std::vector<SegType> FrameSegs;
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
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {return(Selected + 1);}
		virtual bool Header_Nod(void) const override {return(!GDI);}
		virtual void Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const override;

	private:
		enum {
			HIT_CHOICE = 1,
			HIT_MARKER,
			HIT_CONFIRM,
			HIT_REPLAY,
			HIT_MENU,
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
		double Bump;
		bool Landed;
		int Revealed;
		DWORD LastFrame;
		std::string Readout;

		int VoiceHandle;
		char const * VoiceQueued;
		DWORD VoiceAt;

		// The original screens: this stage's and the last one's territory, swept from one to
		// the other outward from the mission just won.
		std::vector<GeoStageType> Geo;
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
	Bump(0.0),
	Landed(false),
	Revealed(0),
	LastFrame(0),
	Readout(),
	VoiceHandle(-1),
	VoiceQueued(nullptr),
	VoiceAt(0),
	Geo(),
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
	// was chosen from, georeferenced.
	Geo = Load_Campaign_Map();
	if (!PathLabels.empty()) {
		NowGeo = Find_Geo(Geo, PathLabels.back());
		WasGeo = Find_Geo(Geo, Stage_Before(PathLabels.back()));
	}
	for (PlaceType & place : Trail) {
		if (place.Stage.empty()) continue;
		GeoStageType const * from = Find_Geo(Geo, Stage_Before(place.Stage));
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

	Build_Territory();
	Load_Earth_Maps();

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


// The vector Earth when it is there; the raster one only when it is not, so the screen holds
// one or the other in memory.
void EarthViewClass::Load_Earth_Maps(void)
{
	HaveVec = Load_Vec_Earth(Vec);
	if (!HaveVec) Vec = VecEarthType();
	HaveEarth = HaveVec || Load_Earth(Full, Half);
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
	for (ChoiceType const & choice : Choices) targets.push_back(&choice.Where);
	if (!Trail.empty()) targets.push_back(&Trail.back());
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

	// A long flight climbs away from the ground on the way, like a camera pulling back.
	double distance = Arc_Degrees(From.Lat, From.Lon, To.Lat, To.Lon);
	Bump = std::clamp(distance / 55.0, 0.0, 1.3);
	FlightTime = (DWORD)(1300.0 + 1500.0 * std::min(distance / 100.0, 1.0));
	PlotTime = 520 + 200 * (DWORD)Choices.size();
	if (sound) Play_Sound("Overlay");
}


void MapSelectScreenClass::Finish_Flight(void)
{
	// Moves the flight's start back so it has just ended.
	Start = GetTickCount() - (HoldTime + FlightTime + PlotTime);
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

	double e = Ease((elapsed - HoldTime) / (double)FlightTime);
	CameraType camera;
	Slerp(From.Lat, From.Lon, To.Lat, To.Lon, e, camera.Lat, camera.Lon);
	double zoom = log(From.Zoom) + (log(To.Zoom) - log(From.Zoom)) * e - Bump * sin(PI * e);
	camera.Zoom = exp(zoom);
	Clamp_Camera(camera);
	return(camera);
}


bool EarthViewClass::Project(CameraType const & camera, double lat, double lon, float & x, float & y) const
{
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
	if (VoiceQueued != nullptr && (int)(now - VoiceAt) >= 0) {
		if (VoiceHandle != -1) Audio.Stop_Sample(VoiceHandle);
		if (Briefing_Voice_Allowed(VoiceQueued, Options.IsExtendedAnnouncer)) {
			bool loose = VoiceQueued[0] == 'S' || VoiceQueued[0] == 's';
			VoiceHandle = loose ? Audio.File_Stream_Sample_Vol(VoiceQueued, (int)(255.0f * std::clamp(Options.VoiceVolume, 0.0f, 1.0f))) : Audio.File_Stream_Sample(VoiceQueued);
		} else {
			VoiceHandle = -1;
		}
		if (VoiceHandle != -1) Audio.Mark_Announcement(VoiceHandle);
		VoiceQueued = nullptr;
	}
	Announce_Duck_Briefing(VoiceHandle != -1 && Audio.Sample_Status(VoiceHandle));

	int hover = -1;
	if (Landed && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
		hover = Target_At(MouseX, MouseY);
	}
	bool changed = hover != HoverTarget;
	HoverTarget = hover;

	DWORD elapsed = now - Start;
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
		return(true);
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
			Stop_Voice();
			VoiceQueued = Choices[focus].Voice;
			VoiceAt = now + 500;
			changed = true;
		}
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


int MapSelectScreenClass::Click(int id, int arg, int)
{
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
	// and the strokes to draw. Each worker fills and strokes its own rows.
	std::vector<EdgeType> const * Edges;
	std::vector<SegType> const * Segs;
	float HalfWidth;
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
	static int const gdi[3] = {0xE8, 0xA3, 0x3D};
	static int const nod[3] = {0xE0, 0x40, 0x3A};
	static int const green[3] = {0x3F, 0xBF, 0x7F};
	if (code == 0) return;
	if (code == 1 || code == 2) {
		int const * tint = code == 1 ? gdi : nod;
		int amount = (92 * land) >> 8;
		for (int k = 0; k < 3; k++) rgb[k] = Mix_Channel(rgb[k], tint[k], amount);
		return;
	}
	bool stripe = ((column + row) % job.Period) < job.Period * 2 / 5;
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
	// The vector Earth is filled and stroked for these rows first.
	bool vector = job.Edges != nullptr;
	std::vector<uint8_t> coverage;
	std::vector<uint8_t> strokes;
	if (vector) {
		size_t cells = (size_t)(job.Row1 - job.Row0) * job.Width;
		coverage.assign(cells, 0);
		strokes.assign(cells, 0);
		Fill_Rows(job, coverage.data());
		Stroke_Rows(job, strokes.data());
	}

	EarthLevelType const & level = *job.Level;
	uint32_t const mask = level.Width > 0 ? (uint32_t)level.Width - 1 : 0;
	size_t const stride = (size_t)level.Width * 2;
	for (int row = job.Row0; row < job.Row1; row++) {
		double v = job.V0 + job.DV * row - 0.5;
		int y0 = (int)floor(v);
		int fy = (int)((v - y0) * 256.0);
		int y1 = y0 + 1;
		if (!vector) {
			y0 = std::clamp(y0, 0, level.Height - 1);
			y1 = std::clamp(y1, 0, level.Height - 1);
		}
		uint8_t const * r0 = vector ? nullptr : level.Texels.data() + y0 * stride;
		uint8_t const * r1 = vector ? nullptr : level.Texels.data() + y1 * stride;
		uint8_t const * cover_row = vector ? coverage.data() + (size_t)(row - job.Row0) * job.Width : nullptr;
		uint8_t const * stroke_row = vector ? strokes.data() + (size_t)(row - job.Row0) * job.Width : nullptr;

		uint32_t * out = job.Pixels + (size_t)row * job.Width;
		uint32_t u = job.U0 - 0x8000u;

		double lat = job.LatTop - job.DLat * (row + 0.5);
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
		for (int column = 0; column < job.Width; column++, u += job.DU) {
			int land = 0;
			int ink = 0;
			if (vector) {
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
			for (int k = 0; k < 3; k++) {
				rgb[k] = job.Ocean[k] + (((job.Land[k] - job.Ocean[k]) * land) >> 8);
			}
			if (any_row) {
				double along = job.DLon * (column + 0.5);
				int was = 0;
				int now = 0;
				if (old_row != nullptr) {
					int cell = (int)floor((job.WasLeft + along) / job.Was->Cell);
					if (cell >= 0 && cell < job.Was->Width) was = old_row[cell];
				}
				if (new_row != nullptr) {
					int cell = (int)floor((job.NowLeft + along) / job.Now->Cell);
					if (cell >= 0 && cell < job.Now->Width) now = new_row[cell];
				}
				{
					if (was != 0 || now != 0) {
						int blend = 256;
						if (was != now && job.Radius < 1e8) {
							double dlon = (job.OriginLeft + along) * job.OriginCos;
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
	if (EarthFrame.size() != count || EarthWidth != width || EarthHeight != height || EarthCamera != camera
			|| EarthRadius != radius || EarthSelected != chosen || EarthHover != hovered) {
		EarthFrame.resize(count);
		EarthWidth = width;
		EarthHeight = height;
		EarthCamera = camera;
		EarthRadius = radius;
		EarthSelected = chosen;
		EarthHover = hovered;

		// The same fit to the display as the screen's own layout.
		double scale = std::min(width / (double)SHELL_DESIGN_WIDTH, height / (double)SHELL_DESIGN_HEIGHT);
		double offx = (width - SHELL_DESIGN_WIDTH * scale) / 2.0;
		double offy = (height - SHELL_DESIGN_HEIGHT * scale) / 2.0;

		// Degrees per device pixel, east-west and north-south.
		double dlon = 1.0 / (camera.Zoom_X() * scale);
		double dlat = 1.0 / (camera.Zoom * scale);
		double lon0 = camera.Lon + ((0.0 - offx) / scale - ANCHOR_X) / camera.Zoom_X();
		double lat0 = camera.Lat - ((0.0 - offy) / scale - ANCHOR_Y) / camera.Zoom;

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

		if (HaveVec) {
			Build_Vector_Frame(camera, width, height, scale, offx, offy);
			job.Edges = &FrameEdges;
			job.Segs = &FrameSegs;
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

	memcpy(canvas.Get_Pixels(), EarthFrame.data(), count * sizeof(uint32_t));
}


void EarthViewClass::Draw_Graticule(ShellCanvasClass & canvas, CameraType const & camera)
{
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
		double t = std::min(1.0, fraction * index / (double)steps);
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
			canvas.Polyline(points.data(), (int)count, thick, chosen ? SHELL_WHITE : SHELL_GREEN, alpha, true);
			if (chosen) canvas.Polyline(points.data(), (int)count, 3.0f, SHELL_GREEN, (int)(255 * appear), true);
		} else {
			unsigned rgb = ring.Layer == 'G' ? SHELL_AMBER : SHELL_RED;
			canvas.Polyline(points.data(), (int)count, 2.0f, rgb, (int)(150 * appear), true);
		}
	}
}


void MapSelectScreenClass::Draw_Markers(ShellCanvasClass & canvas, CameraType const & camera, DWORD elapsed)
{
	unsigned accent = Dress.Accent;
	DWORD now = GetTickCount();
	float pulse = 0.5f + 0.5f * (float)sin((now % 1600) / 1600.0 * 2.0 * PI);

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
		canvas.Ellipse_Outline(x, y, r, r, chosen ? 5.0f : 3.0f, ink, alpha);
		float tick = r + 18.0f;
		canvas.Line(x - tick, y, x - r + 6.0f, y, 3.0f, ink, alpha);
		canvas.Line(x + r - 6.0f, y, x + tick, y, 3.0f, ink, alpha);
		canvas.Line(x, y - tick, x, y - r + 6.0f, 3.0f, ink, alpha);
		canvas.Line(x, y + r - 6.0f, x, y + tick, 3.0f, ink, alpha);
		canvas.Ellipse(x, y, chosen ? 9.0f : 7.0f, chosen ? 9.0f : 7.0f, ink, alpha);
		Hit(x - 60.0f, y - 60.0f, 120.0f, 120.0f, HIT_MARKER, index);

		// The choice's tag: its number always, its name when it is the one chosen.
		char number[8];
		snprintf(number, sizeof(number), "%d", index + 1);
		std::string tag = std::string(number) + "  " + choice.Code;
		if (chosen && Landed) {
			std::string name = Shell_Upper(choice.Where.Name.c_str());
			float const min_bx = SHELL_MARGIN + 16.0f;
			float const max_right = LIST_X - 30.0f;
			float const max_w = std::max(160.0f, max_right - min_bx);
			float w = std::max(canvas.Measure(name.c_str(), SHELL_FONT_DISPLAY, 30.0f, 0.06f), canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f)) + 56.0f;
			w = std::min(w, max_w);
			float bx = x + 70.0f;
			if (bx + w > max_right) bx = x - 70.0f - w;
			bx = std::clamp(bx, min_bx, max_right - w);
			float by = std::clamp(y - 56.0f, MAP_TOP + 12.0f, MAP_BOTTOM - 124.0f);
			canvas.Fill(bx, by, w, 112.0f, SHELL_BLACK, 225);
			canvas.Fill(bx, by, 8.0f, 112.0f, accent);
			canvas.Text(bx + 28.0f, by + 14.0f, tag.c_str(), SHELL_FONT_MONO, 20.0f, accent, SHELL_ALIGN_LEFT, 0.14f);
			canvas.Text(bx + 28.0f, by + 50.0f, name.c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
		} else {
			float w = canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f) + 28.0f;
			float bx = x + 46.0f;
			if (bx + w > LIST_X - 30.0f) bx = x - 46.0f - w;
			bx = std::clamp(bx, SHELL_MARGIN + 16.0f, LIST_X - 30.0f - w);
			float by = std::clamp(y - 22.0f, MAP_TOP + 12.0f, MAP_BOTTOM - 56.0f);
			canvas.Fill(bx, by, w, 44.0f, SHELL_BLACK, (int)(190 * appear));
			canvas.Text(bx + 14.0f, by + 12.0f, tag.c_str(), SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.14f, alpha);
		}
	}
}


/// <summary>
/// The briefing line of the region in focus, typed out in green as EVA or CABAL reads it,
/// in the panel along the bottom of the map.
/// </summary>
void MapSelectScreenClass::Draw_Brief(ShellCanvasClass & canvas, DWORD now)
{
	if (!Landed || Focus < 0 || Focus >= (int)Choices.size()) return;
	ChoiceType const & choice = Choices[Focus];
	if (choice.Brief.empty()) return;

	float x = SHELL_MARGIN;
	float w = LIST_X - 24.0f - SHELL_MARGIN;
	std::string const & text = choice.Brief;
	float size = 30.0f;
	float lineh = 42.0f;
	float tw = w - 80.0f;
	std::vector<std::string> lines = Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, size, tw);
	if (lines.size() > 3) {
		size = 25.0f;
		lineh = 34.0f;
		lines = Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, size, tw);
	}
	float h = std::max(236.0f, 88.0f + 16.0f + (float)lines.size() * lineh);
	float y = MAP_BOTTOM - 24.0f - h;
	canvas.Fill(x, y, w, h, SHELL_BLACK, 225);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);
	canvas.Fill(x, y, 10.0f, h, Dress.Accent);

	char const * voice = Dress.Voice;
	float tagw = canvas.Measure(voice, SHELL_FONT_MONO, 22.0f, 0.16f) + 40.0f;
	canvas.Fill(x + 34.0f, y + 22.0f, tagw, 44.0f, Dress.Accent);
	canvas.Text(x + 54.0f, y + 32.0f, voice, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.16f);
	std::string head = std::string(Dress.Side) + " " + choice.Code + "  " SHELL_DOT "  " + Shell_Upper(choice.Where.Name.c_str());
	canvas.Text(x + 34.0f + tagw + 24.0f, y + 32.0f, Fit(canvas, head.c_str(), SHELL_FONT_MONO, 22.0f, w - tagw - 100.0f, 0.14f).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.14f);

	// Typed at about forty characters a second, whole UTF-8 characters at a time.
	size_t shown = (size_t)((now - FocusSince) / 25);
	if (shown > text.size()) shown = text.size();
	while (shown < text.size() && ((unsigned char)text[shown] & 0xC0) == 0x80) shown++;
	bool typing = shown < text.size();
	std::string typed = text.substr(0, shown);

	// Lay the whole text out first, so lines do not jump as it types, then show what has been
	// typed of it.
	size_t used = 0;
	float ty = y + 88.0f;
	int fit = (int)((y + h - 16.0f - ty) / lineh);
	for (int index = 0; index < (int)lines.size() && index < fit; index++) {
		std::string const & line = lines[index];
		size_t at = typed.size() > used ? typed.size() - used : 0;
		std::string part = line.substr(0, std::min(at, line.size()));
		float pw = canvas.Text(x + 40.0f, ty + index * lineh, part.c_str(), SHELL_FONT_BODY, size, SHELL_GREEN);
		bool cursor_here = typing ? (at <= line.size()) : (index + 1 == std::min((int)lines.size(), fit));
		if (cursor_here && ((now / 400) % 2 == 0 || typing)) {
			canvas.Fill(x + 44.0f + pw, ty + index * lineh + 4.0f, size * 0.55f, size, SHELL_GREEN, 200);
		}
		if (typing && at <= line.size()) break;
		used += line.size();
		while (used < text.size() && text[used] == ' ') used++;
	}
}


void MapSelectScreenClass::Draw_List(ShellCanvasClass & canvas, DWORD elapsed)
{
	unsigned accent = Dress.Accent;
	float top = SHELL_BODY_Y;
	float bottom = MAP_BOTTOM;

	// The operations on offer.
	int count = (int)Choices.size();
	float rowh = std::min(270.0f, (bottom - top - 520.0f) / std::max(count, 1));
	float listh = 70.0f + rowh * count + 24.0f;
	Panel(canvas, LIST_X, top, LIST_W, listh);
	float y = Panel_Head(canvas, LIST_X, top, LIST_W, Dress.ListCode, Dress.List, accent) + 12.0f;
	DWORD plot = HoldTime + FlightTime;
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

		char number[8];
		snprintf(number, sizeof(number), "%02d", index + 1);
		float tx = rx + 36.0f;
		float tw = rw - 64.0f;
		canvas.Text(tx, y + 18.0f, number, SHELL_FONT_MONO, 22.0f, chosen ? accent : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string code = std::string(Dress.Side) + " " + choice.Code;
		canvas.Text(tx + 70.0f, y + 18.0f, code.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string where = (choice.Where.Approx ? "~ " : "") + Shell_Upper(choice.Where.Place.c_str());
		if (!shown) where = Dress.Plotting;
		canvas.Text(tx + tw, y + 18.0f, Fit(canvas, where.c_str(), SHELL_FONT_MONO, 20.0f, tw - 300.0f, 0.12f).c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		Marquee(canvas, tx, y + 58.0f, tw, Shell_Upper(choice.Where.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 34.0f, chosen ? SHELL_WHITE : SHELL_SOFT, 0.06f);

		float liney = y + 112.0f;
		int fit = std::max(0, (int)((y + rh - 16.0f - liney) / 36.0f));
		std::vector<std::string> lines = Shell_Wrap(canvas, choice.Where.Line.c_str(), SHELL_FONT_BODY, 25.0f, tw);
		for (int line = 0; line < (int)lines.size() && line < fit; line++) {
			std::string text = lines[line];
			if (line + 1 == fit && (int)lines.size() > fit) {
				text = Fit(canvas, (text + SHELL_ELLIPSIS " ").c_str(), SHELL_FONT_BODY, 25.0f, tw - 40.0f) ;
				if (text.find(SHELL_ELLIPSIS) == std::string::npos) text += SHELL_ELLIPSIS;
			}
			canvas.Text(tx, liney + line * 36.0f, text.c_str(), SHELL_FONT_BODY, 25.0f, chosen ? SHELL_SOFT : SHELL_MUTED);
		}
		y += rowh;
	}

	// The campaign so far, newest first.
	float ly = top + listh + 24.0f;
	float lh = bottom - ly;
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
		canvas.Text(rx + 120.0f, ry, Fit(canvas, Shell_Upper(place.Name.c_str()).c_str(), SHELL_FONT_DISPLAY, 24.0f, namew, 0.06f).c_str(), SHELL_FONT_DISPLAY, 24.0f, index == 0 ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
		std::string where = (place.Approx ? "~ " : "") + Shell_Upper(place.Place.c_str());
		canvas.Text(LIST_X + LIST_W - 36.0f, ry + 6.0f, Fit(canvas, where.c_str(), SHELL_FONT_MONO, 18.0f, 290.0f, 0.1f).c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		ry += 56.0f;
	}
}


void MapSelectScreenClass::Render(ShellCanvasClass & canvas)
{
	DWORD elapsed = GetTickCount() - Start;
	CameraType camera = Camera_At(elapsed);
	unsigned accent = Dress.Accent;

	Draw_Earth(canvas, camera, Sweep_Radius(elapsed));
	Draw_Graticule(canvas, camera);
	canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
	Draw_Borders(canvas, camera, elapsed);
	Draw_Markers(canvas, camera, elapsed);
	canvas.Clear_Clip();
	Draw_Brief(canvas, GetTickCount());

	// The header and footer bands sit over the map, darkened so they read.
	canvas.Fill(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, MAP_TOP, SHELL_BLACK, 215);
	canvas.Fill(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, 2.0f, SHELL_RULE);
	canvas.Fill(0.0f, MAP_BOTTOM, (float)SHELL_DESIGN_WIDTH, SHELL_DESIGN_HEIGHT - MAP_BOTTOM, SHELL_BLACK, 215);
	canvas.Fill(0.0f, MAP_BOTTOM, (float)SHELL_DESIGN_WIDTH, 2.0f, SHELL_RULE);

	char done[16];
	snprintf(done, sizeof(done), "%d", (int)Trail.size());
	char next[16];
	snprintf(next, sizeof(next), "%d", (int)Choices.size());
	std::vector<ShellTileType> tiles = {
		{"SIDE", Dress.Side, accent, SHELL_BLACK},
		{"COMPLETED", done, SHELL_WHITE, SHELL_BLACK},
		{"CHOICES", next, SHELL_WHITE, SHELL_BLACK},
		{"POSITION", Format_Position(camera.Lat, camera.Lon), Landed ? SHELL_GREEN : accent, SHELL_BLACK, Landed ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY},
	};
	char code[96];
	snprintf(code, sizeof(code), "%s " SHELL_DOT " OPERATION %02d " SHELL_DOT " %s", Dress.Side, std::max(Scen != nullptr ? Scen->Scenario + 1 : 1, 1), Dress.Source);
	Header(canvas, Dress.Title, code, tiles);

	Draw_List(canvas, elapsed);

	// The status line, then replay and the go-ahead.
	float bw = SHELL_CONTENT_W - 760.0f - 24.0f - 324.0f;
	Panel(canvas, SHELL_MARGIN, SHELL_FOOT_Y, bw, SHELL_FOOT_H);
	std::string status;
	if (!Landed) {
		status = std::string(Dress.Plotting) + "  " SHELL_DOT "  ENTER TO SKIP";
		Icon(canvas, SHELL_ICON_BUSY, SHELL_MARGIN + 50.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 15.0f, accent);
	} else {
		status = std::string(Dress.Ready) + "  " SHELL_DOT "  " SHELL_LCHEVRON " " SHELL_RCHEVRON " OR 1" SHELL_EN_DASH "9 TO CHOOSE  " SHELL_DOT "  ENTER TO CONFIRM  " SHELL_DOT "  ESC FOR THE MAIN MENU";
		Icon(canvas, SHELL_ICON_ONLINE, SHELL_MARGIN + 50.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 15.0f, SHELL_GREEN);
	}
	Marquee(canvas, SHELL_MARGIN + 86.0f, SHELL_FOOT_Y + 40.0f, bw - 560.0f, status.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, 0.14f);
	if (!Choices.empty()) {
		PlaceType const & target = Choices[Selected].Where;
		std::string fix = std::string("TGT ") + (target.Approx ? "~" : "") + Format_Position(target.Lat, target.Lon);
		canvas.Text(SHELL_MARGIN + bw - 32.0f, SHELL_FOOT_Y + 38.0f, fix.c_str(), SHELL_FONT_MONO, 24.0f, Landed ? accent : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	}
	float bx = SHELL_MARGIN + bw + 24.0f;
	Button(canvas, bx, SHELL_FOOT_Y, 300.0f, SHELL_FOOT_H, "MAIN MENU", HIT_MENU, 0, false, true);
	bx += 324.0f;
	Button(canvas, bx, SHELL_FOOT_Y, 300.0f, SHELL_FOOT_H, "REPLAY", HIT_REPLAY, 0, false, Landed);
	Button(canvas, bx + 324.0f, SHELL_FOOT_Y, 436.0f, SHELL_FOOT_H, Landed ? Dress.Confirm : "SKIP", HIT_CONFIRM, 0, true, !Choices.empty());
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
		if (stage->Get_Scenario_Name() != nullptr && _stricmp(Strip_Extension(stage->Get_Scenario_Name()).c_str(), wanted.c_str()) == 0) {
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

	MapChoice choices;
	if (!choices.Initialize(nod ? "Nod" : "GDI")) {
		choices.Deinit();
		return(before);
	}

	std::string const wanted = Strip_Extension(scenario_name);
	for (int index = 0; index < 1000 && before.empty(); index++) {
		MapStage * stage = choices.Find_Stage_By_ID((unsigned short)index);
		if (stage == nullptr) break;
		if (stage->Get_Scenario_Name() == nullptr || stage->Get_Scenario_Name()[0] == '\0') continue;
		if (_stricmp(Strip_Extension(stage->Get_Scenario_Name()).c_str(), wanted.c_str()) == 0) continue;

		for (int pick = 0; pick < stage->Get_Selection_Count(); pick++) {
			MapSelection * selection = stage->Get_Selection(pick);
			if (selection == nullptr || selection->Get_Stage_Label() == nullptr) continue;
			MapStage * next = choices.Find_Stage_By_Name(selection->Get_Stage_Label());
			if (next != nullptr && next->Get_Scenario_Name() != nullptr && _stricmp(Strip_Extension(next->Get_Scenario_Name()).c_str(), wanted.c_str()) == 0) {
				before = stage->Get_Scenario_Name();
				break;
			}
		}
	}

	choices.Deinit();
	return(before);
}


// The World Domination Tour map. One Earth shows both continents: the territory fill, outlines,
// reticles, list and typography are the campaign mission selection's, and the contested
// territories take the place of its missions on offer.
namespace {

int const WDT_REGIONS = WDT_TOUR_SLOTS;

struct WdtGeoType
{
	std::vector<std::vector<float>> Rings;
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
		int part = _stricmp(continent, "Europe") == 0 ? 1 : (_stricmp(continent, "NorthAmerica") == 0 ? 0 : -1);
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
			if (points.size() >= 6 && (points.size() & 1) == 0) region.Rings.push_back(std::move(points));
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
		WdtScreenClass(void);
		~WdtScreenClass(void);
		void Generation_Frame(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual bool Header_Nod(void) const override {return(Tour.Side == 3);}
		virtual void Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const override;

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
			HIT_CHANGE_SIDE,
		};

		bool Choosing(void) const {return(Tour.Side == 0 || !Tour.SideConfirmed);}
		void Reload(void);
		void Select(int index);
		int Deploy(void);
		void Choose_Side(int side);
		int Region_At(float x, float y) const;
		CameraType Frame_All(void) const;
		CameraType Frame_Selection(void) const;
		void Region_Centre(int region, double & lat, double & lon) const;
		void Fly_To(CameraType const & target);
		void Go_Overview(void);
		unsigned Accent(void) const {return(Tour.Side == 3 ? SHELL_RED : (Tour.Side == 2 ? SHELL_AMBER : SHELL_WHITE));}
		char const * Continent(int region) const {return(region < WDT_TOUR_SLICE ? "NORTH AMERICA" : "EUROPE");}
		std::string Code(int region) const;
		void Build_Territory(void);
		void Draw_Borders(ShellCanvasClass & canvas);
		void Draw_Markers(ShellCanvasClass & canvas);
		void Draw_Plate(ShellCanvasClass & canvas);
		float Draw_List(ShellCanvasClass & canvas, float x, float y, float w, float maxh);
		void Draw_Sides(ShellCanvasClass & canvas, float x, float y, float w);
		void Draw_Inspector(ShellCanvasClass & canvas, float x, float y, float w, float h);
		float Draw_Pills(ShellCanvasClass & canvas, float x, float y, float w, std::vector<std::pair<std::string, bool>> const & pills);
		void Draw_Footer(ShellCanvasClass & canvas);
		void Draw_Generating(ShellCanvasClass & canvas);
		int Next_Preview(void) const;
		int Previews_Left(void) const;
		void Render_Preview(int region);
		void Load_Preview(int region);
		void Draw_Preview(ShellCanvasClass & canvas, int region, float x, float y, float w, float h);
		void Queue_Launch_Voices(void);
		void Launch_Voice_AI(DWORD now);

		WDTTourType Tour;
		WdtGeoType Geo[WDT_TOUR_SLOTS];
		bool HaveMap;
		CameraType View;
		CameraType Home;					// The framing of both continents.
		CameraType FlyFrom;
		CameraType FlyTo;
		DWORD FlyStart;
		bool Flying;
		bool Overview;						// True while the camera rests on the whole-tour framing.
		std::vector<int> Front;				// The contested territories, in tour order.
		int Counts[3];						// Contested, GDI and Nod over all 60.
		int PartCounts[2][3];
		int Selected;						// Index into Front, or -1.
		int Scroll;
		int HoverRegion;
		int RowsShown;
		std::vector<std::vector<float>> Shapes[WDT_TOUR_SLOTS];
		bool Deploying;
		bool ConfirmReset;
		bool ConfirmSide;
		std::string Status;
		DWORD LastFrame;
		DWORD GenLastFrame;

		// Battlefield previews: one cached picture per territory with a fixed seed, made while the screen is open.
		char PreviewPaths[WDT_TOUR_SLOTS][WDT_PREVIEW_PATH_SIZE];	// Empty when the territory has no set battlefield.
		bool PreviewReady[WDT_TOUR_SLOTS];
		int PreviewBusy;					// The territory being generated, or -1.
		bool PreviewStopped;
		DWORD PreviewNext;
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
};


WdtScreenClass * GeneratingTour = nullptr;

bool Wdt_Call_Back(void)
{
	if (GeneratingTour != nullptr) {
		GeneratingTour->Generation_Frame();
	}
	return(MapGen_Call_Back());
}


WdtScreenClass::WdtScreenClass(void) :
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
	ConfirmSide(false),
	Status(),
	LastFrame(0),
	GenLastFrame(0),
	PreviewBusy(-1),
	PreviewStopped(false),
	PreviewNext(GetTickCount() + 600),
	PreviewShown(-1),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0),
	LaunchVoices(),
	LaunchQueued(false),
	LaunchHandle(INVALID_SAMPLE_HANDLE),
	LaunchNext(GetTickCount() + 700)
{
	memset(Counts, 0, sizeof(Counts));
	memset(PartCounts, 0, sizeof(PartCounts));
	memset(PreviewStarts, 0, sizeof(PreviewStarts));
	WDT_Tour_Preview_Paths(PreviewPaths);
	for (int region = 0; region < WDT_REGIONS; region++) {
		PreviewReady[region] = PreviewPaths[region][0] != '\0' && GetFileAttributesA(PreviewPaths[region]) != INVALID_FILE_ATTRIBUTES;
	}
	HaveMap = Load_Wdt_Geo(Geo) > 0;
	if (HaveMap) {
		Home = Frame_All();
		View = Home;
		Load_Earth_Maps();
		HaveMap = HaveEarth;
	}
	Reload();
	Queue_Launch_Voices();
}


WdtScreenClass::~WdtScreenClass(void)
{
	if (LaunchHandle != INVALID_SAMPLE_HANDLE) {
		Audio.Stop_Sample(LaunchHandle);
	}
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

	// The thresholds count one continent of 30 territories; the unified tour holds 60.
	int const owned = Counts[side == 3 ? 2 : 1];
	int const win = 2 * ini.Get_Int(section, "WinningThreshold", 17);
	int const lose = 2 * ini.Get_Int(section, "LosingThreshold", 9);
	int const mega_win = 2 * ini.Get_Int(section, "MegaWinningThreshold", 22);
	int const mega_lose = 2 * ini.Get_Int(section, "MegaLosingThreshold", 4);
	std::string status = "StatusDraw";
	bool mega = false;
	if (owned <= lose) {
		status = "StatusLose";
		mega = owned <= mega_lose;
	} else if (owned >= win) {
		status = "StatusWin";
		mega = owned >= mega_win;
	}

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


// Plays the queued launch lines one after another while the screen is open.
void WdtScreenClass::Launch_Voice_AI(DWORD now)
{
	Announce_Duck_Briefing(LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle));
	if (LaunchVoices.empty() || (int)(now - LaunchNext) < 0) return;
	if (LaunchHandle != INVALID_SAMPLE_HANDLE && Audio.Sample_Status(LaunchHandle)) return;
	void const * data = MFCD::Retrieve(LaunchVoices.front().c_str());
	if (data == nullptr) {
		// An archive that is not cached in memory is read through the file system instead.
		CCFileClass file(LaunchVoices.front().c_str());
		int size = file.Is_Available() ? file.Size() : 0;
		if (size > 0) {
			LaunchData.resize(size);
			if (file.Read(LaunchData.data(), size) == size) data = LaunchData.data();
		}
	}
	if (data == nullptr) {
		DebugString("WDT: launch voice %s not found\n", LaunchVoices.front().c_str());
	}
	LaunchVoices.erase(LaunchVoices.begin());
	LaunchHandle = data != nullptr ? Audio.Play_Sample(data, 255, (int)(255.0f * std::clamp(Options.VoiceVolume, 0.0f, 1.0f))) : INVALID_SAMPLE_HANDLE;
	if (LaunchHandle != INVALID_SAMPLE_HANDLE) Audio.Mark_Announcement(LaunchHandle);
	LaunchNext = now + 400;
}


void WdtScreenClass::Reload(void)
{
	WDT_Tour_Read(Tour);
	Front.clear();
	memset(Counts, 0, sizeof(Counts));
	memset(PartCounts, 0, sizeof(PartCounts));
	for (int region = 0; region < WDT_REGIONS; region++) {
		int owner = std::clamp(Tour.Territory[region].Owner, 0, 2);
		Counts[owner]++;
		PartCounts[region / WDT_TOUR_SLICE][owner]++;
		if (owner == 0) Front.push_back(region);
	}
	Selected = Front.empty() ? -1 : std::clamp(Selected, 0, (int)Front.size() - 1);
	Territory = TerritoryType();
	EarthSelected = -2;
	if (HaveMap) Build_Territory();
	Dirty = true;
}


std::string WdtScreenClass::Code(int region) const
{
	char text[16];
	snprintf(text, sizeof(text), "%s %02d", region < WDT_TOUR_SLICE ? "NA" : "EU", region % WDT_TOUR_SLICE);
	return(text);
}


// Frames every territory of both continents, so the North Atlantic sits in the middle.
CameraType WdtScreenClass::Frame_All(void) const
{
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
	camera.Lat = (latmin + latmax) / 2.0;
	camera.Lon = (lonmin + lonmax) / 2.0;
	double cosine = std::max(cos(camera.Lat * DEG), 0.25);
	double dx = std::max((lonmax - lonmin) / 2.0 * cosine, 0.01);
	double dy = std::max((latmax - latmin) / 2.0, 0.01);
	camera.Zoom = std::clamp(std::min(FRAME_HALF_W / dx, FRAME_HALF_H / dy), ZOOM_MIN, ZOOM_MAX);

	// Clamp_Camera keeps the poles off the whole screen, which pulls a view this wide south of the
	// territories. Only the band between the header and the footer shows the map, so the poles
	// are kept off that band instead.
	double top = 86.0 - (ANCHOR_Y - MAP_TOP) / camera.Zoom;
	double bottom = -86.0 + (MAP_BOTTOM - ANCHOR_Y) / camera.Zoom;
	if (top >= bottom) camera.Lat = std::clamp(camera.Lat, bottom, top);
	return(camera);
}


void WdtScreenClass::Region_Centre(int region, double & lat, double & lon) const
{
	if (Geo[region].Placed) {
		lat = Geo[region].Lat;
		lon = Geo[region].Lon;
		return;
	}
	double latmin = 90.0, latmax = -90.0, lonmin = 180.0, lonmax = -180.0;
	for (std::vector<float> const & ring : Geo[region].Rings) {
		for (size_t i = 0; i + 1 < ring.size(); i += 2) {
			latmin = std::min(latmin, (double)ring[i]);
			latmax = std::max(latmax, (double)ring[i]);
			lonmin = std::min(lonmin, (double)ring[i + 1]);
			lonmax = std::max(lonmax, (double)ring[i + 1]);
		}
	}
	lat = latmax < latmin ? Home.Lat : (latmin + latmax) / 2.0;
	lon = latmax < latmin ? Home.Lon : (lonmin + lonmax) / 2.0;
}


// A gentle zoom centred between the selected territory and the middle of its continent. The zoom
// is eased back until a contested territory of the other continent is still on the map.
CameraType WdtScreenClass::Frame_Selection(void) const
{
	if (Selected < 0) return(Home);
	int region = Front[Selected];
	int first = region / WDT_TOUR_SLICE * WDT_TOUR_SLICE;
	double latmin = 90.0, latmax = -90.0, lonmin = 180.0, lonmax = -180.0;
	for (int other = first; other < first + WDT_TOUR_SLICE && other < WDT_REGIONS; other++) {
		for (std::vector<float> const & ring : Geo[other].Rings) {
			for (size_t i = 0; i + 1 < ring.size(); i += 2) {
				latmin = std::min(latmin, (double)ring[i]);
				latmax = std::max(latmax, (double)ring[i]);
				lonmin = std::min(lonmin, (double)ring[i + 1]);
				lonmax = std::max(lonmax, (double)ring[i + 1]);
			}
		}
	}
	double lat, lon;
	Region_Centre(region, lat, lon);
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
		double top = 86.0 - (ANCHOR_Y - MAP_TOP) / camera.Zoom;
		double bottom = -86.0 + (MAP_BOTTOM - ANCHOR_Y) / camera.Zoom;
		if (top >= bottom) camera.Lat = std::clamp(camera.Lat, bottom, top);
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
	Overview = true;
	Fly_To(Home);
	Dirty = true;
}


// Lays the whole tour onto one raster: GDI ground 1, Nod ground 2, and each contested territory its own code from 3.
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
	Size_Grid(Territory.New, &stage);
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
	for (int region : Front) Rasterize(Territory.New, own[region], (uint8_t)(3 + region));
	Territory.Any = true;
}


void WdtScreenClass::Earth_Focus(int & chosen, int & hovered, double & origin_lat, double & origin_lon) const
{
	chosen = Selected >= 0 ? 3 + Front[Selected] : -1;
	hovered = HoverRegion >= 0 && Tour.Territory[HoverRegion].Owner == 0 ? 3 + HoverRegion : -1;
	origin_lat = 0.0;
	origin_lon = 0.0;
}


void WdtScreenClass::Select(int index)
{
	if (Front.empty()) return;
	index = (index % (int)Front.size() + (int)Front.size()) % (int)Front.size();
	if (index == Selected && !Overview) return;
	Selected = index;
	if (HaveMap) {
		Overview = false;
		Fly_To(Frame_Selection());
	}
	if (RowsShown > 0) {
		if (Selected < Scroll) Scroll = Selected;
		if (Selected >= Scroll + RowsShown) Scroll = Selected - RowsShown + 1;
	}
	Dirty = true;
}


int WdtScreenClass::Region_At(float x, float y) const
{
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


// The territory being looked at comes first, then the contested ones, then the rest of the tour.
int WdtScreenClass::Next_Preview(void) const
{
	auto missing = [this](int region) {return(region >= 0 && PreviewPaths[region][0] != '\0' && !PreviewReady[region]);};
	int shown = HoverRegion >= 0 ? HoverRegion : (Selected >= 0 ? Front[Selected] : -1);
	if (missing(shown)) return(shown);
	for (int region : Front) {
		if (missing(region)) return(region);
	}
	for (int region = 0; region < WDT_REGIONS; region++) {
		if (missing(region)) return(region);
	}
	return(-1);
}


int WdtScreenClass::Previews_Left(void) const
{
	int left = 0;
	for (int region = 0; region < WDT_REGIONS; region++) {
		if (PreviewPaths[region][0] != '\0' && !PreviewReady[region]) left++;
	}
	return(left);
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
		canvas.Ellipse_Outline(cx, cy - r, r, r, 3.0f, SHELL_RULE2);
		canvas.Arc(cx, cy - r, r, r, std::fmod(t * 240.0f, 360.0f), 90.0f, 6.0f, SHELL_GREEN);
		canvas.Text(cx, cy + 16.0f, "GENERATING PREVIEW", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.14f);
		float barw = imagew * 0.6f;
		float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
		canvas.Fill(cx - barw / 2.0f, cy + 56.0f, barw, 6.0f, SHELL_RULE);
		canvas.Fill(cx - barw / 2.0f, cy + 56.0f, barw * fraction, 6.0f, SHELL_GREEN);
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


void WdtScreenClass::Choose_Side(int side)
{
	// The side of a record that is already on a tour only changes with a new tour.
	if (Tour.Side != 0 && side != Tour.Side) {
		if (!ConfirmSide) {
			ConfirmSide = true;
			return;
		}
		WDT_Tour_Restart();
	}
	ConfirmSide = false;
	WDT_Tour_Set_Side(side);
	Reload();
	Queue_Launch_Voices();
}


bool WdtScreenClass::Tick(DWORD now)
{
	Theme.Play_Screen_Song(Theme.From_Name(ThemePlan::Screen_Score(Choosing() ? ThemePlan::SCREEN_TOUR_SIDE : ThemePlan::SCREEN_TOUR_MAP, true)));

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
	}
	Discord_Presence("World Domination Tour", "On the strategic map");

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

	// One territory at a time, between frames, so input is read between two maps. The side picker shows no preview, so none is made under it.
	if (!PreviewStopped && !Deploying && !Flying && !Choosing() && PreviewBusy < 0 && (int)(now - PreviewNext) >= 0) {
		int next = Next_Preview();
		if (next >= 0) {
			Render_Preview(next);
			changed = true;
		}
	}

	if (changed || now - LastFrame >= 50) {
		LastFrame = now;
		return(true);
	}
	return(false);
}


void WdtScreenClass::Wheel(int id, int, int steps)
{
	if (id != HIT_ROW) return;
	int most = std::max(0, (int)Front.size() - RowsShown);
	Scroll = std::clamp(Scroll - steps, 0, most);
}


int WdtScreenClass::Click(int id, int arg, int direction)
{
	if (Deploying) return(-1);
	if (id != HIT_NEW_TOUR) ConfirmReset = false;
	if (id != HIT_CHANGE_SIDE && id != HIT_GDI && id != HIT_NOD) ConfirmSide = false;
	Status.clear();

	// A click on the map lands in a territory rather than on a widget.
	if (id == -1 && HaveMap && MouseX < LIST_X && MouseY > MAP_TOP && MouseY < MAP_BOTTOM) {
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

		case HIT_GDI:
			Choose_Side(2);
			return(-1);

		case HIT_NOD:
			Choose_Side(3);
			return(-1);

		case HIT_DIFFICULTY:
			WDT_Tour_Set_Difficulty((Tour.Difficulty + (direction < 0 ? 2 : 1)) % 3);
			Reload();
			return(-1);

		case HIT_NEW_TOUR:
			if (!ConfirmReset && !Front.empty()) {
				ConfirmReset = true;
				return(-1);
			}
			ConfirmReset = false;
			WDT_Tour_Restart();
			Reload();
			Go_Overview();
			return(-1);

		case HIT_CHANGE_SIDE:
			if (Choosing()) return(-1);
			if (!ConfirmSide) {
				ConfirmSide = true;
				return(-1);
			}
			ConfirmSide = false;
			WDT_Tour_Restart();
			Reload();
			Go_Overview();
			return(-1);
	}
	return(-1);
}


int WdtScreenClass::Key(int code, int)
{
	if (Deploying) return(-1);
	switch (code) {
		case VK_ESCAPE:
			if (ConfirmReset || ConfirmSide) {
				ConfirmReset = false;
				ConfirmSide = false;
				return(-1);
			}
			if (!PreviewStopped && Previews_Left() > 0) {
				PreviewStopped = true;
				Status = "PREVIEWS STOPPED FOR THIS VISIT  " SHELL_DOT "  ESC AGAIN FOR THE MAIN MENU";
				return(-1);
			}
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
			if (Choosing()) {
				if (Tour.Side != 0) Choose_Side(Tour.Side);
				return(-1);
			}
			return(Deploy());

		case 'G':
			if (Choosing()) Choose_Side(2);
			return(-1);

		case 'N':
			if (Choosing()) Choose_Side(3);
			return(-1);

		case 'C':
			if (!Choosing()) return(Click(HIT_CHANGE_SIDE, 0, 1));
			return(-1);

		case 'D':
			WDT_Tour_Set_Difficulty((Tour.Difficulty + 1) % 3);
			Reload();
			return(-1);

		case 'O':
		case VK_HOME:
			if (HaveMap) Go_Overview();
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
void WdtScreenClass::Draw_Borders(ShellCanvasClass & canvas)
{
	float pulse = 0.5f + 0.5f * (float)sin((GetTickCount() % 1600) / 1600.0 * 2.0 * PI);
	float wrap = (float)(180.0 * View.Zoom_X());
	int chosen_region = Selected >= 0 ? Front[Selected] : -1;
	std::vector<float> points;
	for (int region = 0; region < WDT_REGIONS; region++) {
		Shapes[region].clear();
		for (std::vector<float> const & ring : Geo[region].Rings) {
			points.clear();
			size_t count = ring.size() / 2;
			float firstx = 0.0f;
			for (size_t i = 0; i < count; i++) {
				float x = 0.0f;
				float y = 0.0f;
				Project(View, ring[i * 2], ring[i * 2 + 1], x, y);
				if (i == 0) firstx = x;
				if (fabs(x - firstx) > wrap) x += x > firstx ? -2.0f * wrap : 2.0f * wrap;
				points.push_back(x);
				points.push_back(y);
			}
			Shapes[region].push_back(points);

			int owner = Tour.Territory[region].Owner;
			if (owner == 0) {
				bool chosen = region == chosen_region;
				bool hover = region == HoverRegion;
				float thick = chosen ? 6.0f : (hover ? 5.0f : 4.0f);
				int alpha = (int)(chosen ? 170 + 85 * pulse : (hover ? 240 : 190));
				canvas.Polyline(points.data(), (int)count, thick, chosen ? SHELL_WHITE : SHELL_GREEN, alpha, true);
				if (chosen) canvas.Polyline(points.data(), (int)count, 3.0f, SHELL_GREEN, 255, true);
			} else {
				canvas.Polyline(points.data(), (int)count, region == HoverRegion ? 4.0f : 2.0f, owner == 1 ? SHELL_AMBER : SHELL_RED, region == HoverRegion ? 230 : 150, true);
			}
		}
	}
}


void WdtScreenClass::Draw_Markers(ShellCanvasClass & canvas)
{
	unsigned accent = Accent();
	float pulse = 0.5f + 0.5f * (float)sin((GetTickCount() % 1600) / 1600.0 * 2.0 * PI);

	// The chosen marker and its name plate come last so that no other marker draws over them.
	struct SpotType {int Index; float X; float Y;};
	std::vector<SpotType> spots;
	for (int index = 0; index < (int)Front.size(); index++) {
		int region = Front[index];
		if (!Geo[region].Placed) continue;
		float x = 0.0f;
		float y = 0.0f;
		if (!Project(View, Geo[region].Lat, Geo[region].Lon, x, y)) continue;
		spots.push_back({index, x, y});
	}
	std::stable_partition(spots.begin(), spots.end(), [this](SpotType const & spot) {return(spot.Index != Selected);});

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

		char number[8];
		snprintf(number, sizeof(number), "%d", index + 1);
		std::string tag = std::string(number) + "  " + Code(region);
		if (chosen) {
			std::string name = Shell_Upper(Tour.Territory[region].Name);
			float w = std::max(canvas.Measure(name.c_str(), SHELL_FONT_DISPLAY, 30.0f, 0.06f), canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f)) + 56.0f;
			float by = y - 56.0f;

			// Right of the marker, else left, else above or below: the first place that keeps clear
			// of the other markers and their tags, or the first that fits on the map.
			float const places[4][2] = {{x + 70.0f, by}, {x - 70.0f - w, by}, {x - w * 0.5f, y - 90.0f - 112.0f}, {x - w * 0.5f, y + 90.0f}};
			int fit = -1;
			for (int place = 0; place < 4; place++) {
				float px = places[place][0];
				float py = places[place][1];
				if (px < SHELL_MARGIN || px + w > LIST_X - 30.0f || py < MAP_TOP + 8.0f || py + 112.0f > MAP_BOTTOM - 8.0f) continue;
				if (fit < 0) fit = place;
				bool clear = true;
				for (SpotType const & other : spots) {
					if (other.Index == index) continue;
					float ox = other.X - 60.0f;
					float oy = other.Y - 60.0f;
					float ow = 120.0f + 46.0f + 160.0f;
					if (px < ox + ow && px + w > ox && py < oy + 120.0f && py + 112.0f > oy) {
						clear = false;
						break;
					}
				}
				if (clear) {
					fit = place;
					break;
				}
			}
			float bx = places[std::max(fit, 0)][0];
			by = places[std::max(fit, 0)][1];
			canvas.Fill(bx, by, w, 112.0f, SHELL_BLACK, 225);
			canvas.Fill(bx, by, 8.0f, 112.0f, accent);
			canvas.Text(bx + 28.0f, by + 14.0f, tag.c_str(), SHELL_FONT_MONO, 20.0f, accent, SHELL_ALIGN_LEFT, 0.14f);
			canvas.Text(bx + 28.0f, by + 50.0f, name.c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
		} else {
			float w = canvas.Measure(tag.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f) + 28.0f;
			canvas.Fill(x + 46.0f, y - 22.0f, w, 44.0f, SHELL_BLACK, 190);
			canvas.Text(x + 60.0f, y - 10.0f, tag.c_str(), SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
		}
	}
}


// Names the territory under the cursor, held or not, in the plate along the bottom of the map.
void WdtScreenClass::Draw_Plate(ShellCanvasClass & canvas)
{
	if (HoverRegion < 0) return;
	WDTTourTerritoryType const & info = Tour.Territory[HoverRegion];
	unsigned ink = info.Owner == 1 ? SHELL_AMBER : (info.Owner == 2 ? SHELL_RED : SHELL_WHITE);
	char const * holder = info.Owner == 1 ? "GDI HELD" : (info.Owner == 2 ? "NOD HELD" : "CONTESTED");
	float x = SHELL_MARGIN;
	float w = LIST_X - 24.0f - SHELL_MARGIN;
	float h = 120.0f;
	float y = MAP_BOTTOM - 24.0f - h;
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
		char number[8];
		snprintf(number, sizeof(number), "%02d", index + 1);
		canvas.Text(tx, ry + 14.0f, number, SHELL_FONT_MONO, 22.0f, chosen ? accent : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(tx + 70.0f, ry + 14.0f, Code(region).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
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


// The side is chosen once, for the whole tour.
void WdtScreenClass::Draw_Sides(ShellCanvasClass & canvas, float x, float y, float w)
{
	float h = 70.0f + 2 * 250.0f + 24.0f;
	Panel(canvas, x, y, w, h);
	float ry = Panel_Head(canvas, x, y, w, "SIDE", "CHOOSE YOUR SIDE", SHELL_WHITE) + 12.0f;
	struct SideType {unsigned Ink; char const * Name; char const * Line; int Hit;};
	SideType const sides[2] = {
		{SHELL_AMBER, "GDI", "Hold the line for the Global Defense Initiative. The side stays for the whole tour.", HIT_GDI},
		{SHELL_RED, "BROTHERHOOD OF NOD", "Spread the Brotherhood across both continents. The side stays for the whole tour.", HIT_NOD},
	};
	for (SideType const & side : sides) {
		float rx = x + 16.0f;
		float rw = w - 32.0f;
		float rh = 238.0f;
		bool hover = Is_Hover(side.Hit, 0);
		bool preset = Tour.Side == (side.Hit == HIT_GDI ? 2 : 3);
		canvas.Fill(rx, ry, rw, rh, hover ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(rx, ry, rw, rh, 2.0f, preset ? side.Ink : (hover ? SHELL_RULE2 : SHELL_RULE));
		if (preset) canvas.Text(rx + 36.0f, ry + rh - 48.0f, "CURRENT  " SHELL_DOT "  CLICK OR PRESS ENTER TO CONFIRM", SHELL_FONT_MONO, 20.0f, side.Ink, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Fill(rx, ry, 8.0f, rh, side.Ink);
		Hit(rx, ry, rw, rh, side.Hit, 0);
		canvas.Text(rx + 36.0f, ry + 24.0f, side.Name, SHELL_FONT_DISPLAY, 40.0f, side.Ink, SHELL_ALIGN_LEFT, 0.08f);
		std::vector<std::string> lines = Shell_Wrap(canvas, side.Line, SHELL_FONT_BODY, 26.0f, rw - 72.0f);
		for (int line = 0; line < (int)lines.size() && line < 4; line++) {
			canvas.Text(rx + 36.0f, ry + 90.0f + line * 38.0f, lines[line].c_str(), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
		}
		ry += rh + 12.0f;
	}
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

	// The battlefield takes the room left; the continent subtotals close up beneath it, or give way when it is short.
	float totalsh = 150.0f;
	float gap = 56.0f;
	if (region >= 0) {
		float room = y + h - 24.0f - ry;
		float minimum = 240.0f;
		if (room - 96.0f >= minimum) {
			totalsh = 96.0f;
			gap = 36.0f;
		} else {
			totalsh = 0.0f;
		}
		float ph = room - totalsh - (totalsh > 0.0f ? 24.0f : 0.0f);
		if (ph >= minimum) {
			Draw_Preview(canvas, region, x + 24.0f, ry, w - 48.0f, ph);
			ry += ph + 24.0f;
		} else {
			totalsh = 150.0f;
			gap = 56.0f;
		}
	}

	// One tour over both continents, with each continent's share as secondary text.
	if (totalsh > 0.0f && ry + totalsh - 10.0f < y + h) {
		float sy = y + h - totalsh;
		canvas.Fill(x + 24.0f, sy - 12.0f, w - 48.0f, 2.0f, SHELL_RULE);
		for (int part = 0; part < 2; part++) {
			char line[128];
			canvas.Text(tx, sy + part * gap, part == 0 ? "NORTH AMERICA" : "EUROPE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			snprintf(line, sizeof(line), "GDI %d   NOD %d   FRONT %d", PartCounts[part][1], PartCounts[part][2], PartCounts[part][0]);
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
	canvas.Ellipse_Outline(cx, cy - 60.0f, 120.0f, 120.0f, 3.0f, SHELL_RULE2);
	canvas.Arc(cx, cy - 60.0f, 120.0f, 120.0f, std::fmod(t * 240.0f, 360.0f), 90.0f, 8.0f, SHELL_GREEN);
	canvas.Text(cx, cy + 100.0f, "GENERATING TERRAIN", SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.12f);
	float barw = 900.0f;
	float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
	canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw, 8.0f, SHELL_RULE);
	canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw * fraction, 8.0f, SHELL_GREEN);
	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", RMGProgressPercent);
	canvas.Text(cx, cy + 200.0f, percent, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
}


void WdtScreenClass::Draw_Footer(ShellCanvasClass & canvas)
{
	bool won = Front.empty();
	bool ready = !Choosing() && Selected >= 0;
	float y = SHELL_FOOT_Y;
	float h = SHELL_FOOT_H;
	float x = SHELL_MARGIN;

	Button(canvas, x, y, 440.0f, h, "MAIN MENU", HIT_BACK, 0, false);
	x += 464.0f;

	float diffw = 460.0f;
	float newtourw = 340.0f;
	float deployw = 436.0f;
	float sidew = 340.0f;
	float statusw = SHELL_CONTENT_W - 464.0f - diffw - sidew - newtourw - deployw - 4 * 24.0f;
	Panel(canvas, x, y, statusw, h);

	std::string status;
	bool error = !Status.empty();
	if (error) {
		status = Status;
	} else if (ConfirmReset) {
		status = "THIS ENDS THE TOUR AND CLEARS ITS PROGRESS  " SHELL_DOT "  PRESS NEW TOUR AGAIN, OR ESC";
	} else if (ConfirmSide) {
		status = Choosing() ? "THIS STARTS A NEW TOUR AND CLEARS ITS PROGRESS  " SHELL_DOT "  PRESS THE SIDE AGAIN, OR ESC" : "THIS STARTS A NEW TOUR AND CLEARS ITS PROGRESS  " SHELL_DOT "  PRESS CHANGE SIDE AGAIN, OR ESC";
	} else if (Choosing()) {
		status = Tour.Side == 0 ? "CHOOSE A SIDE TO BEGIN THE TOUR" : "CONFIRM THE SIDE YOU FIGHT FOR  " SHELL_DOT "  G OR N";
	} else if (won && Counts[1] == Counts[2]) {
		status = "THE WORLD IS DIVIDED  " SHELL_DOT "  START A NEW TOUR";
	} else if (won) {
		status = std::string(Counts[1] > Counts[2] ? "GDI" : "NOD") + " HOLDS THE WORLD  " SHELL_DOT "  START A NEW TOUR";
	} else if (PreviewBusy >= 0) {
		char line[128];
		snprintf(line, sizeof(line), "PREPARING BATTLEFIELD PREVIEWS  " SHELL_DOT "  %d LEFT  " SHELL_DOT "  ESC TO STOP", Previews_Left());
		status = line;
	} else {
		status = "SELECT A CONTESTED TERRITORY  " SHELL_DOT "  ENTER TO DEPLOY";
	}
	bool warn = error || ConfirmReset || ConfirmSide;
	Icon(canvas, warn ? SHELL_ICON_WARNING : (ready ? SHELL_ICON_ONLINE : SHELL_ICON_WAITING), x + 50.0f, y + h / 2.0f, 15.0f, warn ? SHELL_AMBER : (ready ? SHELL_GREEN : SHELL_MUTED));

	// The key for whatever is under the cursor.
	char const * key = nullptr;
	if (Is_Hover_Id(HIT_BACK)) key = "ESC";
	else if (Is_Hover_Id(HIT_DEPLOY)) key = "ENTER";
	else if (Is_Hover_Id(HIT_GDI)) key = "G";
	else if (Is_Hover_Id(HIT_NOD)) key = "N";
	else if (Is_Hover_Id(HIT_NEW_TOUR)) key = "R";
	else if (Is_Hover_Id(HIT_CHANGE_SIDE)) key = "C";
	else if (Is_Hover_Id(HIT_DIFFICULTY)) key = "D";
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

	static char const * const names[3] = {"AI: EASY", "AI: NORMAL", "AI: HARD"};
	Cycler(canvas, x, y, diffw, h, names[std::clamp(Tour.Difficulty, 0, 2)], HIT_DIFFICULTY, 0);
	x += diffw + 24.0f;

	Button(canvas, x, y, sidew, h, ConfirmSide ? "CONFIRM" : "CHANGE SIDE", HIT_CHANGE_SIDE, 0, false, !Choosing());
	x += sidew + 24.0f;

	Button(canvas, x, y, newtourw, h, ConfirmReset ? "CONFIRM" : "NEW TOUR", HIT_NEW_TOUR, 0, won && !Choosing(), !Choosing());
	x += newtourw + 24.0f;

	Button(canvas, x, y, deployw, h, "DEPLOY", HIT_DEPLOY, 0, true, ready);
}


void WdtScreenClass::Render(ShellCanvasClass & canvas)
{
	unsigned accent = Accent();
	canvas.Fill(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SHELL_BLACK);
	if (HaveMap) {
		Draw_Earth(canvas, View, 1e9);
		Draw_Graticule(canvas, View);
		canvas.Set_Clip(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, MAP_BOTTOM - MAP_TOP);
		Draw_Borders(canvas);
		Draw_Markers(canvas);
		canvas.Clear_Clip();
		Draw_Plate(canvas);

		canvas.Fill(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, MAP_TOP, SHELL_BLACK, 215);
		canvas.Fill(0.0f, MAP_TOP, (float)SHELL_DESIGN_WIDTH, 2.0f, SHELL_RULE);
		canvas.Fill(0.0f, MAP_BOTTOM, (float)SHELL_DESIGN_WIDTH, SHELL_DESIGN_HEIGHT - MAP_BOTTOM, SHELL_BLACK, 215);
		canvas.Fill(0.0f, MAP_BOTTOM, (float)SHELL_DESIGN_WIDTH, 2.0f, SHELL_RULE);
	}

	char gdi[16], nod[16], front[16];
	snprintf(gdi, sizeof(gdi), "%d", Counts[1]);
	snprintf(nod, sizeof(nod), "%d", Counts[2]);
	snprintf(front, sizeof(front), "%d", Counts[0]);
	std::vector<ShellTileType> tiles = {
		{"SIDE", Tour.Side == 3 ? "NOD" : (Tour.Side == 2 ? "GDI" : "NOT CHOSEN"), accent, SHELL_BLACK},
		{"GDI", gdi, SHELL_AMBER, SHELL_BLACK},
		{"NOD", nod, SHELL_RED, SHELL_BLACK},
		{"FRONT", front, SHELL_WHITE, SHELL_BLACK},
	};
	char code[96];
	snprintf(code, sizeof(code), "TOUR " SHELL_DOT " CYCLE %d " SHELL_DOT " 60 TERRITORIES", Tour.CycleID);
	Header(canvas, "WORLD DOMINATION TOUR", code, tiles);

	float top = SHELL_BODY_Y;
	float available = MAP_BOTTOM - top;
	if (HaveMap) {
		if (Choosing()) {
			Draw_Sides(canvas, LIST_X, top, LIST_W);
		} else {
			// Four rows leave the info panel room for the battlefield preview; the list scrolls past them.
			float y = Draw_List(canvas, LIST_X, top, LIST_W, std::min(available, 70.0f + 24.0f + 132.0f * 4));
			Draw_Inspector(canvas, LIST_X, y + 24.0f, LIST_W, MAP_BOTTOM - y - 24.0f);
		}
	} else {
		float lw = 1700.0f;
		if (Choosing()) {
			Draw_Sides(canvas, SHELL_MARGIN, top, lw);
		} else {
			Draw_List(canvas, SHELL_MARGIN, top, lw, available);
		}
		float ix = SHELL_MARGIN + lw + 24.0f;
		Draw_Inspector(canvas, ix, top, SHELL_MARGIN + SHELL_CONTENT_W - ix, available);
	}

	Draw_Footer(canvas);
	if (Deploying) Draw_Generating(canvas);
}

}


/// <summary>
/// Runs the v2 World Domination Tour screen in place of the side, continent, territory and map dialogs.
/// </summary>
/// <returns>Returns 1 if a battle is ready, 0 if the player went back, and -1 if the shell is
/// unavailable at this resolution and the old dialogs should be used.</returns>
int Shell_WDT_Screen(void)
{
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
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
		result = screen.Run();
	}
	if (result != 1) {
		Theme.Play_Song(Fetch_Main_Menu_Theme());
		Enter_Menu_Display_Mode();
		return(0);
	}
	Theme.Stop(true);
	return(1);
}
