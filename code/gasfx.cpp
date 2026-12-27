/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gasfx.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "_theater.h"
#include "cell.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "frameprof.h"
#include "gamedirs.h"
#include "gaspuff.h"
#include "gasvents.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gputerrain.h"
#include "hdterrain.h"
#include "ion.h"
#include "isotype.h"
#include "mechprint.h"
#include "renderinterp.h"
#include "scenario.h"
#include "spritefx.h"
#include "tactical.h"
#include "terrain.h"
#include "terrtype.h"
#include "viewdiag.h"
#include "win.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>


namespace
{
	constexpr double SEARCH_SECONDS = 1.5;		// Real seconds from one search of the view for colonies to the next,
	constexpr int SEARCH_MOVE = 80;				// or pixels the view moves before that,
	constexpr int SEARCH_JUMP = 800;			// and so many that all of it is searched at once.
	constexpr int SEARCH_CELLS = 120;			// Cells searched each frame while the view stands still,
	constexpr int SEARCH_CELLS_MOVED = 500;		// and while it moves.
	constexpr int SEARCH_MARGIN = 160;			// Pixels round the view in which colonies are found.
	constexpr int HIGHEST = 14 * 12;			// Pixels the highest ground lies above its place at level 0.
	constexpr int TIBERIUM_REACH = 5;			// Cells round a colony in which Tiberium hurries it,
	constexpr double TIBERIUM_SECONDS = 7.0;	// looked for this often,
	constexpr int TIBERIUM_LOOKS = 12;			// for so many colonies a frame.
	constexpr std::streamoff MOST_LIST_BYTES = 4 * 1024 * 1024;
	constexpr std::streamoff MOST_FRAME_BYTES = 32 * 1024 * 1024;
	constexpr int MOST_MOUTHS = 40000;
	constexpr int MOST_TURNS = 8;				// Of one colony looked back at.
	constexpr int MOST_FORMS = 8;				// Of the picture of a terrain object.
	constexpr GasPuff::Mouth VENT_MOUTH = { 0, 0.0f, 0.0f, 0.35f, 1.6f, 0.0f, -1.0f, 1.0f, 0, 0 };		// Of a vent whose own mouths are not listed.

	struct Picture
	{
		uint32_t Number = 0;
		std::vector<GasPuff::Mouth> Mouths;
	};

	struct Colony
	{
		uint32_t Key = 0;
		std::vector<GasPuff::Source> Mouths;
		unsigned Conditions = 0;		// In force now,
		unsigned Before = 0;			// and those until Changed.
		double Changed = -1.0e9;
		double NextLook = 0.0;			// For Tiberium.
		bool IsNearTiberium = false;
		bool IsKnown = false;
	};

	struct Vent
	{
		Cell At;
		GasPuff::Source Mouth;
	};

	struct Search			// The one going on, a few rows of cells each frame.
	{
		bool IsOn = false;
		Rect From = Rect(0, 0, 0, 0);
		int Row = 0;		// The next, x + y of its cells,
		int LastRow = 0;
		int Left = 0;		// and x - y of the first and the last cell of each.
		int Right = 0;
		std::unordered_map<uint64_t, Colony> Colonies;
		std::vector<Vent> Vents;
	};

	struct Cloud
	{
		GasPuff::Source const * From;
		GasPuff::Pose Look;
		float Seed;
		float Thick;
		float X, Y;			// Its middle in view pixels,
		float MouthX, MouthY;
		float Row;			// and the row of its place on the map at height level 0.
		float Far;
	};

	TheaterType _Theater = THEATER_NONE;				// Whose files are read.
	std::unordered_map<std::string, Picture> _Pictures;	// By name without the extension, in capitals.
	std::vector<uint8_t> _HasMouths;					// By tile type: one of its pictures may have mouths.
	std::vector<std::vector<Picture const *>> _Things;	// By terrain type and the form of its picture.
	bool _HasTiles = false;
	bool _HasThings = false;
	bool _WantsFrames = false;							// The theatre's rendered puffs are still to be read.
	bool _IsWindLeft = false;							// The frames blow to the right.

