/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "latgensets.h"
#include "_theater.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "globals.h"
#include "isotype.h"
#include "palette.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

extern PaletteClass IsoTilePalette;


namespace
{
	std::vector<LatGenFamily> _Families;
	TheaterType _Theater = THEATER_NONE;
	int _WantedFirstSet = -1;
	int _WantedFirstTile = -1;
	int _PlaceholderFirst = -1;
	int _PlaceholderCount = 0;

	// The plain tile files the pieces are made of, by tile number, read once a theatre.
	std::map<int, std::vector<uint8_t>> _PlainFiles;

	// Decoded LATGEN transition masks persist across theater reloads (immutable mask PNG assets).
	std::map<std::pair<std::string, int>, std::pair<bool, LatGen::Mask>> _MaskCache;

	// Synthesized generated tiles for the active theater (reused between LatGen_Export and Load_Tiles).
	std::map<int, std::vector<uint8_t>> _BuiltTileCache;
	std::map<std::string, std::string> _ExportedFolderStamps;

	std::set<int> _Unbuilt;		// Tiles whose image could not be made, so the log names each once.
	std::string _FixPrefix;		// Name prefix of the ramp edge fix-up masks; empty: no fix-ups.
	std::map<std::pair<int, int>, std::vector<uint8_t>> _FixMasks;	// By ramp type and edges; empty: none.

	// Picture records, kept until the tile atlas is rebuilt.
	std::map<std::tuple<IsoTileRecord const *, int, int, int>, std::unique_ptr<uint8_t[]>> _JoinRecords;	// Pieces joined to laid slopes (LatGen_Join_Record).
	std::map<std::tuple<int, int, IsoTileRecord const *>, std::unique_ptr<uint8_t[]>> _MixRecords;
	typedef std::tuple<IsoTileRecord const *, int, IsoTileRecord const *, IsoTileRecord const *, IsoTileRecord const *, IsoTileRecord const *> FixupKey;
	std::map<FixupKey, std::unique_ptr<uint8_t[]>> _FixupRecords;


	bool Read_File(char const * name, std::vector<uint8_t> & out)
	{
		out.clear();
		if (name == nullptr || name[0] == '\0') {
			return(false);
		}
		CCFileClass file(name);
		if (!file.Is_Available()) {
			return(false);
		}
		int const size = file.Size();
		if (size <= 0) {
			return(false);
		}
		out.resize(size_t(size));
		return(file.Read(out.data(), size) == size);
	}


	bool Read_Mask(char const * prefix, int piece_case, LatGen::Mask & mask)
	{
		std::pair<std::string, int> const key(prefix != nullptr ? prefix : "", piece_case);
		auto const cached = _MaskCache.find(key);
		if (cached != _MaskCache.end()) {
			if (cached->second.first) {
				mask = cached->second.second;
				return(true);
			}
			return(false);
		}

		char name[64];
		_snprintf(name, sizeof(name), "%s%02d.png", prefix, piece_case);
		name[sizeof(name) - 1] = '\0';
		std::vector<uint8_t> bytes;
		if (!Read_File(name, bytes)) {
			_MaskCache.emplace(key, std::make_pair(false, LatGen::Mask{}));
			return(false);
		}
		int width = 0;
		int height = 0;
		int channels = 0;
		stbi_uc * const pixels = stbi_load_from_memory(bytes.data(), int(bytes.size()), &width, &height, &channels, 4);
		if (pixels == nullptr) {
			DebugString("[LATGEN] mask %s cannot be read (%s)\n", name, stbi_failure_reason());
			_MaskCache.emplace(key, std::make_pair(false, LatGen::Mask{}));
			return(false);
		}
		int errors = 0;
		LatGen::MaskResult const result = LatGen::Mask_From_Pixels(pixels, width, height, mask, &errors);
		stbi_image_free(pixels);
		if (result == LatGen::MASK_SIZE) {
			DebugString("[LATGEN] mask %s refused: it is %d x %d, a flat cell is %d x %d\n", name, width, height, LatGen::TILE_W, LatGen::TILE_H);
			_MaskCache.emplace(key, std::make_pair(false, LatGen::Mask{}));
			return(false);
		}
		if (result == LatGen::MASK_OUTLINE) {
			DebugString("[LATGEN] mask %s refused: %d pixels differ from the tile's diamond (blue must be exactly the outside)\n", name, errors);
			_MaskCache.emplace(key, std::make_pair(false, LatGen::Mask{}));
			return(false);
		}
		_MaskCache.emplace(key, std::make_pair(true, mask));
		return(true);
	}


	std::vector<uint8_t> const * Plain_File(int tile)
	{
		auto const found = _PlainFiles.find(tile);
		if (found != _PlainFiles.end()) {
			return(found->second.empty() ? nullptr : &found->second);
		}
		std::vector<uint8_t> & bytes = _PlainFiles[tile];
		if (tile >= 0 && tile < IsometricTileTypes.Count() && !LatGen_Owns_Tile(tile)) {
			Read_File(IsometricTileTypes[tile]->Filename, bytes);
		}
		return(bytes.empty() ? nullptr : &bytes);
	}


