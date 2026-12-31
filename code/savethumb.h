/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shellvideo.h"

#include <cstdint>
#include <string>
#include <vector>

class FileEntryClass;
class MapPreviewClass;

struct SaveArtType
{
	int Side = -1;
	int Campaign = -1;
	unsigned Step = 0;
	bool Skirmish = false;
	uint32_t Seed = 0;
};

SaveArtType Save_Art(int type, bool tour, char const * house, int campaign, unsigned step, uint32_t time);
SaveArtType Save_Art(FileEntryClass const & entry);

char const * Save_Kind_Label(int game_kind, bool is_wdt = false);

// Hide the placeholder for an unnamed map in the UI only.
std::string Save_Display_Title(std::string title);

// The optional .PRV holds a briefing still or a map preview, independent of the save stream.
bool Preview_Pixels(MapPreviewClass & preview, std::vector<uint32_t> & pixels, int & width, int & height);
bool Current_Save_Pixels(std::vector<uint32_t> & pixels, int & width, int & height);
bool Save_Archive_Pixels(char const * save_file, std::vector<uint32_t> & pixels, int & width, int & height,
	SaveArtType const & art, std::string const & title, bool * is_movie = nullptr);

struct SaveMediaType : ShellMovieLoopType
{
	std::vector<uint32_t> Map;
	int MapWidth = 0;
	int MapHeight = 0;
};

// Populate once per focused slot, passing nullptr for the current battlefield.
void Save_Focus_Media(char const * save_file, SaveArtType const & art, std::string const & title, SaveMediaType & media, bool animate);

/// The file a save's thumbnail is kept in.
std::string Save_Thumbnail_Name(char const * save_file);

// Files the current scenario picture beside the save.
bool Save_Thumbnail_Write(char const * save_file);

/// Removes a save's thumbnail along with the save.
void Save_Thumbnail_Delete(char const * save_file);

/// Loads a save's thumbnail into a preview, ready for the picker to draw.
bool Save_Thumbnail_Read(char const * save_file, MapPreviewClass & preview);