	std::unordered_map<uint64_t, Colony> _Colonies;		// In and round the view.
	std::vector<Vent> _Vents;
	Search _Search;
	bool _IsSearched = false;							// They have been looked for, with the map's corner here in a view of this size:
	Rect _SearchedFrom(0, 0, 0, 0);
	double _NextSearch = 0.0;
	std::vector<Cloud> _Clouds;
	unsigned _Weather = 0;


	std::string Capitals(std::string_view name)
	{
		std::string capitals(name);
		for (char & c : capitals) {
			c = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
		}
		return(capitals);
	}


	// The working folder's file wins over the data folder's, as with the pictures themselves.
	std::string Read_File(std::string const & path, std::streamoff most)
	{
		std::string const data = Data_Directory_Name();
		std::filesystem::path const places[2] = { path, std::filesystem::path(data) / path };
		std::string text;
		for (std::filesystem::path const & place : places) {
			std::ifstream file(place, std::ios::binary | std::ios::ate);
			std::streamoff const size = file ? static_cast<std::streamoff>(file.tellg()) : 0;
			if (size <= 0) {
				continue;
			}
			if (size > most) {
				DebugString("[GASFX] %s is too large and not used\n", path.c_str());
				break;
			}
			text.resize(static_cast<size_t>(size));
			file.seekg(0, std::ios::beg);
			if (!file.read(text.data(), size)) {
				text.clear();
			}
			break;
		}
		return(text);
	}


	void Read_Mouths(std::string const & path)
	{
		std::string const text = Read_File(path, MOST_LIST_BYTES);
		if (text.empty()) {
			return;
		}
		int mouths = 0;
		int bad = 0;
		std::string name;
		GasPuff::Mouth mouth;
		for (size_t at = 0; at < text.size() && mouths < MOST_MOUTHS; ) {
			size_t const end = std::min(text.find('\n', at), text.size());
			GasPuff::LineType const kind = GasPuff::Read_Line(std::string_view(text).substr(at, end - at), name, mouth);
			at = end + 1;
			if (kind == GasPuff::LINE_BAD) {
				++bad;
			} else if (kind == GasPuff::LINE_MOUTH) {
				Picture & picture = _Pictures[name];
				if (picture.Number == 0) {
					picture.Number = static_cast<uint32_t>(_Pictures.size());
				}
				picture.Mouths.push_back(mouth);
				++mouths;
			}
		}
		if (bad > 0) {
			DebugString("[GASFX] %s: %d mouths, %d lines not understood and skipped\n", path.c_str(), mouths, bad);
		} else {
			DebugString("[GASFX] %s: %d mouths\n", path.c_str(), mouths);
		}
	}


	std::string Folder(void)
	{
		return(std::string("HD\\Terrain\\") + Theaters[_Theater].Suffix + "\\");
	}