	// The diamond of a one-cell flat tile file, or null.
	uint8_t const * Plain_Diamond(int tile)
	{
		std::vector<uint8_t> const * const file = Plain_File(tile);
		if (file == nullptr) {
			return(nullptr);
		}
		size_t const record = LatGen::Single_Record(file->data(), file->size());
		return(record != 0 ? file->data() + record + LatGen::RECORD_HEADER : nullptr);
	}


	// The bytes a record spans with its diamond, depth data and extra image.
	size_t Record_Bytes(IsoTileRecord const * record)
	{
		size_t bytes = size_t(LatGen::RECORD_HEADER) + size_t(LatGen::DIAMOND_BYTES);
		if (record->IsHasZData && record->ZDataOffset > 0) {
			bytes = std::max(bytes, size_t(record->ZDataOffset) + size_t(LatGen::DIAMOND_BYTES));
		}
		if (record->IsHasExtraData && record->ExtraOffset > 0 && record->ExtraWidth > 0 && record->ExtraHeight > 0) {
			size_t const extra = size_t(record->ExtraWidth) * size_t(record->ExtraHeight);
			bytes = std::max(bytes, size_t(record->ExtraOffset) + extra);
			if (record->IsHasZData && record->ExtraZOffset > 0) {
				bytes = std::max(bytes, size_t(record->ExtraZOffset) + extra);
			}
		}
		return(bytes);
	}


	std::unique_ptr<uint8_t[]> Copy_Record(IsoTileRecord const * record)
	{
		size_t const bytes = Record_Bytes(record);
		std::unique_ptr<uint8_t[]> copy(new uint8_t[bytes]);
		std::memcpy(copy.get(), record, bytes);
		return(copy);
	}


	// A ramp record's art in the box its masks are drawn in: TILE_W wide, the diamond's rows at the bottom and the
	// rows of raised art above them (top: the first row, zero or negative). where: the byte of the record each pixel
	// lives in (0: none); art: its palette index (0: none).
	struct ArtBox
	{
		int Top;
		int Rows;
		std::vector<uint32_t> Where;
		std::vector<uint8_t> Art;
	};

	void Art_Box(IsoTileRecord const * ramp, ArtBox & box)
	{
		bool const extra = ramp->IsHasExtraData && ramp->ExtraOffset > 0 && ramp->ExtraWidth > 0 && ramp->ExtraHeight > 0;
		int const ox = extra ? ramp->ExtraX - ramp->X : 0;
		int const oy = extra ? ramp->ExtraY - ramp->Y : 0;
		box.Top = extra ? std::min(oy, 0) : 0;
		box.Rows = LatGen::Fix_Mask_Rows(box.Top);
		uint8_t const * const source = reinterpret_cast<uint8_t const *>(ramp);
		box.Where.assign(size_t(LatGen::TILE_W) * size_t(box.Rows), 0u);
		box.Art.assign(box.Where.size(), uint8_t(0));
		for (int y = 0; y < LatGen::TILE_H; y++) {
			for (int x = 0; x < LatGen::TILE_W; x++) {
				int const at = LatGen::Diamond_Index(x, y);
				if (at >= 0 && source[LatGen::RECORD_HEADER + at] != 0) {
					size_t const i = size_t(x) + size_t(y - box.Top) * size_t(LatGen::TILE_W);
					box.Where[i] = uint32_t(LatGen::RECORD_HEADER + at);
					box.Art[i] = source[LatGen::RECORD_HEADER + at];
				}
			}
		}
		if (extra) {
			for (int y = 0; y < ramp->ExtraHeight; y++) {
				for (int x = 0; x < ramp->ExtraWidth; x++) {
					int const bx = ox + x;
					int const by = oy + y - box.Top;
					size_t const offset = size_t(ramp->ExtraOffset) + size_t(x) + size_t(y) * size_t(ramp->ExtraWidth);
					if (bx >= 0 && bx < LatGen::TILE_W && by >= 0 && by < box.Rows && source[offset] != 0) {
						size_t const i = size_t(bx) + size_t(by) * size_t(LatGen::TILE_W);
						box.Where[i] = uint32_t(offset);
						box.Art[i] = source[offset];
					}
				}
			}
		}
	}


	void Palette_Rgb(uint8_t * out_768)
	{
		for (int i = 0; i < 256; i++) {
			out_768[i * 3 + 0] = uint8_t(IsoTilePalette[i].Get_Red());
			out_768[i * 3 + 1] = uint8_t(IsoTilePalette[i].Get_Green());
			out_768[i * 3 + 2] = uint8_t(IsoTilePalette[i].Get_Blue());
		}
	}


