/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "wwfile.h"
#include "ini.h"
#include "mapiniheader.h"
#include "xstraw.h"

#include <cstddef>
#include <string>

inline bool Load_Map_INI_Header(FileClass & file, INIClass & ini, bool keep_preview_pack = false)
{
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return false;
	}
	std::string const source = file.File_Name() != nullptr ? file.File_Name() : "";
	std::string text = MapIniHeader::Strip_Bulk_Sections([&](char * buf, std::size_t cap) -> std::size_t {
		int const got = file.Read(buf, static_cast<int>(cap));
		return got > 0 ? static_cast<std::size_t>(got) : 0;
	}, keep_preview_pack);
	file.Close();
	if (text.empty()) {
		return false;
	}
	BufferStraw straw(text.data(), static_cast<int>(text.size()));
	return ini.Load_Named(straw, source.empty() ? nullptr : source.c_str(), false) != 0;
}