	/*
	 * Reads puff.hdp, four rendered puffs in the pack the terrain's pictures use: PUFF_A.PNW to PUFF_D.PNW, a slot for each frame, in three sizes.
	 * Without it, or when anything of it is missing, the shader makes the gas of noise.
	 */
	void Read_Frames(void)
	{
		constexpr int FRAME = GPU_CFX_GAS_FRAME_SIZE;
		std::vector<uint8_t> sizes[GPU_CFX_GAS_SIZES];
		std::string const path = Folder() + "puff.hdp";
		std::string const pack = Read_File(path, MOST_FRAME_BYTES);
		if (!pack.empty()) {
			for (int m = 0; m < GPU_CFX_GAS_SIZES; ++m) {
				sizes[m].assign(size_t(GPU_CFX_GAS_WIDTH >> m) * size_t(GPU_CFX_GAS_HEIGHT >> m) * 4u, 0);
			}
			std::vector<HdTerrain::HdpEntryRef> entries;
			HdTerrain::Parse_Hdp_Index(reinterpret_cast<uint8_t const *>(pack.data()), pack.size(), pack.size(), HdTerrain::HDP_VERSION_PACKED, entries);
			std::vector<char> frame(size_t(FRAME) * FRAME * 4u);
			int good = 0;
			for (HdTerrain::HdpEntryRef const & entry : entries) {
				int const puff = (std::strncmp(entry.Filename, "PUFF_", 5) == 0) ? entry.Filename[5] - 'A' : -1;
				if (puff < 0 || puff >= GPU_CFX_GAS_PUFFS || entry.Slot >= GPU_CFX_GAS_FRAMES || entry.W1x * HdTerrain::SCALE != FRAME || entry.H1x * HdTerrain::SCALE != FRAME) {
					continue;
				}
				size_t at = entry.DataOffset;
				bool is_good = true;
				for (int m = 0; m < 3 && is_good; ++m) {
					int const n = FRAME >> m;
					is_good = stbi_zlib_decode_buffer(frame.data(), n * n * 4, pack.data() + at, int(entry.MipBytes[m])) == n * n * 4;
					at += entry.MipBytes[m];
					size_t const row = size_t(GPU_CFX_GAS_WIDTH >> m) * 4u;
					size_t const left = size_t((puff % 2) * 8 + entry.Slot % 8) * n * 4u;
					size_t const top = size_t((puff / 2) * 6 + entry.Slot / 8) * n;
					for (int y = 0; y < n && is_good; ++y) {
						std::memcpy(sizes[m].data() + (top + y) * row + left, frame.data() + size_t(y) * n * 4u, size_t(n) * 4u);
					}
				}
				good += is_good;
			}
			if (good == GPU_CFX_GAS_PUFFS * GPU_CFX_GAS_FRAMES) {
				// The smallest size is not in the pack.
				int const width = GPU_CFX_GAS_WIDTH >> 3;
				uint8_t const * const from = sizes[2].data();
				for (size_t i = 0; i < sizes[3].size(); ++i) {
					size_t const y = i / 4u / width;
					size_t const at = (y * 2u * (width * 2u) + (i / 4u % width) * 2u) * 4u + i % 4u;
					sizes[3][i] = static_cast<uint8_t>((from[at] + from[at + 4u] + from[at + width * 8u] + from[at + width * 8u + 4u] + 2) / 4);
				}
			} else {
				DebugString("[GASFX] %s: only %d frames can be read, not used\n", path.c_str(), good);
				for (std::vector<uint8_t> & size : sizes) {
					size.clear();
				}
			}
		}
		GpuCfx_Set_Gas_Frames(sizes);
		_WantsFrames = GpuCfx_Has_Gas_Frames();
	}


	void Forget_Colonies(void)
	{
		_Colonies.clear();
		_Vents.clear();
		_Search = Search();
		_IsSearched = false;
	}


	void Load(void)
	{
		_Theater = LastTheater;
		Forget_Colonies();
		_Pictures.clear();
		_HasTiles = false;
		_HasThings = false;
		_HasMouths.clear();
		_Things.clear();
		if (_Theater < THEATER_FIRST || _Theater >= THEATER_COUNT) {
			return;
		}
		Read_Mouths(Folder() + "mouths.txt");
		Read_Mouths(Folder() + "mouths_things.txt");

		std::unordered_set<std::string> stems;
		for (auto const & picture : _Pictures) {
			stems.insert(picture.first.substr(0, picture.first.find('~')));
		}
		if (!stems.empty()) {
			_HasMouths.assign(IsometricTileTypes.Count(), 0);
			for (int i = 0; i < IsometricTileTypes.Count(); i++) {
				for (IsometricTileTypeClass const * tile = IsometricTileTypes[i]; tile != nullptr && _HasMouths[i] == 0; tile = tile->NextTileTypeInSet) {
					std::string_view const file(tile->Filename);
					_HasMouths[i] = stems.contains(Capitals(file.empty() ? std::string_view(tile->Name()) : file.substr(0, file.find('.'))));
				}
				_HasTiles = _HasTiles || _HasMouths[i] != 0;
			}
		}
		_Things.assign(TerrainTypes.Count(), std::vector<Picture const *>());
		for (int i = 0; i < TerrainTypes.Count(); i++) {
			std::string const type = Capitals(TerrainTypes[i]->Name());
			for (int form = 0; form < MOST_FORMS && stems.contains(type); ++form) {
				auto const picture = _Pictures.find(form == 0 ? type : type + '~' + char('A' + form));
				_Things[i].push_back((picture != _Pictures.end()) ? &picture->second : nullptr);
			}
			_HasThings = _HasThings || !_Things[i].empty() || TerrainTypes[i]->IsGasVent;
		}
		_WantsFrames = _HasTiles || _HasThings;
	}