	/*
	 * Lays the ground of the flat diamond `ground` on a ramp record's art, in out (a copy of the record), by the share
	 * alpha gives each pixel (0 to 255; null: all of the art, wholly). The slope keeps its light: each pixel is lit as
	 * the art round it is lit against clear ground, and takes the nearest of the colours the ground, clear ground and
	 * the slope already use; a partial share mixes the art's colour and the ground's (LatGen::Lay_Ground_Soft).
	 */
	void Paint_Slope(IsoTileRecord const * ramp, ArtBox const & box, std::vector<uint8_t> const * alpha, uint8_t const * ground, uint8_t * out, uint32_t seed = 0)
	{
		uint8_t rgb[768];
		Palette_Rgb(rgb);
		uint8_t const * const clear = Plain_Diamond(int(IsometricTileTypeClass::ClearTile));
		int reference = 0;
		bool used[256] = {};
		if (clear != nullptr) {
			int total = 0;
			int count = 0;
			for (int i = 0; i < LatGen::DIAMOND_BYTES; i++) {
				if (clear[i] != 0) {
					total += LatGen::Luma(rgb + clear[i] * 3);
					count++;
					used[clear[i]] = true;
				}
			}
			reference = count > 0 ? total / count : 0;
		}
		for (int i = 0; i < LatGen::DIAMOND_BYTES; i++) {
			used[ground[i]] = true;
		}
		for (uint8_t a : box.Art) {
			used[a] = true;
		}
		std::vector<uint8_t> candidates;
		for (int i = 1; i < 256; i++) {
			if (used[i]) {
				candidates.push_back(uint8_t(i));
			}
		}
		std::vector<uint16_t> shade;
		LatGen::Slope_Shade(box.Rows, box.Art.data(), rgb, reference, 3, shade);
		std::vector<uint8_t> all;
		if (alpha == nullptr) {
			all.assign(box.Art.size(), uint8_t(255));
			alpha = &all;
		}
		std::vector<uint8_t> painted(box.Art);
		LatGen::Lay_Ground_Soft(ramp->RampType, box.Top, box.Rows, box.Art.data(), alpha->data(), ground, rgb, shade, candidates, seed, painted.data());
		for (size_t i = 0; i < painted.size(); i++) {
			if (box.Where[i] != 0u && painted[i] != 0) {
				out[box.Where[i]] = painted[i];
			}
		}
	}


	// The fix-up mask of a ramp type and its edges, read once; null when there is none or it was refused.
	std::vector<uint8_t> const * Fix_Mask(int ramp, int edges, int rows, uint8_t const * art)
	{
		std::pair<int, int> const key(ramp, edges);
		auto const found = _FixMasks.find(key);
		if (found != _FixMasks.end()) {
			return(found->second.size() == size_t(LatGen::TILE_W) * size_t(rows) ? &found->second : nullptr);
		}
		std::vector<uint8_t> & mask = _FixMasks[key];
		char name[64];
		_snprintf(name, sizeof(name), "%s%02d_%02d.png", _FixPrefix.c_str(), ramp, edges);
		name[sizeof(name) - 1] = '\0';
		std::vector<uint8_t> bytes;
		if (!Read_File(name, bytes)) {
			DebugString("[LATGEN] no ramp fix-up mask %s: ramp %d keeps its art along those edges\n", name, ramp);
			return(nullptr);
		}
		int width = 0;
		int height = 0;
		int channels = 0;
		stbi_uc * const pixels = stbi_load_from_memory(bytes.data(), int(bytes.size()), &width, &height, &channels, 4);
		if (pixels == nullptr) {
			DebugString("[LATGEN] mask %s cannot be read (%s)\n", name, stbi_failure_reason());
			return(nullptr);
		}
		int errors = 0;
		LatGen::MaskResult const result = LatGen::Fix_Mask_From_Pixels(pixels, width, height, rows, art, mask, &errors);
		stbi_image_free(pixels);
		if (result != LatGen::MASK_OK) {
			if (result == LatGen::MASK_SIZE) {
				DebugString("[LATGEN] mask %s refused: it is %d x %d, slope %d is %d x %d\n", name, width, height, ramp, LatGen::TILE_W, rows);
			} else {
				DebugString("[LATGEN] mask %s refused: %d pixels differ from the art of slope %d (blue must be exactly where it has none)\n", name, errors, ramp);
			}
			mask.clear();
			return(nullptr);
		}
		return(&mask);
	}
}


