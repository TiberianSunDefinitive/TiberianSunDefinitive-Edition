/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tileallowlist.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Normalize_List trims whitespace and drops empty tokens.
	Check(TileAllowlist::Normalize_List("").empty(), "empty list normalizes to empty");
	Check(TileAllowlist::Normalize_List(" , , \t ").empty(), "whitespace/comma-only list normalizes to empty");
	Check(TileAllowlist::Normalize_List(" Riparius , , Cruentus , ").compare("Riparius,Cruentus") == 0, "normalize trims and removes empty items");

	Check(!TileAllowlist::Has_Entries(""), "empty string has no entries");
	Check(!TileAllowlist::Has_Entries(" , \t , "), "commas and spaces have no entries");
	Check(TileAllowlist::Has_Entries("Riparius"), "single entry detected");

	// Empty list permits any candidate including empty candidate.
	Check(TileAllowlist::Allows_Name("", "Riparius"), "empty list allows named candidate");
	Check(TileAllowlist::Allows_Name("", ""), "empty list allows untyped candidate");
	Check(TileAllowlist::Allows_Name(" , ", ""), "comma-only list allows untyped candidate");

	// Non-empty list rejects untyped candidate, substring mismatches, and unlisted names.
	Check(!TileAllowlist::Allows_Name("Riparius,Cruentus", ""), "non-empty list rejects empty candidate");
	Check(!TileAllowlist::Allows_Name("Riparius,Cruentus", "   "), "non-empty list rejects whitespace candidate");
	Check(TileAllowlist::Allows_Name("Riparius, Cruentus", "riparius"), "case-insensitive match accepts first token");
	Check(TileAllowlist::Allows_Name("Riparius, Cruentus", "CRUENTUS"), "case-insensitive match accepts second token");
	Check(TileAllowlist::Allows_Name("Riparius, Cruentus", "  Cruentus "), "candidate whitespace trimmed on match");
	Check(!TileAllowlist::Allows_Name("Riparius,Cruentus", "Rip"), "partial prefix rejected");
	Check(!TileAllowlist::Allows_Name("Riparius,Cruentus", "Riparius2"), "superstring rejected");
	Check(!TileAllowlist::Allows_Name("Riparius,Cruentus", "Vinifera"), "unlisted name rejected");

	// Fallback_Tile_Index bounds handling.
	Check(TileAllowlist::Fallback_Tile_Index(5, 20, 0) == 5, "in-range tile index kept");
	Check(TileAllowlist::Fallback_Tile_Index(-1, 20, 0) == 0, "negative tile falls back to fallback_first");
	Check(TileAllowlist::Fallback_Tile_Index(20, 20, 0) == 0, "out-of-range tile falls back to fallback_first");
	Check(TileAllowlist::Fallback_Tile_Index(2, 20, 3) == 3, "tile below fallback_first falls back to fallback_first");
	Check(TileAllowlist::Fallback_Tile_Index(0, 0, 0) == -1, "empty tile table yields -1");
	Check(TileAllowlist::Fallback_Tile_Index(5, 5, 6) == -1, "fallback past end yields -1");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