	GasPuff::Source Source_Of(GasPuff::Mouth const & mouth, Cell const & cell, float x, float y, float level)
	{
		GasPuff::Source source;
		source.CellX = cell.X;
		source.CellY = cell.Y;
		source.X = x + mouth.X;
		source.Y = y + mouth.Y;
		source.Z = level + mouth.Height;
		source.Ground = level;
		source.Radius = mouth.Radius;
		source.WayX = mouth.WayX;
		source.WayY = mouth.WayY;
		source.Open = mouth.Open;
		source.Colour = mouth.Colour;
		return(source);
	}


	void Add(Picture const & picture, int colony_number, int from_x, int from_y, GasPuff::Source const & source)
	{
		uint64_t const id = (uint64_t(picture.Number) << 40) | (uint64_t(from_x & 0xFFFF) << 24) | (uint64_t(from_y & 0xFFFF) << 8) | uint64_t(colony_number & 0xFF);
		Colony & colony = _Search.Colonies[id];
		colony.Key = GasPuff::Colony_Key(from_x, from_y, colony_number);
		colony.Mouths.push_back(source);
	}


	void Search_Ground(Cell const & cell, CellClass const & ground)
	{
		int slot = 0;
		int block_x = 0;
		int block_y = 0;
		char const * const file = GpuTerrain_Cell_Picture(cell.X, cell.Y, &slot, &block_x, &block_y);
		if (file == nullptr) {
			return;
		}
		std::string_view const whole(file);
		auto const picture = _Pictures.find(Capitals(whole.substr(0, whole.find('.'))));
		if (picture == _Pictures.end()) {
			return;
		}
		for (GasPuff::Mouth const & mouth : picture->second.Mouths) {
			if (mouth.Slot == slot) {
				Add(picture->second, mouth.Colony, block_x, block_y, Source_Of(mouth, cell, float(cell.X), float(cell.Y), float(ground.Height)));
			}
		}
	}


	void Search_Thing(Cell const & cell, TerrainClass const & thing)
	{
		if (!thing.IsActive || thing.IsInLimbo || thing.Class == nullptr) {
			return;
		}
		size_t const type = static_cast<size_t>(thing.Class->HeapID);
		size_t const form = (type < _Things.size() && !_Things[type].empty()) ? static_cast<size_t>(thing.Shown_Form()) : 0;
		Picture const * const picture = (type < _Things.size() && form < _Things[type].size()) ? _Things[type][form] : nullptr;
		bool const is_vent = thing.Class->IsGasVent && GasVents::Settings().Damage > 0;
		if (picture == nullptr && !is_vent) {
			return;
		}
		// A wide one is in several cells, but stands in one.
		Coord const at = thing.Get_Coord();
		if (at.As_Cell() != cell) {
			return;
		}
		float const x = float(at.X) / CELL_LEPTON;
		float const y = float(at.Y) / CELL_LEPTON;
		float const level = float(at.Z) / LEVEL_LEPTON_H;
		if (is_vent) {
			GasPuff::Mouth mouth = VENT_MOUTH;
			if (picture != nullptr) {
				mouth = *std::max_element(picture->Mouths.begin(), picture->Mouths.end(),
					[](GasPuff::Mouth const & a, GasPuff::Mouth const & b) { return(a.Radius < b.Radius); });
				mouth.Radius = std::clamp(mouth.Radius, 1.2f, 2.0f);
			}
			_Search.Vents.push_back({ cell, Source_Of(mouth, cell, x, y, level) });
			return;
		}
		for (GasPuff::Mouth const & mouth : picture->Mouths) {
			Add(*picture, mouth.Colony, cell.X, cell.Y, Source_Of(mouth, cell, x, y, level));
		}
	}


	void Begin_Search(Point2D const & corner)
	{
		// The middle of cell (x, y) lies (x - y) * 24 and (x + y + 1) * 12 pixels from the corner of the map, less its height.
		_Search.IsOn = true;
		_Search.From = Rect(corner.X, corner.Y, TacticalRect.Width, TacticalRect.Height);
		_Search.Left = (-SEARCH_MARGIN - corner.X) / 24 - 1;
		_Search.Right = (TacticalRect.Width + SEARCH_MARGIN - corner.X) / 24 + 1;
		_Search.Row = (-SEARCH_MARGIN - corner.Y) / 12 - 2;
		_Search.LastRow = (TacticalRect.Height + SEARCH_MARGIN + HIGHEST - corner.Y) / 12 + 1;
		_Search.Colonies.clear();
		_Search.Vents.clear();
	}