void LatGen_Read(TheaterType theater)
{
	_Families.clear();
	_PlainFiles.clear();
	_BuiltTileCache.clear();
	_Unbuilt.clear();
	_Theater = theater;
	_WantedFirstSet = -1;
	_WantedFirstTile = -1;
	_PlaceholderFirst = -1;
	_PlaceholderCount = 0;
	_FixPrefix.clear();
	_FixMasks.clear();
	LatGen_Picture_Reset();

	static CCINIClass _cached_ini;
	static bool _ini_checked = false;
	static bool _ini_loaded = false;
	if (!_ini_checked) {
		_ini_checked = true;
		CCFileClass file("LATGEN.INI");
		_ini_loaded = file.Is_Available() && _cached_ini.Load(file, false);
	}
	if (!_ini_loaded) {
		return;
	}
	CCINIClass const & ini = _cached_ini;
	char const * const theatre = Theaters[theater].Name;
	char fix_prefix[32];
	ini.Get_String("RampFixups", "Masks", "", fix_prefix, sizeof(fix_prefix));
	_FixPrefix = fix_prefix;
	_WantedFirstSet = ini.Get_Int(theatre, "FirstSet", -1);
	_WantedFirstTile = ini.Get_Int(theatre, "FirstTile", -1);

	int const count = ini.Entry_Count(theatre);
	for (int i = 0; i < count; i++) {
		char const * const entry = ini.Get_Entry(theatre, i);
		if (entry == nullptr || entry[0] < '0' || entry[0] > '9') {
			continue;
		}
		LatGenFamily family = {};
		ini.Get_String(theatre, entry, "", family.Section, sizeof(family.Section));
		if (family.Section[0] == '\0' || !ini.Is_Present(family.Section)) {
			DebugString("[LATGEN] %s: family %s has no section\n", theatre, family.Section);
			continue;
		}
		ini.Get_String(family.Section, "SetName", family.Section, family.SetName, sizeof(family.SetName));
		ini.Get_String(family.Section, "FileName", "lgen", family.FileName, sizeof(family.FileName));
		family.PlainSet = ini.Get_Int(family.Section, "Plain", -1);
		family.BaseSet = ini.Get_Int(family.Section, "Base", 0);
		family.StockSet = ini.Get_Int(family.Section, "Stock", -1);
		family.MixPercent = std::clamp(ini.Get_Int(family.Section, "Share", 35), 0, 100);
		family.SetNumber = -1;
		family.First = family.PlainTile = family.PlainPieces = family.BaseTile = family.BasePieces = family.StockTile = family.TemplateTile = -1;
		family.Slopes = ini.Get_Bool(family.Section, "Slopes", false);
		family.Count = LatGen::CASES;
		if (family.Slopes) {
			// A slope family lays its ground on all of each stock slope: no masks, no ground it meets.
			family.StockSet = -1;
			family.BaseSet = -1;
			family.Ready = true;
			DebugString("[LATGEN] %s: family %s plain set %d appends a set of slopes\n", theatre, family.Section, family.PlainSet);
			if (family.PlainSet < 0) {
				DebugString("[LATGEN] %s: family %s names no Plain= tile set and is left out\n", theatre, family.Section);
				continue;
			}
			_Families.push_back(family);
			continue;
		}

		char prefix[32];
		ini.Get_String(family.Section, "Masks", "alphlat", prefix, sizeof(prefix));
		int read = 0;
		std::memset(family.Masks, 0, sizeof(family.Masks));
		for (int y = 0; y < LatGen::TILE_H; y++) {
			for (int x = 0; x < LatGen::TILE_W; x++) {
				family.Masks[0].Family[x + y * LatGen::TILE_W] = LatGen::In_Diamond(x, y) ? 1 : 0;
			}
		}
		for (int c = 1; c < LatGen::CASES; c++) {
			read += Read_Mask(prefix, c, family.Masks[c]) ? 1 : 0;
		}
		family.Ready = (read == LatGen::CASES - 1);
		DebugString("[LATGEN] %s: family %s plain set %d base set %d %s, masks %s%02d..15: %d of 15 read\n", theatre, family.Section, family.PlainSet, family.BaseSet,
			family.StockSet >= 0 ? "varies a stock set" : "appends a set", prefix, 1, read);
		if (family.PlainSet < 0) {
			DebugString("[LATGEN] %s: family %s names no Plain= tile set and is left out\n", theatre, family.Section);
			continue;
		}
		_Families.push_back(family);
	}
}


int LatGen_Family_Count(void)
{
	return(int(_Families.size()));
}


LatGenFamily & LatGen_Family(int index)
{
	return(_Families[size_t(index)]);
}


int LatGen_Wanted_First_Set(void)
{
	return(_WantedFirstSet);
}


int LatGen_Wanted_First_Tile(void)
{
	return(_WantedFirstTile);
}


void LatGen_Set_Placeholders(int first, int count)
{
	_PlaceholderFirst = first;
	_PlaceholderCount = count;
}


int LatGen_Family_Of_Tile(int tile)
{
	for (size_t i = 0; i < _Families.size(); i++) {
		if (_Families[i].First >= 0 && tile >= _Families[i].First && tile < _Families[i].First + _Families[i].Count) {
			return(int(i));
		}
	}
	return(-1);
}


bool LatGen_Owns_Tile(int tile)
{
	if (_PlaceholderCount > 0 && tile >= _PlaceholderFirst && tile < _PlaceholderFirst + _PlaceholderCount) {
		return(true);
	}
	return(LatGen_Family_Of_Tile(tile) >= 0);
}


