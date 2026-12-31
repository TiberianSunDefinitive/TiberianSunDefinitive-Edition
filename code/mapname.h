// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MapName {

inline constexpr std::size_t MAX_TITLE_LEN = 43;	// DESCRIP_MAX - 1 (sun.h:116, scenario.h:254, session.h:447).
inline constexpr std::size_t MAX_STEM_LEN = 64;		// Leaves room for UserPath, subfolder, and .tmp/.bak inside MAX_PATH.
inline constexpr std::string_view BATTLE_FOLDER = "Maps\\Custom\\";
inline constexpr std::string_view MISSION_FOLDER = "Maps\\Custom\\Missions\\";

// The file name (without folder) for a title the player typed; empty if nothing usable is left.
std::string File_Name(std::string_view title);

// Encodes a title for [Basic] Name (Windows-1252, <= MAX_TITLE_LEN bytes, no control chars or ';').
std::optional<std::string> Encode_Title(std::string_view title);

// True for Windows reserved device names, with or without extension or spaces before the first dot.
bool Is_Reserved_Device(std::string_view name) noexcept;

// Case-insensitive match against stock map names (bare stems, .map/.mpr filenames, or paths).
bool Is_Stock_Name(std::string_view file_name, std::span<std::string const> stock_names) noexcept;
bool Is_Stock_Name(std::string_view file_name, std::span<std::string_view const> stock_names) noexcept;

// If scenario_name lies directly inside Maps\Custom\ or Maps\Custom\Missions\ with a safe .map/.mpr name,
// returns the bare file name; otherwise nullopt.
std::optional<std::string_view> Own_File_Name(std::string_view scenario_name) noexcept;

// True if scenario_name lies in one of the two own folders and matches none of stock_names.
bool Is_Own_Path(std::string_view scenario_name, std::span<std::string const> stock_names) noexcept;
bool Is_Own_Path(std::string_view scenario_name, std::span<std::string_view const> stock_names) noexcept;

// Applies the save changes to raw map text through MapText::Document: strips any UTF-8 BOM, checks [Basic]
// and non-empty [Map], sets [Basic] Name and [Basic] Official=no, and removes [Digest].
std::optional<std::string> Prepare_Text(std::string_view bytes, std::string_view title);

}