	// What it found takes the place of what was known; a colony found again goes on as it was.
	void End_Search(double wall)
	{
		for (auto & entry : _Search.Colonies) {
			GasPuff::Settle(entry.second.Mouths);
			auto const known = _Colonies.find(entry.first);
			if (known != _Colonies.end()) {
				known->second.Mouths.swap(entry.second.Mouths);
				entry.second = std::move(known->second);
			}
		}
		_Colonies.swap(_Search.Colonies);
		_Vents.swap(_Search.Vents);
		_Search.IsOn = false;
		_IsSearched = true;
		_SearchedFrom = _Search.From;
		_NextSearch = wall + SEARCH_SECONDS;
	}


	void Search_Cells(int count, double wall)
	{
		int const in_row = (_Search.Right - _Search.Left) / 2 + 1;
		for (int rows = std::max(count / in_row, 1); rows > 0 && _Search.Row <= _Search.LastRow; --rows, ++_Search.Row) {
			for (int across = _Search.Left + ((_Search.Left ^ _Search.Row) & 1); across <= _Search.Right; across += 2) {
				Cell const cell((_Search.Row + across) / 2, (_Search.Row - across) / 2);
				if (!Map.In_Radar(cell)) {
					continue;
				}
				CellClass const & ground = Map[cell];
				size_t const type = static_cast<size_t>(ground.ITType);
				if (type < _HasMouths.size() && _HasMouths[type] != 0) {
					Search_Ground(cell, ground);
				}
				for (ObjectClass const * object = _HasThings ? ground.Cell_Occupier() : nullptr; object != nullptr; object = object->Next) {
					if (object->RTTI == RTTI_TERRAIN) {
						Search_Thing(cell, *static_cast<TerrainClass const *>(object));
					}
				}
			}
		}
		if (_Search.Row > _Search.LastRow) {
			End_Search(wall);
		}
	}


	/*
	 * Keeps the list of colonies in and round the view: slowly while it stands still, faster while it moves, and all of it at once when it has jumped.
	 * Returns with whether it searched.
	 */
	bool Look_Round(Point2D const & corner)
	{
		double const wall = RenderInterp::Wall_Seconds();
		int const moved = std::max({ std::abs(corner.X - _SearchedFrom.X), std::abs(corner.Y - _SearchedFrom.Y),
			std::abs(TacticalRect.Width - _SearchedFrom.Width), std::abs(TacticalRect.Height - _SearchedFrom.Height) });
		if (!_IsSearched || moved > SEARCH_JUMP) {
			Begin_Search(corner);
			Search_Cells(INT_MAX, wall);
			return(true);
		}
		if (!_Search.IsOn) {
			if (moved <= SEARCH_MOVE && wall < _NextSearch && wall > _NextSearch - 2.0 * SEARCH_SECONDS) {
				return(false);
			}
			Begin_Search(corner);
		}
		Search_Cells(moved > SEARCH_MOVE ? SEARCH_CELLS_MOVED : SEARCH_CELLS, wall);
		return(true);
	}


	bool Is_Tiberium_Near(GasPuff::Source const & source)
	{
		for (int y = -TIBERIUM_REACH; y <= TIBERIUM_REACH; y += 2) {
			for (int x = -TIBERIUM_REACH; x <= TIBERIUM_REACH; x += 2) {
				Cell const cell(source.CellX + x, source.CellY + y);
				if (Map.In_Radar(cell) && Map[cell].Tiberium_Type_Here() != TIBERIUM_NONE) {
					return(true);
				}
			}
		}
		return(false);
	}


	// The rule the other effects show by: inside the map, not under shroud and not in the fog of war.
	bool Is_Seen(GasPuff::Source const & source)
	{
		Cell const cell(source.CellX, source.CellY);
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		if (Debug_Map || Debug_Unshroud) {
			return(true);
		}
		Coord const at(cell, static_cast<int>(source.Ground * LEVEL_LEPTON_H + 0.5f));
		if (MainWindow && (!Map.In_Local_Radar(cell, true) || Map.Is_Shrouded_Apparent(at))) {
			return(false);
		}
		return(Scen == nullptr || !Scen->Special.IsFogOfWar || !Map.Is_Fogged_Apparent(at));
	}