bool LatGen_Build_Tile(int tile, std::vector<uint8_t> & file)
{
	auto const cached = _BuiltTileCache.find(tile);
	if (cached != _BuiltTileCache.end()) {
		file = cached->second;
		return(true);
	}
	int const index = LatGen_Family_Of_Tile(tile);
	if (index < 0) {
		return(false);
	}
	LatGenFamily const & family = _Families[size_t(index)];
	int const piece = tile - family.First;
	if (family.Slopes) {
		// A stock slope's file with the new ground laid on all of its art, and the new ground's land type and radar colours.
		std::vector<uint8_t> const * const slope = Plain_File(family.TemplateTile + piece);
		std::vector<uint8_t> const * const plain = Plain_File(family.PlainTile);
		size_t const sr = slope != nullptr ? LatGen::Single_Record(slope->data(), slope->size()) : 0;
		size_t const pr = plain != nullptr ? LatGen::Single_Record(plain->data(), plain->size()) : 0;
		IsoTileRecord const * const record = sr != 0 ? reinterpret_cast<IsoTileRecord const *>(slope->data() + sr) : nullptr;
		if (record != nullptr && pr != 0 && size_t(sr) + Record_Bytes(record) <= slope->size()) {
			file = *slope;
			ArtBox box;
			Art_Box(record, box);
			Paint_Slope(record, box, nullptr, plain->data() + pr + LatGen::RECORD_HEADER, file.data() + sr);
			file[sr + LatGen::RECORD_TILE_TYPE] = (*plain)[pr + LatGen::RECORD_TILE_TYPE];
			for (int i = 0; i < 6; i++) {
				file[sr + LatGen::RECORD_LOW_COLOR + i] = (*plain)[pr + LatGen::RECORD_LOW_COLOR + i];
			}
			_BuiltTileCache.emplace(tile, file);
			return(true);
		}
		if (_Unbuilt.insert(tile).second) {
			DebugString("[LATGEN] %s: tile %d not built, the stock slope %d or the plain tile of set %d cannot be read or is not one cell\n", family.Section, tile, family.TemplateTile + piece, family.PlainSet);
		}
		return(false);
	}
	std::vector<uint8_t> const * const plain = Plain_File(family.PlainTile);
	std::vector<uint8_t> const * const base = Plain_File(family.BaseTile);
	// A family without its masks still loads: every piece shows the plain ground, and the log says why.
	if (plain != nullptr && base != nullptr && LatGen::Build_Piece(*plain, *base, family.Masks[family.Ready ? piece : 0], file)) {
		_BuiltTileCache.emplace(tile, file);
		return(true);
	}
	if (_Unbuilt.insert(tile).second) {
		DebugString("[LATGEN] %s: tile %d not built, the plain tile of set %d or %d cannot be read or is not one flat cell\n", family.Section, tile, family.PlainSet, family.BaseSet);
	}
	return(false);
}


bool LatGen_Same_Ground(LatGenFamily const & family, int neighbour)
{
	if (neighbour >= family.First && neighbour < family.First + family.Count) {
		return(true);
	}
	if (neighbour == family.PlainTile) {
		return(true);
	}
	// A placed slope of the same new ground.
	int const other = LatGen_Family_Of_Tile(neighbour);
	if (other >= 0 && _Families[size_t(other)].Slopes && _Families[size_t(other)].PlainTile == family.PlainTile) {
		return(true);
	}
	return(family.PlainPieces >= 0 && neighbour >= family.PlainPieces && neighbour < family.PlainPieces + LatGen::CASES);
}


bool LatGen_Joins(int tile, int plain)
{
	if (plain < 0) {
		return(false);
	}
	int const index = LatGen_Family_Of_Tile(tile);
	return(index >= 0 && (_Families[size_t(index)].PlainTile == plain || _Families[size_t(index)].BaseTile == plain));
}


IsoTileRecord const * LatGen_Mix_Record(int family_index, int piece_case, IsoTileRecord const * stock, bool * missed)
{
	if (family_index < 0 || family_index >= int(_Families.size()) || piece_case <= 0 || piece_case >= LatGen::CASES || stock == nullptr) {
		return(nullptr);
	}
	LatGenFamily const & family = _Families[size_t(family_index)];
	if (!family.Ready || stock->RampType != 0) {
		return(nullptr);
	}
	auto const key = std::make_tuple(family_index, piece_case, stock);
	auto const found = _MixRecords.find(key);
	if (found != _MixRecords.end()) {
		return(reinterpret_cast<IsoTileRecord const *>(found->second.get()));
	}
	if (missed != nullptr) {
		*missed = true;
		return(nullptr);
	}
	uint8_t const * const plain = Plain_Diamond(family.PlainTile);
	uint8_t const * const base = Plain_Diamond(family.BaseTile);
	std::unique_ptr<uint8_t[]> & slot = _MixRecords[key];
	if (plain == nullptr || base == nullptr) {
		return(nullptr);
	}
	slot = Copy_Record(stock);
	LatGen::Compose(plain, base, family.Masks[piece_case], slot.get() + LatGen::RECORD_HEADER);
	return(reinterpret_cast<IsoTileRecord const *>(slot.get()));
}


