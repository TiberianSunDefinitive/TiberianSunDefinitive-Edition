/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "savethumb.h"

#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "houstype.h"
#include "loaddlg.h"
#include "modemaps.h"
#include "moviestill.h"
#include "preview.h"
#include "scenario.h"
#include "session.h"
#include "shelldraw.h"
#include "shellload.h"
#include "shellmissions.h"
#include "shellscreen.h"
#include "shellvideo.h"
#include "xsurface.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

char const * Save_Kind_Label(int game_kind, bool is_wdt)
{
	if (is_wdt) return("WDT");
	if (game_kind == GAME_NORMAL) return("CAMPAIGN");
	if (game_kind == GAME_SKIRMISH) return("SKIRMISH");
	return("MULTIPLAYER");
}


std::string Save_Display_Title(std::string title)
{
	constexpr std::string_view suffix = ": <none>";
	std::string_view name = title;
	if (name.starts_with("(old) ")) name.remove_prefix(6);
	if (name.starts_with("Auto-Save ") && name.ends_with(suffix)) title.resize(title.size() - suffix.size());
	return(title);
}


static bool Cached_Map(MapPreviewClass & preview)
{
	// A random map can reuse another battlefield's filename.
	if (!Scen || Scen->IsRandom || !Scen->ScenarioName[0]) return(false);
	if (Session.Type != GAME_NORMAL && ModeMaps::Read_Preview(preview, Scen->ScenarioName, Session.Options.GameMode)) return(true);
	return(preview.Read_Cache(Scen->ScenarioName));
}


bool Preview_Pixels(MapPreviewClass & preview, std::vector<uint32_t> & pixels, int & width, int & height)
{
	pixels.clear();
	width = height = 0;
	XSurface * surface = preview.Get_Preview_Surface();
	if (!surface || surface->Bytes_Per_Pixel() != 2 || surface->Get_Width() <= 0 || surface->Get_Height() <= 0) return(false);
	auto const * base = static_cast<uint8_t const *>(surface->Lock());
	if (!base) return(false);

	width = surface->Get_Width();
	height = surface->Get_Height();
	pixels.resize((size_t)width * height);
	bool const is565 = Shell_Surface_Is_565();
	int const stride = surface->Stride();
	for (int y = 0; y < height; ++y) {
		auto const * row = reinterpret_cast<uint16_t const *>(base + (size_t)y * stride);
		auto * out = pixels.data() + (size_t)y * width;
		for (int x = 0; x < width; ++x) {
			out[x] = Shell_Still_Pixel(row[x], is565);
		}
	}
	surface->Unlock();
	return(true);
}


static void Make_Save_Picture(MapPreviewClass & preview)
{
	if (Cached_Map(preview)) return;
	// Keep the actual battlefield beside the save. The briefing is available separately from the movie.
	// The tiled renderer cannot run on a live battlefield.
	preview.Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
}


bool Current_Save_Pixels(std::vector<uint32_t> & pixels, int & width, int & height)
{
	MapPreviewClass preview;
	if (ScenarioActive && Scen) Make_Save_Picture(preview);
	return(Preview_Pixels(preview, pixels, width, height));
}


static int Resolve_Save_Side(char const * house)
{
	if (house == nullptr || house[0] == '\0') {
		return(-1);
	}
	for (int index = 0; index < HouseTypes.Count(); index++) {
		HouseTypeClass const * type = HouseTypes[index];
		if (type == nullptr) continue;
		if (_stricmp(type->GivenName, house) == 0 || _stricmp(type->IniName, house) == 0) {
			if (type->Side == SIDE_GDI) return(0);
			if (type->Side == SIDE_NOD) return(1);
			return(-1);
		}
	}
	std::string const upper = Shell_Upper(house);
	if (upper.find("NOD") != std::string::npos || upper.find("CABAL") != std::string::npos) return(1);
	if (upper.find("GDI") != std::string::npos) return(0);
	return(-1);
}


SaveArtType Save_Art(int type, bool tour, char const * house, int campaign, unsigned step, uint32_t time)
{
	return {Resolve_Save_Side(house), type == GAME_NORMAL ? campaign : -1, step, type == GAME_SKIRMISH && !tour, time ^ (time >> 16)};
}


SaveArtType Save_Art(FileEntryClass const & entry)
{
	bool const tour = entry.Valid ? entry.IsWDT : Session.IsWDT;
	return Save_Art(entry.Type, tour, entry.PlayerName, entry.Num, entry.Scenario, entry.DateTime.dwLowDateTime);
}