	// Night, storm and rain, each of which has to turn clearly before the colonies follow.
	void Judge_Weather(float night)
	{
		float wet = 0.0f;
		float rain = 0.0f;
		float snow = 0.0f;
		float dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, rain, snow, dust);
		auto const judge = [](unsigned condition, float value, float off, float on) {
			if (value > on) {
				_Weather |= condition;
			} else if (value < off) {
				_Weather &= ~condition;
			}
		};
		judge(GasPuff::CONDITION_NIGHT, night, 0.45f, 0.55f);
		judge(GasPuff::CONDITION_ION_STORM, IonStormClass::Render_Ion_Storm(), 0.20f, 0.35f);
		judge(GasPuff::CONDITION_HEAVY_RAIN, rain, 0.45f, 0.60f);
	}


	struct Scene			// What all puffs of a frame share.
	{
		Point2D Corner;		// Of the map, in view pixels.
		float WindX, WindY;
	};


	void Puff_Out(Scene const & scene, GasPuff::Source const & source, GasPuff::Puff const & puff, float age, float thick)
	{
		if (age < 0.0f || age >= puff.Life || !Is_Seen(source)) {
			return;
		}
		Cloud cloud;
		cloud.From = &source;
		cloud.Look = GasPuff::Pose_Of(puff, source.Radius, age, source.WayX, source.WayY, scene.WindX, scene.WindY);
		cloud.Seed = puff.Seed;
		cloud.Thick = thick * source.Thick;
		cloud.Row = scene.Corner.Y + (source.X + source.Y) * 12.0f;
		cloud.MouthX = scene.Corner.X + (source.X - source.Y) * 24.0f;
		cloud.MouthY = cloud.Row - source.Z * 12.0f;
		cloud.X = cloud.MouthX + cloud.Look.X;
		cloud.Y = cloud.MouthY + cloud.Look.Y;
		float const reach = cloud.Look.Radius * 1.5f;
		if (cloud.X < -reach || cloud.Y < -reach || cloud.X > TacticalRect.Width + reach || cloud.Y > TacticalRect.Height + reach) {
			return;
		}
		cloud.Far = std::hypot(cloud.X - TacticalRect.Width * 0.5f, cloud.Y - TacticalRect.Height * 0.5f);
		_Clouds.push_back(cloud);
	}


	/*
	 * The turns of a colony whose gas is still about. Those that began before the conditions changed keep to the old ones, so nothing in the air
	 * jumps when night falls.
	 */
	void Colony_Out(Scene const & scene, Colony const & colony, double now)
	{
		auto const turns = [&](unsigned conditions, double from, double until) {
			float const haste = GasPuff::Haste(conditions) * static_cast<float>(Viewdiag_Gas_Haste());
			for (int back = 0; back < MOST_TURNS; ++back) {
				GasPuff::Turn const turn = GasPuff::Turn_Before(colony.Key, until, haste, back);
				if (turn.Start < from || now - turn.Start >= GasPuffLook::LONGEST) {
					break;
				}
				if (!turn.IsAwake) {
					continue;
				}
				uint32_t const key = GasPuff::Turn_Key(colony.Key, turn.Number);
				int const mouths = GasPuff::Mouths_Of_Turn(key, static_cast<int>(colony.Mouths.size()));
				for (int i = 0; i < mouths; ++i) {
					GasPuff::Source const & source = colony.Mouths[i];
					float const age = static_cast<float>(now - turn.Start) - GasPuff::Delay(key, i);
					Puff_Out(scene, source, GasPuff::Puff_Of(key, i, source.Radius), age, GasPuffLook::THICK);
				}
			}
		};
		turns(colony.Conditions, colony.Changed, now);
		if (now - colony.Changed < GasPuffLook::LONGEST) {
			turns(colony.Before, -1.0e9, colony.Changed);
		}
	}


	void Vent_Out(Scene const & scene, Vent const & vent)
	{
		int const since = GasVent::Since_Puff(Frame, vent.At.X, vent.At.Y, GasVents::Settings().Rate);
		if (since < 0) {
			return;
		}
		uint32_t const key = GasPuff::Turn_Key(GasPuff::Colony_Key(vent.At.X, vent.At.Y, 255), Frame - since);
		float const age = static_cast<float>(since - RenderInterp::Behind()) / GasVent::FRAMES_PER_SECOND;
		Puff_Out(scene, vent.Mouth, GasPuff::Vent_Puff_Of(key, vent.Mouth.Radius), age, GasPuffLook::VENT_THICK);
	}


	void Record(Cloud const & cloud, float const shade[3], float night, bool has_frames)
	{
		GasPuff::Pose const & look = cloud.Look;
		GasPuff::Source const & from = *cloud.From;
		float const half = has_frames ? 1.28f * look.Radius : 1.35f * look.Radius * std::sqrt(look.Stretch);
		float const turn = std::atan2(from.WayY, from.WayX) / 6.2831853f;
		float const strength = night * std::min(Dev_Look(DEVLOOK_WEATHER), 1.0f);
		float const glow = std::clamp(look.Glow * strength * (0.5f + 0.5f * from.Open), 0.0f, 1.0f);
		float const motes = std::floor(std::clamp(look.Motes * strength, 0.0f, 1.0f) * 15.0f + 0.5f);
		GpuCfxShape s;
		s.List = GPU_CFX_LIGHT;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_GAS_RAG;
		s.Seed = cloud.Seed;
		s.Age = look.Torn;
		s.Time = float(from.Colour) + 0.005f + 0.985f * glow;
		s.R = GasPuffLook::GAS[0] * shade[0];
		s.G = GasPuffLook::GAS[1] * shade[1];
		s.B = GasPuffLook::GAS[2] * shade[2];
		s.A = (has_frames ? look.Body : look.Thick) * cloud.Thick * NightShade::Alpha(NightShade::Luma(shade));
		s.P[0] = half;
		s.P[1] = motes + 0.002f + 0.996f * (has_frames ? look.Frame : turn - std::floor(turn));
		s.P[2] = has_frames ? 8.5f + std::floor(cloud.Seed * 3.999f) + (_IsWindLeft ? 4.0f : 0.0f) : look.Stretch;
		s.P[3] = (cloud.MouthX - cloud.X) / half;
		s.P[4] = (cloud.MouthY - cloud.Y) / half;
		// All of it lies as deep in the picture as its mouth, a little in front of the wall that is in.
		float const deep = -cloud.Row - 4.0f - 0.6f * look.Radius;
		GpuCfx_Box_Depths(s, cloud.X, cloud.Y, half, half, cloud.Y - half + deep, cloud.Y + half + deep);
	}
}


