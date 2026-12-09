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
#include "preview.h"

#include <string>

/*
 * Four times the original preview density: crisp in the main-menu archive monitor and load
 * picker while remaining fast enough to write unobtrusively on every autosave.
 */
static int const THUMBNAIL_SCALE = 4;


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
	preview.Create_Preview(THUMBNAIL_SCALE, false);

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