IsoTileRecord const * LatGen_Fixup_Record(IsoTileRecord const * ramp, int edges, IsoTileRecord const * const ground[LatGen::EDGE_COUNT])
{
	if (ramp == nullptr || edges <= 0 || edges >= LatGen::CASES || _FixPrefix.empty() || !LatGen::Ramp_Is_Corner(ramp->RampType)) {
		return(nullptr);
	}
	FixupKey const key(ramp, edges, (edges & 1) ? ground[0] : nullptr, (edges & 2) ? ground[1] : nullptr, (edges & 4) ? ground[2] : nullptr, (edges & 8) ? ground[3] : nullptr);
	auto const found = _FixupRecords.find(key);
	if (found != _FixupRecords.end()) {
		return(reinterpret_cast<IsoTileRecord const *>(found->second.get()));
	}
	std::unique_ptr<uint8_t[]> & slot = _FixupRecords[key];

	// The tile's art in the box the mask is drawn in: the diamond's box and the rows of raised art above it.
	int const type = ramp->RampType;
	ArtBox box;
	Art_Box(ramp, box);
	int const top = box.Top;
	int const rows = box.Rows;
	std::vector<uint32_t> const & where = box.Where;

	std::vector<uint8_t> const * const mask = Fix_Mask(type, edges, rows, box.Art.data());
	if (mask == nullptr) {
		return(nullptr);
	}
	slot = Copy_Record(ramp);
	uint8_t * const out = slot.get();
	for (int y = 0; y < rows; y++) {
		for (int x = 0; x < LatGen::TILE_W; x++) {
			size_t const i = size_t(x) + size_t(y) * size_t(LatGen::TILE_W);
			if ((*mask)[i] == 0 || where[i] == 0u) {
				continue;
			}
			float u = 0.0f;
			float v = 0.0f;
			LatGen::Ramp_Place(type, float(x) + 0.5f, float(y + top) + 1.0f, u, v);
			int const edge = LatGen::Nearest_Edge(edges, u, v);
			if (edge < 0 || ground[edge] == nullptr) {
				continue;
			}
			int fx = 0;
			int fy = 0;
			LatGen::Flat_Pixel(u, v, fx, fy);
			uint8_t const g = reinterpret_cast<uint8_t const *>(ground[edge])[LatGen::RECORD_HEADER + LatGen::Diamond_Index(fx, fy)];
			if (g != 0) {
				out[where[i]] = g;
			}
		}
	}
	return(reinterpret_cast<IsoTileRecord const *>(out));
}


bool LatGen_Has_Fixups(void)
{
	return(!_FixPrefix.empty());
}


namespace
{
	/*
	 * The diamond of variation `variation` of a one-cell flat tile (0: the tile itself; the plain tiles of the stock
	 * theatres have eight, Green01 and Green01a to Green01g), counted round when past the last, or null. The
	 * variations are drawn to meet each other at any edge, so neighbouring slopes may take different ones.
	 */
	uint8_t const * Plain_Variation_Diamond(int tile, int variation)
	{
		if (variation <= 0 || tile < 0 || tile >= IsometricTileTypes.Count() || IsometricTileTypes[tile] == nullptr) {
			return(Plain_Diamond(tile));
		}
		IsometricTileTypeClass const * const first = IsometricTileTypes[tile];
		int count = 1;
		for (IsometricTileTypeClass const * t = first->NextTileTypeInSet; t != nullptr && t != first && count < 64; t = t->NextTileTypeInSet) {
			count++;
		}
		int k = variation % count;
		IsometricTileTypeClass const * type = first;
		while (k-- > 0 && type->NextTileTypeInSet != nullptr) {
			type = type->NextTileTypeInSet;
		}
		if (type == first) {
			return(Plain_Diamond(tile));
		}
		IsoTileSet const * const set = static_cast<IsoTileSet const *>(type->Get_Image_Data());
		IsoTileRecord const * const record = (set != nullptr) ? set->Fetch_Record_Pointer(0) : nullptr;
		if (record == nullptr || record->RampType != 0) {
			return(Plain_Diamond(tile));
		}
		return(reinterpret_cast<uint8_t const *>(record) + LatGen::RECORD_HEADER);
	}
}


bool LatGen_Slope_Light(IsoTileRecord const * ramp, std::vector<uint8_t> & out, int & top, int & rows, int ref_tile)
{
	out.clear();
	top = 0;
	rows = 0;
	if (ramp == nullptr) {
		return(false);
	}
	uint8_t rgb[768];
	Palette_Rgb(rgb);
	int const ref_id = ref_tile >= 0 ? ref_tile : int(IsometricTileTypeClass::ClearTile);
	uint8_t const * const ref = Plain_Diamond(ref_id);
	int total = 0;
	int count = 0;
	for (int i = 0; ref != nullptr && i < LatGen::DIAMOND_BYTES; i++) {
		if (ref[i] != 0) {
			total += LatGen::Luma(rgb + ref[i] * 3);
			count++;
		}
	}
	if (count == 0) {
		return(false);
	}
	ArtBox box;
	Art_Box(ramp, box);
	std::vector<uint16_t> shade;
	LatGen::Slope_Shade(box.Rows, box.Art.data(), rgb, total / count, 3, shade);
	out.resize(shade.size());
	for (size_t i = 0; i < shade.size(); i++) {
		out[i] = uint8_t(std::min(255, (int(shade[i]) + 1) / 2));
	}
	top = box.Top;
	rows = box.Rows;
	return(true);
}