void GasFX::Draw(void)
{
	if (TacticalMap == nullptr || Options.DetailLevel == 0 || Dev_Look(DEVLOOK_WEATHER) <= 0.0f || !SpriteFx_Active() || !GpuCfx_Recording()
		|| (Viewdiag_Effects_Off() & VIEWDIAG_OFF_PUFFS) != 0) {
		return;
	}
	if (_Theater != LastTheater) {
		Load();
	}
	if (!_HasTiles && !_HasThings) {
		return;
	}
	// The card may have been set up anew since they were read.
	if (_WantsFrames && !GpuCfx_Has_Gas_Frames()) {
		Read_Frames();
	}
	auto const began = FrameProf::Now();
	Scene scene = { Point2D(0, 0), 0.0f, 0.0f };
	TacticalMap->Coord_To_Pixel(Coord(0, 0, 0), scene.Corner);
	bool const is_search = Look_Round(scene.Corner);

	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	Judge_Weather(night);
	float east = 1.0f;
	float north = 0.0f;
	IonStormClass::Render_Wind(east, north);
	float const wind = 0.75f + 1.5f * IonStormClass::Render_Wind_Storm();
	scene.WindX = (east + north) * wind;
	scene.WindY = (east - north) * 0.5f * wind;
	_IsWindLeft = scene.WindX < (_IsWindLeft ? 0.2f : -0.2f);

	double const now = RenderInterp::Game_Seconds();
	int looks = TIBERIUM_LOOKS;
	_Clouds.clear();
	for (auto & entry : _Colonies) {
		Colony & colony = entry.second;
		if (!colony.IsKnown || (looks > 0 && (now >= colony.NextLook || now < colony.NextLook - 2.0 * TIBERIUM_SECONDS))) {
			--looks;
			colony.IsNearTiberium = Is_Tiberium_Near(colony.Mouths.front());
			colony.NextLook = now + TIBERIUM_SECONDS * (0.8 + 0.4 * GasPuff::Unit(colony.Key, 41u));
			if (!colony.IsKnown) {
				colony.IsKnown = true;
				colony.Conditions = _Weather | (colony.IsNearTiberium ? GasPuff::CONDITION_TIBERIUM : 0u);
			}
		}
		unsigned const conditions = _Weather | (colony.IsNearTiberium ? GasPuff::CONDITION_TIBERIUM : 0u);
		if (conditions != colony.Conditions) {
			colony.Before = colony.Conditions;
			colony.Conditions = conditions;
			colony.Changed = now;
		}
		Colony_Out(scene, colony, now);
	}
	if (GasVents::Settings().Damage > 0) {
		for (Vent const & vent : _Vents) {
			Vent_Out(scene, vent);
		}
	}

	if (_Clouds.size() > size_t(GasPuffLook::MOST)) {
		std::nth_element(_Clouds.begin(), _Clouds.begin() + GasPuffLook::MOST, _Clouds.end(), [](Cloud const & a, Cloud const & b) { return(a.Far < b.Far); });
		_Clouds.resize(GasPuffLook::MOST);
	}
	std::sort(_Clouds.begin(), _Clouds.end(), [](Cloud const & a, Cloud const & b) { return(a.Row != b.Row ? a.Row < b.Row : a.Seed < b.Seed); });
	for (Cloud & cloud : _Clouds) {
		float others = 0.0f;
		for (Cloud const & other : _Clouds) {
			if (&other != &cloud) {
				others += GasPuff::Overlap(std::hypot(other.X - cloud.X, other.Y - cloud.Y), cloud.Look.Radius, other.Look.Radius) * other.Look.Body;
			}
		}
		cloud.Thick *= GasPuff::Share(others);
	}

	float tint[3] = { 1.0f, 1.0f, 1.0f };
	float shade[3] = { 1.0f, 1.0f, 1.0f };
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	bool const has_frames = GpuCfx_Has_Gas_Frames();
	for (Cloud const & cloud : _Clouds) {
		if (!GpuCfx_Can_Record(1)) {
			break;
		}
		Record(cloud, shade, night, has_frames);
	}

	if (Viewdiag_Gas_Log()) {
		static double _SearchUs = 0.0;
		static double _DrawUs = 0.0;
		static double _MostUs = 0.0;
		static int _Searches = 0;
		static int _Draws = 0;
		double const spent = FrameProf::Ms_Since(began) * 1000.0;
		_MostUs = std::max(_MostUs, spent);
		(is_search ? _SearchUs : _DrawUs) += spent;
		++(is_search ? _Searches : _Draws);
		if (_Searches + _Draws >= 60 && _Searches > 0 && _Draws > 0) {
			std::string places;
			for (auto const & entry : _Colonies) {
				GasPuff::Source const & first = entry.second.Mouths.front();
				if (first.Thick >= 1.0f && places.size() < 180) {
					places += ' ' + std::to_string(first.CellX) + ':' + std::to_string(first.CellY) + '/' + std::to_string(entry.second.Mouths.size());
				}
			}
			DebugString("[GASFX] frame %d: %d colonies, %d vents, %d puffs, %.1f us a frame, %.1f us with a search (%d in %d), %.1f us at most; cell/mouths%s\n", Frame,
				int(_Colonies.size()), int(_Vents.size()), int(_Clouds.size()), _DrawUs / _Draws, _SearchUs / _Searches, _Searches, _Draws + _Searches, _MostUs, places.c_str());
			_SearchUs = _DrawUs = _MostUs = 0.0;
			_Searches = _Draws = 0;
		}
	}
}


void GasFX::Clear(void)
{
	_Theater = THEATER_NONE;
	_Pictures.clear();
	_HasMouths.clear();
	_Things.clear();
	_HasTiles = false;
	_HasThings = false;
	Forget_Colonies();
	_Clouds.clear();
	_Weather = 0;
}
