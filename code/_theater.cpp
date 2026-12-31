/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include "_theater.h"

#include "_mixfile.h"
#include "ccfile.h"
#include "maptheater.h"
#include "mixfile.h"
#include "theatertraits.h"

#include <string>


/***************************************************************************
**	These are the names of the theaters.
*/
TheaterDataType const Theaters[THEATER_COUNT] = {
	{"TEMPERATE","TEMPERAT","ISOTEMP","TEM"},
	{"SNOW","SNOW","ISOSNOW","SNO"},
	{"PACIFICNW","PACIFNW","ISOPNW","PNW"},
	{"TOKYO","TOKYO","ISOTKY","TKY"},
	{"BADLANDS","BADLANDS","ISOBAD","BAD"},
};


/// <summary>
/// Checks that the files of a theater are there.
/// The two theaters of the original game always count as installed. A theater that builds on another needs its
/// control file and all of its archives: without its tiles or palettes it would show the other one's art in colors
/// that art was not drawn for.
/// </summary>
bool Theater_Is_Installed(TheaterType theater)
{
	// The setup screen asks every frame, so an answer of yes is kept.
	static bool _found[THEATER_COUNT];

	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		return(false);
	}
	if (_found[theater] || Theater_Traits(theater).Base == THEATER_NONE) {
		return(true);
	}
	TheaterDataType const & data = Theaters[theater];
	_found[theater] = MapTheater::Has_All_Files(data.Root, data.IsoRoot, data.Suffix, [](std::string const & file) {return(CCFileClass(file.c_str()).Is_Available());});
	return(_found[theater]);
}


/// <summary>
/// Finds the file extension a piece of theater art is loaded with.
/// Art that a theater has no file for takes the file of the theater it builds on.
/// </summary>
/// <param name="name">The art's file name without extension.</param>
/// <param name="theater">The theater to load it for; before one is known, the art has no extension and no file.</param>
char const * Theater_Art_Suffix(char const * name, TheaterType theater)
{
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		return("");
	}
	TheaterType const base = Theater_Traits(theater).Base;
	if (base != THEATER_NONE) {
		std::string const stem = std::string(name) + ".";
		if (!CCFileClass((stem + Theaters[theater].Suffix).c_str()).Is_Available()
			&& CCFileClass((stem + Theaters[base].Suffix).c_str()).Is_Available()) {
			return(Theaters[base].Suffix);
		}
	}
	return(Theaters[theater].Suffix);
}


/// <summary>
/// Tells whether a theater draws a picture that was made for the theater it builds on.
/// That is every file but those in its own archives and those with its own extension.
/// </summary>
/// <param name="filename">The picture's file name.</param>
/// <param name="theater">The theater that is loaded.</param>
bool Is_Borrowed_Art(char const * filename, TheaterType theater)
{
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT || Theater_Traits(theater).Base == THEATER_NONE) {
		return(false);
	}
	char const * const extension = strrchr(filename, '.');
	if (extension != NULL && stricmp(extension + 1, Theaters[theater].Suffix) == 0) {
		return(false);
	}
	MFCD * mix = NULL;
	return(!MFCD::Offset(filename, NULL, &mix) || (mix != TheaterData && mix != TheaterDat && mix != IsometricTheaterData));
}