IsoTileRecord const * LatGen_Join_Record(IsoTileRecord const * piece, int ground, int edges, int variant)
{
	edges &= 15;
	if (piece == nullptr || edges == 0 || piece->RampType != 0) {
		return(nullptr);
	}
	variant = std::clamp(variant, 0, LatGen::SLOPE_VARIANTS - 1);
	auto const key = std::make_tuple(piece, ground, edges, variant);
	auto const found = _JoinRecords.find(key);
	if (found != _JoinRecords.end()) {
		return(reinterpret_cast<IsoTileRecord const *>(found->second.get()));
	}
	std::unique_ptr<uint8_t[]> & slot = _JoinRecords[key];
	uint8_t const * const diamond = Plain_Variation_Diamond(ground, variant * 2);
	if (diamond == nullptr) {
		return(nullptr);
	}
	// The piece's diamond as a 48 x 24 box, the ground let in from the joined edges with an irregular fringe, laid unlit (a flat cell).
	uint8_t const * const source = reinterpret_cast<uint8_t const *>(piece) + LatGen::RECORD_HEADER;
	std::vector<uint8_t> art(size_t(LatGen::TILE_W) * size_t(LatGen::TILE_H), uint8_t(0));
	for (int y = 0; y < LatGen::TILE_H; y++) {
		for (int x = 0; x < LatGen::TILE_W; x++) {
			int const at = LatGen::Diamond_Index(x, y);
			if (at >= 0) {
				art[size_t(x) + size_t(y) * size_t(LatGen::TILE_W)] = source[at];
			}
		}
	}
	std::vector<uint8_t> alpha;
	LatGen::Join_Alpha(edges, alpha);
	for (size_t i = 0; i < alpha.size(); i++) {
		if (art[i] == 0) {
			alpha[i] = 0;
		}
	}
	LatGen::Feather(LatGen::TILE_H, alpha, 977u + uint32_t(edges) * 13u + uint32_t(variant));
	uint8_t rgb[768];
	Palette_Rgb(rgb);
	bool used[256] = {};
	for (uint8_t a : art) {
		used[a] = true;
	}
	for (int i = 0; i < LatGen::DIAMOND_BYTES; i++) {
		used[diamond[i]] = true;
	}
	std::vector<uint8_t> candidates;
	for (int i = 1; i < 256; i++) {
		if (used[i]) {
			candidates.push_back(uint8_t(i));
		}
	}
	std::vector<uint16_t> shade(art.size(), uint16_t(256));
	std::vector<uint8_t> painted(art);
	LatGen::Lay_Ground_Soft(0, 0, LatGen::TILE_H, art.data(), alpha.data(), diamond, rgb, shade, candidates, uint32_t(variant), painted.data());
	slot = Copy_Record(piece);
	uint8_t * const out = slot.get() + LatGen::RECORD_HEADER;
	for (int y = 0; y < LatGen::TILE_H; y++) {
		for (int x = 0; x < LatGen::TILE_W; x++) {
			int const at = LatGen::Diamond_Index(x, y);
			uint8_t const p = painted[size_t(x) + size_t(y) * size_t(LatGen::TILE_W)];
			if (at >= 0 && p != 0) {
				out[at] = p;
			}
		}
	}
	return(reinterpret_cast<IsoTileRecord const *>(slot.get()));
}


void LatGen_Picture_Reset(void)
{
	_JoinRecords.clear();
	_MixRecords.clear();
	_FixupRecords.clear();
}