static ShellSaveMissionType Save_Source(char const * save_file, SaveArtType const & art, std::string const & title)
{
	char const * scenario = !save_file && ScenarioActive && Scen ? Scen->ScenarioName : nullptr;
	if (art.Campaign >= 0) return(Shell_Save_Mission(art.Campaign, art.Step, title, scenario));

	ShellSaveMissionType source;
	if (art.Skirmish && (art.Side == 0 || art.Side == 1)) {
		// Stock GDI1A and NOD1A victory and defeat clips. A save has no recorded outcome.
		static char const * const clips[][2] = {{"PODASSLT.VQA", "GENWIN01.VQA"}, {"GENWIN01.VQA", "GENNODL1.VQA"}};
		for (unsigned i = 0; i < 2; ++i) source.Movies.emplace_back(clips[art.Side][(art.Seed + i) % 2]);
	}
	return(source);
}


static bool Save_Movie(ShellSaveMissionType const & source, uint32_t seed, std::vector<uint32_t> & pixels,
	int & width, int & height, ShellMovieLoopType * loop = nullptr)
{
	for (auto const & movie : source.Movies) {
		if (Movie_Still_Sample(movie.c_str(), seed, pixels, width, height, loop)
				|| Movie_Still_Get(movie.c_str(), pixels, width, height)) return(true);
	}
	return(false);
}


static bool Mission_Map_Pixels(std::string const & map, std::vector<uint32_t> & pixels, int & width, int & height)
{
	MapPreviewClass preview;
	// Some campaign maps have a blank PreviewPack.
	if (!map.empty() && preview.Read_INI_Preview(map.c_str()) && Preview_Pixels(preview, pixels, width, height)
			&& !Shell_Frame_Is_Dull(pixels.data(), width, height)) return(true);
	pixels.clear();
	width = height = 0;
	return(false);
}


bool Save_Archive_Pixels(char const * save_file, std::vector<uint32_t> & pixels, int & width, int & height,
	SaveArtType const & art, std::string const & title, bool * is_movie)
{
	auto const source = Save_Source(save_file, art, title);
	bool const movie = Save_Movie(source, art.Seed, pixels, width, height);
	if (is_movie) *is_movie = movie;
	if (movie) return(true);
	if (!save_file) return(Current_Save_Pixels(pixels, width, height));
	MapPreviewClass preview;
	if (Save_Thumbnail_Read(save_file, preview) && Preview_Pixels(preview, pixels, width, height)) return(true);
	return(Mission_Map_Pixels(source.Map, pixels, width, height));
}


void Save_Focus_Media(char const * save_file, SaveArtType const & art, std::string const & title, SaveMediaType & media, bool animate)
{
	media = {};
	auto const source = Save_Source(save_file, art, title);
	if (animate) {
		std::vector<uint32_t> still;
		int width = 0, height = 0;
		Save_Movie(source, art.Seed, still, width, height, &media);
	}

	MapPreviewClass preview;
	if (!save_file) {
		if (!ScenarioActive || !Scen) return;
		Make_Save_Picture(preview);
	} else {
		// Campaign .PRVs can also be briefing stills, which never carry waypoints.
		bool const saved_map = Save_Thumbnail_Read(save_file, preview) && (art.Campaign < 0
			|| std::ranges::any_of(preview.Waypoints, [](auto const & wp) {return(wp.Valid);}));
		if (!saved_map) {
			Mission_Map_Pixels(source.Map, media.Map, media.MapWidth, media.MapHeight);
			return;
		}
	}
	Preview_Pixels(preview, media.Map, media.MapWidth, media.MapHeight);
}


std::string Save_Thumbnail_Name(char const * save_file)
{
	std::string name = save_file != NULL ? save_file : "";

	std::string::size_type dot = name.find_last_of('.');
	std::string::size_type slash = name.find_last_of("\\/");
	if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
		name.erase(dot);
	}

	return(Saved_Game_Name((name + ".PRV").c_str()));
}


bool Save_Thumbnail_Write(char const * save_file)
{
	if (save_file == NULL || *save_file == '\0') return(false);

	MapPreviewClass preview;
	Make_Save_Picture(preview);

	std::string const path = Save_Thumbnail_Name(save_file);
	bool const written = preview.Write_Raw(path.c_str());
	if (!written) {
		DebugString("[SaveThumb] Could not write %s.\n", path.c_str());
	}
	return(written);
}


void Save_Thumbnail_Delete(char const * save_file)
{
	if (save_file == NULL || *save_file == '\0') return;

	DeleteFileA(Save_Thumbnail_Name(save_file).c_str());
}


bool Save_Thumbnail_Read(char const * save_file, MapPreviewClass & preview)
{
	if (save_file == NULL || *save_file == '\0') return(false);

	return(preview.Read_Raw(Save_Thumbnail_Name(save_file).c_str()));
}