int LatGen_Export(char const * folder)
{
	if (folder == nullptr || _Theater == THEATER_NONE) {
		return(0);
	}
	std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
	std::string sections;
	std::string list;
	int first_set = -1;
	int first_tile = -1;
	char text[640];
	for (LatGenFamily const & family : _Families) {
		if (family.First < 0 || family.SetNumber < 0) {
			continue;
		}
		if (first_set < 0) {
			first_set = family.SetNumber;
			first_tile = family.First;
		}
		for (int piece = 0; piece < family.Count; piece++) {
			std::vector<uint8_t> bytes;
			if (LatGen_Build_Tile(family.First + piece, bytes)) {
				_snprintf(text, sizeof(text), "%s%02d.%s", family.FileName, piece + 1, Theaters[_Theater].Suffix);
				text[sizeof(text) - 1] = '\0';
				files.emplace_back(text, std::move(bytes));
			}
		}
		_snprintf(text, sizeof(text),
			"[TileSet%04d]\r\nSetName=%s\r\nFileName=%s\r\nTilesInSet=%d\r\nMorphable=%s\r\nAllowToPlace=yes\r\nAllowBurrowing=%s\r\nAllowTiberium=%s\r\nAllowBuilding=%s\r\n\r\n",
			family.SetNumber, family.SetName, family.FileName, family.Count, family.Morphable ? "true" : "false",
			family.AllowBurrowing ? "true" : "false", family.AllowTiberium ? "true" : "false", family.AllowBuilding ? "true" : "false");
		text[sizeof(text) - 1] = '\0';
		sections += text;
		if (family.Slopes) {
			_snprintf(text, sizeof(text), "set %d \"%s\": tiles %d to %d, files %s01.%s to %s%02d.%s. Tile N is stock slope N (ramp type N) laid with this ground: place it where that slope lies. It wins over the ground the game lays on stock slopes in its picture.\r\n",
				family.SetNumber, family.SetName, family.First, family.First + family.Count - 1, family.FileName, Theaters[_Theater].Suffix, family.FileName, family.Count, Theaters[_Theater].Suffix);
		} else {
			_snprintf(text, sizeof(text), "set %d \"%s\": tiles %d to %d, files %s01.%s to %s16.%s. Place tile 1 (%s01); the game picks pieces 2 to 16 from the four neighbours when the map loads.\r\n",
				family.SetNumber, family.SetName, family.First, family.First + family.Count - 1, family.FileName, Theaters[_Theater].Suffix, family.FileName, Theaters[_Theater].Suffix, family.FileName);
		}
		text[sizeof(text) - 1] = '\0';
		list += text;
	}
	if (files.empty()) {
		return(0);
	}
	_snprintf(text, sizeof(text),
		"; Generated ground sets of the %s theatre, written by the game from LATGEN.INI and its masks.\r\n"
		"; Add these sections at the end of the map editor's %s.ini and put the tile files beside this file where the\r\n"
		"; editor finds tile art. Before them the editor's file must hold tile sets 0 to %d with %d tiles in all, or the\r\n"
		"; tile numbers of a map will not agree with the game.\r\n\r\n",
		Theaters[_Theater].Name, Theaters[_Theater].Root, first_set - 1, first_tile);
	text[sizeof(text) - 1] = '\0';
	std::string const ini_text = std::string(text) + sections;
	_snprintf(text, sizeof(text), "%s_latgen.ini", Theaters[_Theater].Root);
	files.emplace_back(text, std::vector<uint8_t>(ini_text.begin(), ini_text.end()));
	_snprintf(text, sizeof(text), "%s_latgen.txt", Theaters[_Theater].Root);
	files.emplace_back(text, std::vector<uint8_t>(list.begin(), list.end()));

	// The stamp names what the folder holds, so an unchanged set is not written again.
	uint32_t hash = 2166136261u;
	for (auto const & file : files) {
		for (char c : file.first) {
			hash = (hash ^ uint8_t(c)) * 16777619u;
		}
		for (uint8_t b : file.second) {
			hash = (hash ^ b) * 16777619u;
		}
	}
	char stamp[32];
	_snprintf(stamp, sizeof(stamp), "%08X %d", unsigned(hash), int(files.size()));
	stamp[sizeof(stamp) - 1] = '\0';
	auto const exported = _ExportedFolderStamps.find(folder);
	if (exported != _ExportedFolderStamps.end() && exported->second == stamp) {
		return(0);
	}
	std::string const stamp_path = std::string(folder) + "/latgen.stamp";
	if (FILE * const in = fopen(stamp_path.c_str(), "rb")) {
		char have[32] = {};
		size_t const got = fread(have, 1, sizeof(have) - 1, in);
		fclose(in);
		if (got == strlen(stamp) && std::memcmp(have, stamp, got) == 0) {
			_ExportedFolderStamps[folder] = stamp;
			return(0);
		}
	}

	int written = 0;
	for (auto const & file : files) {
		std::string const path = std::string(folder) + "/" + file.first;
		if (FILE * const out = fopen(path.c_str(), "wb")) {
			written += fwrite(file.second.data(), 1, file.second.size(), out) == file.second.size() ? 1 : 0;
			fclose(out);
		}
	}
	if (written == int(files.size())) {
		if (FILE * const out = fopen(stamp_path.c_str(), "wb")) {
			fwrite(stamp, 1, strlen(stamp), out);
			fclose(out);
		}
		_ExportedFolderStamps[folder] = stamp;
	}
	DebugString("[LATGEN] editor export: %d of %d files written to %s\n", written, int(files.size()), folder);
	return(written);
}


void LatGen_Export_Editor_Files(void)
{
	if (_Theater == THEATER_NONE) {
		return;
	}
	bool appended = false;
	for (LatGenFamily const & family : _Families) {
		appended = appended || family.First >= 0;
	}
	if (!appended) {
		return;
	}
	CreateDirectoryA("Cache", NULL);
	CreateDirectoryA("Cache/LatGen", NULL);
	CreateDirectoryA("Cache/LatGen/editor", NULL);
	std::string const folder = std::string("Cache/LatGen/editor/") + Theaters[_Theater].Root;
	CreateDirectoryA(folder.c_str(), NULL);
	LatGen_Export(folder.c_str());
}
