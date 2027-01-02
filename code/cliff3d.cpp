/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * The walls between high and low ground as models (cliff3d.h): what the cells ask for, the bodies the parts are put together to, and their
 * drawing. A 4K picture at the farthest zoom holds some five hundred parts, so those of 8 x 8 cells become one body on the loader's
 * thread: about a hundred of them, drawn as the mouths of the tunnels are.
 */

#include "always.h"

#include "cliff3d.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "atmosphere.h"
#include "building3d.h"
#include "cliffkit.h"
#include "damagefx.h"
#include "daylift.h"
#include "dbgprint.h"
#include "draw.h"
#include "gamedirs.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "map.h"
#include "meshclip.h"
#include "options.h"
#include "goptions.h"
#include "ramp.hh"
#include "scenario.h"
#include "shroudfx.h"
#include "tactical.h"
#include "terrtype.h"
#include "theater.h"
#include "treemesh.h"
#include "tunnel3d.h"
#include "tunnelset.h"
#include "tibflora.h"
#include "observerzoom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <span>
#include <tuple>
#include <vector>

namespace {

	using CliffKit::Part;

	enum StyleType {
		STYLE_WALL, STYLE_TERRACE, STYLE_LATTICE, STYLE_PALE, STYLE_WOODS, STYLE_GROWTH,
		STYLE_RETAIN, STYLE_COAST, STYLE_CRYSTAL, STYLE_BANK, STYLE_BLUFF, STYLE_COUNT
	};
	static_assert(STYLE_COUNT <= CliffKit::STYLES_MAX);
	char const * const _StyleNames[STYLE_COUNT] = {
		"WALL", "TERR", "LATT", "PALE", "WOODS", "GROW", "RETAIN", "COAST", "CRYST", "BANK", "BLUFF"
	};

	struct Region
	{
		char const * Name;
		char const * Folder;
	};

	uint8_t Cliff_Geo_Of(Region const & region, int style)
	{
		if (!region.Name) return CLIFF_GEO_GRANITE;
		if (std::strcmp(region.Name, "TEM") == 0) return CLIFF_GEO_GRANITE;
		if (std::strcmp(region.Name, "DES") == 0) return CLIFF_GEO_SANDSTONE;
		if (std::strcmp(region.Name, "MUT") == 0) return CLIFF_GEO_VITRIFIED;
		if (std::strcmp(region.Name, "SNO") == 0) return CLIFF_GEO_ALPINE_SNOW;
		if (std::strcmp(region.Name, "TAI") == 0) return CLIFF_GEO_TAIGA_SHIELD;
		if (std::strcmp(region.Name, "BAD") == 0) {
			return (style == STYLE_PALE) ? CLIFF_GEO_PAINTED_BAD : CLIFF_GEO_SANDSTONE;
		}
		if (std::strcmp(region.Name, "PNW") == 0) return CLIFF_GEO_PNW_MOSS;
		if (std::strcmp(region.Name, "TKY") == 0) {
			if (style == STYLE_BLUFF || style == STYLE_GROWTH || style == STYLE_CRYSTAL) return CLIFF_GEO_TKY_KANTO;
			if (style == STYLE_WOODS) return CLIFF_GEO_TKY_OKUTAMA;
		}
		return CLIFF_GEO_GRANITE;
	}

	bool Is_Bad_Band(Region const & region, int style)
	{
		return style == STYLE_PALE && region.Name && std::strcmp(region.Name, "BAD") == 0;
	}

	bool Is_Steep_Natural(Region const & region, int style)
	{
		return style == STYLE_WALL || style == STYLE_BLUFF || style == STYLE_CRYSTAL || Is_Bad_Band(region, style);
	}

	bool Is_Wide_Slope(Region const & region, int style)
	{
		return style == STYLE_TERRACE || style == STYLE_LATTICE
			|| (style == STYLE_PALE && !Is_Bad_Band(region, style))
			|| style == STYLE_WOODS || style == STYLE_GROWTH;
	}

	int Natural_Profile_Class(Region const & region, int style, bool has_crags)
	{
		if (!has_crags || style == STYLE_BANK || style == STYLE_RETAIN) return -1;
		if (Is_Steep_Natural(region, style)) return 0;	// WALL, BLUFF, CRYST, BAD/PALE
		if (Is_Wide_Slope(region, style)) return 1;		// TERR, LATT, PALE(non-BAD), WOODS, GROW
		if (style == STYLE_COAST) return 2;
		return -1;
	}

	Region Current_Region()
	{
		int const env = IonStormClass::Render_Env();
		switch (Scen->Theater) {
			case THEATER_TOKYO: return { "TKY", "TKY" };
			case THEATER_PACIFICNW: return { "PNW", "PNW" };
			case THEATER_BADLANDS: return { "BAD", "BAD" };
			case THEATER_SNOW:
				if (env == Atmosphere::ENV_TAIGA) return { "TAI", "SNO\\Env\\taiga" };
				return { "SNO", "SNO" };
			case THEATER_TEMPERATE:
				if (env == Atmosphere::ENV_DESERT) return { "DES", "TEM\\Env\\desert" };
				if (env == Atmosphere::ENV_MUTATED) return { "MUT", "TEM\\Env\\mutated" };
				return { "TEM", "TEM" };
			default: return { nullptr, nullptr };
		}
	}

	Region _Region = {};

	int Slope_Style(HalfCliff::SlopeKind kind)
	{
		switch (kind) {
			case HalfCliff::SlopeKind::ROCK: return STYLE_TERRACE;
			case HalfCliff::SlopeKind::GRAVEL: return STYLE_LATTICE;
			case HalfCliff::SlopeKind::PALE_GRAVEL: return STYLE_PALE;
			case HalfCliff::SlopeKind::FOREST: return STYLE_WOODS;
			case HalfCliff::SlopeKind::GROWTH: return STYLE_GROWTH;
			default: return -1;
		}
	}

	int const CHUNK = 8;							// Cells a side of what is put together to one body.
	int const NEARER = 3;							// Rows a wall is nearer than the ground straight under it, so that its coping lies on the hill.
	int const SCAN_ROWS = 2;						// Rows of cells looked over again each picture, for a wall where there was none.
	int const WATCH_ROUND = 4;						// The cells of the walls themselves are all looked at in so many pictures.
	int const ROOM_WANTED = 128;					// Fewer places than this left among the picture's models, and the walls stay pictures.
	int const GROUND_REACH = 4;						// How far away the ground of a wall's cell may be taken from.
	int const VIEW_MARGIN = 256;					// Bodies so far from the view are made ready before they are seen, tactical pixels.
	float const CELL_SIDE = 33.941125f;				// Mesh units: 24 pixels along each axis of the view.
	float const LEVEL_H = 13.856406f;				// Mesh units per elevation level (CELL_SIDE / sqrt(6)).
	float const SHADE_LIFT = 0.17f;					// The faces to the lower right take their light as if turned so far to the sun: the pictures beside them are lit softer.
	float const ROWS_OUT = 0.35355339f;				// Rows of the ground to a mesh unit away from the edge.

	// The parts of all styles, as they were read. Never changed after that, so the loader's threads may use it.
	struct BankSet
	{
		int Further;
		char const * Name;
		int Count;
	};

	constexpr BankSet BANKS[] = {
		{ HalfCliff::FURTHER_CREEKS, "CREEK", 36 },
		{ HalfCliff::FURTHER_SEA_WALLS, "SEAWL", 56 },
		{ HalfCliff::FURTHER_SEA_PATHS, "SEAPT", 56 }
	};
	constexpr int BANK_STRIDE = 56;

	struct KitParts
	{
		static constexpr int CORNER_ALTS = 3;		// Optional I2..I4, O2..O4 corner variants (total 4 per corner type).
		static constexpr int RIM_ALTS = 3;			// Optional B2..B4 sculpted rear-rim variants (total 4).
		CliffKit::Stock Stock;
		GpuMeshMade Parts[STYLE_COUNT][2][CliffKit::PART_COUNT];
		GpuMeshMade Relief[STYLE_COUNT][2][CliffKit::RUN_PARTS + CliffKit::CRAG_PARTS];
		GpuMeshMade CornerI[STYLE_COUNT][2][CORNER_ALTS];
		GpuMeshMade CornerO[STYLE_COUNT][2][CORNER_ALTS];
		GpuMeshMade RimB[STYLE_COUNT][2][RIM_ALTS];
		uint8_t CornerICount[STYLE_COUNT][2] = {};
		uint8_t CornerOCount[STYLE_COUNT][2] = {};
		uint8_t RimBCount[STYLE_COUNT][2] = {};
		GpuMeshMade Banks[std::size(BANKS) * BANK_STRIDE];
		bool HasBanks = false;
		GpuMeshMade TunnelSides;

		int Corner_Variant(Part const & part) const
		{
			if (part.Style == STYLE_BANK) return 0;
			int const row = CliffKit::Stock::Row(part.High);
			if (part.Type == CliffKit::PART_I && CornerICount[part.Style][row] > 0) {
				uint32_t h = (uint32_t(part.X) * 0x9E3779B1u) ^ (uint32_t(part.Y) * 0x85EBCA77u) ^ (uint32_t(part.Turn + 7) * 0xC2B2AE3Du);
				h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
				return int(h % uint32_t(CornerICount[part.Style][row] + 1u));
			}
			if (part.Type == CliffKit::PART_O && CornerOCount[part.Style][row] > 0) {
				uint32_t h = (uint32_t(part.X) * 0x9E3779B1u) ^ (uint32_t(part.Y) * 0x85EBCA77u) ^ (uint32_t(part.Turn + 11) * 0x27D4EB2Fu);
				h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
				return int(h % uint32_t(CornerOCount[part.Style][row] + 1u));
			}
			if (part.Type == CliffKit::PART_B && RimBCount[part.Style][row] > 0) {
				uint32_t h = (uint32_t(part.X) * 0x9E3779B1u) ^ (uint32_t(part.Y) * 0x85EBCA77u) ^ (uint32_t(part.Turn + 19) * 0x9E3779B1u);
				h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
				return int(h % uint32_t(RimBCount[part.Style][row] + 1u));
			}
			return 0;
		}

		GpuMeshMade const & Get(Part const & part) const
		{
			if (part.Relief) {
				uint8_t const slot = (part.Flags & CliffKit::FLAG_MIRROR) ? CliffKit::Mirrored_Relief(part.Relief) : part.Relief;
				return Relief[part.Style][CliffKit::Stock::Row(part.High)][slot - 1];
			}
			if (part.Style == STYLE_BANK) return Banks[part.Type];
			int const row = CliffKit::Stock::Row(part.High);
			int const cv = Corner_Variant(part);
			if (cv > 0) {
				if (part.Type == CliffKit::PART_I) return CornerI[part.Style][row][cv - 1];
				if (part.Type == CliffKit::PART_O) return CornerO[part.Style][row][cv - 1];
				if (part.Type == CliffKit::PART_B) return RimB[part.Style][row][cv - 1];
			}
			return Parts[part.Style][row][part.Type];
		}
	};

	struct BodyClass
	{
		int Style = 0;
		int Level = 0;								// Of the ground its parts stand on.
		Cell Anchor;								// Its origin is the middle of this cell.
		int High = CliffKit::FULL;
		bool IsRim = false;
		bool Wet = false;
		std::vector<Part> Parts;
		std::vector<Cell> Lit;						// The cells whose light it takes the mean of.
		int Box[4] = {};							// About its origin, tactical pixels.
		char Wanted[24] = {};						// The body as the map asks for it now,
		char Shown[24] = {};						// and the one that is there: the last one, until the new one is made.
		std::function<void (GpuMeshMade &)> Make;
	};
	typedef std::tuple<int, int, int, int, int, bool> BodyKey;

	/*
	 * How the depth of a front leans (gpumesh.h, UprightRise and UprightTo). Its foot stands far out in the low cell, where the overhang of a
	 * machine before it reaches as well; so it counts as standing at the edge, as the pictures of the walls do. At the foot itself it cannot
	 * lie farther than the ground its pixel would show. From Rise to To it is all of Rise farther, and at the top nothing.
	 */
	struct Lean
	{
		float Rise = 0.0f;
		float To = 0.0f;
	};

	Lean Lean_Of(Region const & region, int style, int high, bool has_crags)
	{
		// How far out the foot stands, in cells. Sculpted natural walls (has_crags) flare out for curved concave
		// amphitheaters & basal talus aprons, while non-crag architectural walls & COAST keep tight sheer-face feet.
		static float const out[STYLE_COUNT][2] = {
			{ 0.86f, 0.58f },	// STYLE_WALL
			{ 0.90f, 0.76f },	// STYLE_TERRACE
			{ 0.86f, 0.70f },	// STYLE_LATTICE
			{ 0.86f, 0.70f },	// STYLE_PALE
			{ 0.86f, 0.70f },	// STYLE_WOODS
			{ 0.86f, 0.70f },	// STYLE_GROWTH
			{ 0.315f, 0.205f },	// STYLE_RETAIN
			{ 0.315f, 0.205f },	// STYLE_COAST
			{ 0.86f, 0.58f },	// STYLE_CRYSTAL
			{ 0.0f, 0.0f },		// STYLE_BANK
			{ 0.86f, 0.58f },	// STYLE_BLUFF
		};
		int const row = CliffKit::Stock::Row(high);
		float foot = Is_Bad_Band(region, style) ? out[STYLE_WALL][row] : out[style][row];
		if (!has_crags && Is_Steep_Natural(region, style)) {
			foot = (high == CliffKit::FULL) ? 0.315f : 0.205f;
		}
		float const farther_a_unit = 0.86602540f * 0.95f;		// gpumesh_common.sh Mesh_Key_Lift.
		float const nearer_a_unit = 0.28867513f;
		float const top = LEVEL_H * float(high);
		float const rows = std::min(foot * CELL_SIDE * ROWS_OUT, nearer_a_unit * (top - 0.5f));
		Lean lean;
		lean.Rise = rows / farther_a_unit;
		lean.To = top - rows / nearer_a_unit;
		return(lean);
	}

	std::future<std::shared_ptr<KitParts const>> _Reading;
	std::shared_ptr<KitParts const> _Kit;
	bool _WasRead = false;

	CliffKit::Layout _Layout;
	std::map<BodyKey, BodyClass> _Bodies;
	std::vector<int> _Watched;						// The cells with a style and those round them.
	std::vector<uint8_t> _Covered;					// By cell: the walls are models now.
	enum PortalGround : uint8_t { NO_PORTAL = 0, RAISED = 1, STOCK_SIDE = 2, PAINTED_RETURN = 4 };
	char _SidesKey[32] = {};
	char _SidesKeyEast[32] = {};
	bool _SidesReady = false;
	bool _LoggedSides = false;
	bool _LoggedRoof = false;
	std::vector<uint8_t> _Portal;
	std::vector<int> _GroundFrom;					// By cell: whose flat tile is drawn there, -1 for none.
	bool _Stale = true;
	bool _Ready = false;
	int _ScanRow = 0;
	int _WatchAt = 0;
	int _SpareAt = 0;

	/*
	 * The plants on the walls are the theatre's own trees, far models, made small. How many there are and how large follows the pictures of
	 * the walls, which have them painted in.
	 */
	struct PlantKind
	{
		char const * Type;
		int Form;
	};
	PlantKind const _WallPlants[] = { { "TREE21", 0 }, { "TREE04", 2 }, { "TREE04", 1 } };
	PlantKind const _TerracePlants[] = { { "TREE15", 0 }, { "TREE04", 3 }, { "TREE15", 2 }, { "TREE15", 1 }, { "TREE22", 2 }, { "TREE15", 3 }, { "TREE22", 0 } };
	PlantKind const _LatticePlants[] = { { "TREE22", 0 }, { "TREE17", 0 }, { "TREE22", 2 } };
	struct PlantList
	{
		PlantKind const * Kinds;
		int Count;
		int Top;									// Of a hundred cells on the hill along the wall so many have one,
		int Ledge;									// and of a hundred pieces with ledges.
	};
	PlantList const _Plants[STYLE_COUNT] = {
		{ _WallPlants, int(std::size(_WallPlants)), 16, 0 },
		{ _TerracePlants, int(std::size(_TerracePlants)), 50, 68 },
		{ _LatticePlants, int(std::size(_LatticePlants)), 36, 0 },
		{ _LatticePlants, int(std::size(_LatticePlants)), 24, 0 },
		{ _TerracePlants, int(std::size(_TerracePlants)), 60, 0 },
		{ _LatticePlants, int(std::size(_LatticePlants)), 50, 0 },
		{},
		{},
		{},
		{},
		{ _TerracePlants, int(std::size(_TerracePlants)), 44, 0 }
	};

	PlantList Plants_Of(int style)
	{
		if (Scen->Theater == THEATER_TOKYO) return _Plants[style];
		if (Scen->Theater == THEATER_PACIFICNW) {
			PlantList list = _Plants[style];
			list.Ledge = 0;
			return list;
		}
		if ((Scen->Theater == THEATER_TEMPERATE && IonStormClass::Render_Env() != Atmosphere::ENV_DESERT)
			|| IonStormClass::Render_Env() == Atmosphere::ENV_TAIGA) {
			if (style == STYLE_WALL) return { _WallPlants, int(std::size(_WallPlants)), 34, 0 };
			if (style == STYLE_TERRACE) return { _TerracePlants, int(std::size(_TerracePlants)), 42, 22 };
			if (style == STYLE_COAST) return { _WallPlants, int(std::size(_WallPlants)), 22, 0 };
		}
		if (Scen->Theater == THEATER_SNOW && IonStormClass::Render_Env() != Atmosphere::ENV_TAIGA) {
			if (style == STYLE_WALL) return { _WallPlants, int(std::size(_WallPlants)), 18, 0 };
			if (style == STYLE_TERRACE) return { _TerracePlants, int(std::size(_TerracePlants)), 22, 0 };
		}
		return {};
	}

	float const PLANT_SIZE = 0.21f;					// Of the tree, and
	float const PLANT_MORE = 0.07f;					// up to so much more;
	float const PLANT_LOW = 0.80f;					// lower than that by this, as young ones are.

	// The middles of the ledges (art/styles.py): cells out from the edge, levels over the low ground. Full walls, then half ones.
	struct LedgePlace
	{
		float Out;
		float Up;
	};
	LedgePlace const _Ledges[2][2] = { { { 0.214f, 2.68f }, { 0.538f, 1.32f } }, { { 0.284f, 1.0f }, { 0.284f, 1.0f } } };
	uint8_t const _LedgeCount[CliffKit::STYLES_MAX][2] = { { 0, 0 }, { 2, 1 } };


	std::shared_ptr<KitParts const> Read_Kit(std::string data_dir, Region region)
	{
		std::shared_ptr<KitParts> kit = std::make_shared<KitParts>();
		for (int style = 0; style < STYLE_COUNT; style++) {
			if (style == STYLE_BANK) {
				char name[96];
				std::snprintf(name, sizeof(name), "%s\\Cliffs\\BANK_4_S.TSM", region.Folder);
				if (GpuMesh_Read_Terrain(name, data_dir, kit->Parts[style][0][CliffKit::PART_S])) {
					for (size_t set = 0; set < std::size(BANKS); ++set) {
						for (int piece = 0; piece < BANKS[set].Count; ++piece) {
							std::snprintf(name, sizeof(name), "%s\\Cliffs\\%s%02d.TSM", region.Folder, BANKS[set].Name, piece + 1);
							kit->HasBanks |= GpuMesh_Read_Terrain(name, data_dir, kit->Banks[set * BANK_STRIDE + piece]);
						}
					}
				}
				continue;
			}
			for (int row = 0; row < 2; row++) {
				for (int part = 0; part < CliffKit::PART_COUNT; part++) {
					char name[96];
					std::snprintf(name, sizeof(name), "%s\\Cliffs\\%s_%d_%s.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, CliffKit::PART_NAMES[part]);
					if (GpuMesh_Read_Terrain(name, data_dir, kit->Parts[style][row][part])) {
						kit->Stock.Has[style][row] |= uint16_t(1u << part);
					}
				}
				bool has_rock = true;
				for (int i = 0; i < CliffKit::RUN_PARTS; ++i) {
					char name[96];
					std::snprintf(name, sizeof(name), "%s\\Cliffs\\%s_%d_ROCK%d.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, i + 1);
					if (!GpuMesh_Read_Terrain(name, data_dir, kit->Relief[style][row][i])) {
						has_rock = false;
						break;
					}
				}
				bool has_crags = true;
				for (int i = 0; i < CliffKit::CRAG_PARTS; ++i) {
					char name[96];
					std::snprintf(name, sizeof(name), "%s\\Cliffs\\%s_%d_CRAG%d.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, i + 1);
					if (!GpuMesh_Read_Terrain(name, data_dir, kit->Relief[style][row][CliffKit::RUN_PARTS + i])) {
						has_crags = false;
						break;
					}
				}
				kit->Stock.Crags[style][row] = has_crags;
				kit->Stock.Relief[style][row] = has_rock || has_crags;
				for (int c = 0; c < KitParts::CORNER_ALTS; ++c) {
					char cname[96];
					std::snprintf(cname, sizeof(cname), "%s\\Cliffs\\%s_%d_I%d.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, c + 2);
					if (!GpuMesh_Read_Terrain(cname, data_dir, kit->CornerI[style][row][c])) break;
					kit->CornerICount[style][row] = uint8_t(c + 1);
				}
				for (int c = 0; c < KitParts::CORNER_ALTS; ++c) {
					char cname[96];
					std::snprintf(cname, sizeof(cname), "%s\\Cliffs\\%s_%d_O%d.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, c + 2);
					if (!GpuMesh_Read_Terrain(cname, data_dir, kit->CornerO[style][row][c])) break;
					kit->CornerOCount[style][row] = uint8_t(c + 1);
				}
				for (int c = 0; c < KitParts::RIM_ALTS; ++c) {
					char rname[96];
					std::snprintf(rname, sizeof(rname), "%s\\Cliffs\\%s_%d_B%d.TSM", region.Folder, _StyleNames[style], row == 0 ? 4 : 2, c + 2);
					if (!GpuMesh_Read_Terrain(rname, data_dir, kit->RimB[style][row][c])) break;
					kit->RimBCount[style][row] = uint8_t(c + 1);
				}
			}
			if (!kit->Stock.Is(style, CliffKit::FULL, CliffKit::PART_S)) {
				kit->Stock.Has[style][1] = 0;		// The maps of a style are in that file.
			}
		}
		if (std::strcmp(region.Name, "TKY") == 0) kit->Stock.Bare = 1u << STYLE_TERRACE;		// Its rims are of nothing.
		char name[96];
		std::snprintf(name, sizeof(name), "%s\\Cliffs\\WALL_4_WRAP.TSM", region.Folder);
		GpuMesh_Read_Terrain(name, data_dir, kit->TunnelSides);
		return(kit);
	}


	void Atlas_Name(int style, char (&key)[32], char (&path)[96])
	{
		std::snprintf(key, sizeof(key), "C3D_%s_%s", _Region.Name, _StyleNames[style]);
		std::snprintf(path, sizeof(path), "%s\\Cliffs\\%s_4_S.TSM", _Region.Folder, _StyleNames[style]);
	}


	void Apply_Shade_Lift(float (&n)[3])
	{
		if (n[0] > 0.0f) {
			n[1] -= SHADE_LIFT * n[0];
			float const size = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			if (size > 1.0e-5f) {
				for (float & value : n) value /= size;
			}
		}
	}


	/*
	 * Are the parts there, and the maps of every style that has any?
	 */
	bool Kit_Loaded(void)
	{
		Region const selected = Current_Region();
		if (!selected.Name) return false;
		if (!_Region.Name || std::strcmp(_Region.Name, selected.Name) != 0) {
			if (_Reading.valid() && _Reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
			_Region = selected;
			_WasRead = false;
			_Kit.reset();
			_Bodies.clear();
		}
		if (!_WasRead) {
			_WasRead = true;
			_Reading = std::async(std::launch::async, Read_Kit, Data_Directory_Name(), _Region);
		}
		if (_Kit == NULL) {
			if (!_Reading.valid() || _Reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
				return(false);
			}
			_Kit = _Reading.get();
			_Stale = true;
			for (int style = 0; style < STYLE_COUNT; style++) {
				if (style == STYLE_BANK) continue;
				DebugString("[CLIFF3D] %s: parts %03x full, %03x half (crags %d/%d)\n", _StyleNames[style],
					unsigned(_Kit->Stock.Has[style][0]), unsigned(_Kit->Stock.Has[style][1]),
					int(_Kit->Stock.Crags[style][0]), int(_Kit->Stock.Crags[style][1]));
			}
		}
		bool any = false;
		bool all = true;
		for (int style = 0; style < STYLE_COUNT; style++) {
			if ((style == STYLE_BANK && _Kit->HasBanks) || _Kit->Stock.Can(style, CliffKit::FULL) || _Kit->Stock.Can(style, CliffKit::HALF)) {
				char key[32];
				char path[96];
				Atlas_Name(style, key, path);
				any = true;
				all = GpuMesh_Has_Terrain(key, path) && all;
			}
		}
		bool const had_sides = _SidesReady;
		_SidesReady = false;
		if (!_Kit->TunnelSides.Indices.empty() && _Kit->Stock.Is(STYLE_WALL, CliffKit::FULL, CliffKit::PART_S) && Tunnel3D::Has_Separate_Sides()) {
			std::snprintf(_SidesKey, sizeof(_SidesKey), "CLF_WRAP_%s", _Region.Name);
			std::snprintf(_SidesKeyEast, sizeof(_SidesKeyEast), "CLF_WRAPE_%s", _Region.Name);
			bool const ready_s = GpuMesh_Has_Made(_SidesKey, [kit = _Kit](GpuMeshMade & out) {
				out = kit->TunnelSides;
				for (GpuMeshMade::Corner & c : out.Corners) {
					Apply_Shade_Lift(c.Normal);
				}
			});
			bool const ready_e = GpuMesh_Has_Made(_SidesKeyEast, [kit = _Kit](GpuMeshMade & out) {
				out = kit->TunnelSides;
				for (GpuMeshMade::Corner & c : out.Corners) {
					float const px = c.Pos[0], py = c.Pos[1];
					float const nx = c.Normal[0], ny = c.Normal[1];
					c.Pos[0] = -py;
					c.Pos[1] = px;
					c.Normal[0] = -ny;
					c.Normal[1] = nx;
					Apply_Shade_Lift(c.Normal);
				}
			});
			_SidesReady = ready_s && ready_e;
		}
		if (_SidesReady != had_sides) _Stale = true;
		return(any && all);
	}


	/*
	 * What a cell is to the kit.
	 */
	CliffKit::Ground Ground_Of(CellClass const & cell)
	{
		CliffKit::Ground out;
		out.Level = int8_t(cell.Height);
		out.Kind = CliffKit::PLAIN;
		int const type = int(cell.ITType);
		if (type < 0 || type >= IsometricTileTypes.Count() || IsometricTileTypes[type] == NULL || cell.ITType == ISOTILE_INVALID) {
			out.Kind = (cell.Ramp != RAMP_NONE) ? CliffKit::OTHER : CliffKit::PLAIN;
			return(out);
		}
		IsometricTileTypeClass & tile = *IsometricTileTypes[type];
		int const base = tile.TileSetBaseID;
		int style = -1;
		int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
		if (base != int(ISOTILE_INVALID)) {
			if (base == int(IsometricTileTypeClass::CliffSet) || base == int(IsometricTileTypeClass::HalfCliffSet)) {
				style = STYLE_WALL;
			} else if (base == int(IsometricTileTypeClass::WaterCliffs)) {
				style = STYLE_COAST;
			} else if (base == int(IsometricTileTypeClass::CrystalCliff)) {
				style = STYLE_CRYSTAL;
			} else if (further == HalfCliff::FURTHER_RETAINING_WALLS) {
				style = STYLE_RETAIN;
			} else if (HalfCliff::Is_Full_Slope(further) || HalfCliff::Is_Half_Slope(further)) {
				style = Slope_Style(HalfCliff::Slope_Kind_Of(further));
			} else if (further == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
				int const piece = type - HalfCliff::FURTHER_SETS[further].FirstTile;
				if (HalfCliff::Is_Breakable_Intact(further, piece)) {
					style = Slope_Style(HalfCliff::Breakable_Kind(piece));
				}
			} else if (base == int(IsometricTileTypeClass::DestroyableCliffs) && cell.Is_Tile_Destroyable_Cliff()) {
				style = STYLE_WALL;
			}
		}
		if (cell.Ramp == RAMP_NONE && style >= 0) {
			out.Kind = uint8_t(CliffKit::STYLE_FIRST + style);
			return(out);
		}
		IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile.Get_Image_Data());
		IsoTileRecord const * const record = (set != NULL && int(cell.SubTile) < set->Tile_Count()) ? set->Fetch_Record_Pointer(cell.SubTile) : NULL;
		if (IsometricTileTypeClass::Tunnel_At(cell.ITType).Is_Tunnel()) {
			out.Kind = CliffKit::MOUTH;
			out.MouthTile = uint32_t(type) * 256 + cell.SubTile;
		} else if (cell.Ramp != RAMP_NONE || (record != NULL && record->IsHasExtraData)) {
			out.Kind = CliffKit::OTHER;
		}
		return(out);
	}


	// The cell as it is now against the one that is laid. True when they differ.
	bool Look_At(int x, int y)
	{
		Cell const at(x, y);
		CliffKit::Ground const now = Map.Is_Valid(at) ? Ground_Of(Map[at]) : CliffKit::Ground();
		CliffKit::Ground & then = _Layout.Cells[size_t(y) * size_t(_Layout.W) + size_t(x)];
		if (now == then) {
			return(false);
		}
		then = now;
		return(true);
	}


	bool Is_Bare(Cell const & at, int level)
	{
		if (!Map.Is_Valid(at)) {
			return(false);
		}
		CellClass & cell = Map[at];
		LandType const land = cell.Land_Type();
		CliffKit::Ground const ground = _Layout.At(at.X, at.Y);
		return(ground.Kind == CliffKit::PLAIN && (level < 0 || ground.Level == level) && land != LAND_ROCK && land != LAND_WATER && land != LAND_ROAD
			&& land != LAND_RAILROAD && land != LAND_BEACH && land != LAND_ICE && land != LAND_TUNNEL && !cell.Is_Tile_Footpath() && !cell.Is_Tile_Dirt_Road()
			&& !HalfCliff::Is_Walk_Path(IsometricTileTypeClass::Further_Set(cell.ITType)));
	}


	/*
	 * The nearest bare ground of a wall's cell: at its own level, or else at any, which looks the same.
	 */
	int Find_Ground(int x, int y)
	{
		int const own = _Layout.At(x, y).Level;
		for (int const level : { own, -1 }) {
			int best = -1;
			int best_far = 1000;
			for (int dy = -GROUND_REACH; dy <= GROUND_REACH; dy++) {
				for (int dx = -GROUND_REACH; dx <= GROUND_REACH; dx++) {
					int const far_off = dx * dx + dy * dy;
					Cell const at(x + dx, y + dy);
					if (far_off < best_far && _Layout.At(at.X, at.Y).Kind != CliffKit::OFF_MAP && Is_Bare(at, level)) {
						best = int(at.Y) * _Layout.W + int(at.X);
						best_far = far_off;
					}
				}
			}
			if (best >= 0) {
				return(best);
			}
		}
		return(-1);
	}


	/*
	 * How far a part is turned about z in the mesh's axes, in quarters. The files hold the rims for low ground in front of them.
	 */
	int Quarters(Part const & part)
	{
		bool const is_rim = part.Type == CliffKit::PART_B || part.Type == CliffKit::PART_BI || part.Type == CliffKit::PART_BO;
		return((part.Turn + (is_rim ? 2 : 0)) & 3);
	}


	/*
	 * Cuts every face at this height. The camera's zoom takes the depth from the corners alone, and it bends there (Lean).
	 */
	void Cut_At(float height, GpuMeshMade & out)
	{
		typedef GpuMeshMade::Corner Corner;
		std::vector<uint32_t> const before = std::move(out.Indices);
		out.Indices.clear();
		out.Indices.reserve(before.size() * 2);
		for (size_t i = 0; i + 2 < before.size(); i += 3) {
			uint32_t const tri[3] = { before[i], before[i + 1], before[i + 2] };
			float const over[3] = { out.Corners[tri[0]].Pos[2] - height, out.Corners[tri[1]].Pos[2] - height, out.Corners[tri[2]].Pos[2] - height };
			int alone = -1;
			for (int k = 0; k < 3; k++) {
				// The corner that is by itself on its side of the cut, and none of them on it.
				if (over[k] * over[(k + 1) % 3] < -0.01f && over[k] * over[(k + 2) % 3] < -0.01f) {
					alone = k;
				}
			}
			if (alone < 0) {
				out.Indices.insert(out.Indices.end(), tri, tri + 3);
				continue;
			}
			uint32_t const a = tri[alone], b = tri[(alone + 1) % 3], c = tri[(alone + 2) % 3];
			uint32_t const first = uint32_t(out.Corners.size());
			for (int const to : { 1, 2 }) {
				Corner const from = out.Corners[a];
				Corner cut = out.Corners[to == 1 ? b : c];
				float const share = over[alone] / (over[alone] - over[(alone + to) % 3]);
				for (int n = 0; n < 3; n++) {
					cut.Pos[n] = from.Pos[n] + (cut.Pos[n] - from.Pos[n]) * share;
				}
				for (int n = 0; n < 2; n++) {
					cut.Uv[n] = from.Uv[n] + (cut.Uv[n] - from.Uv[n]) * share;
				}
				out.Corners.push_back(cut);				// A face is flat: its corners share the normal.
			}
			uint32_t const made[9] = { a, first, first + 1, first, b, c, first, c, first + 1 };
			out.Indices.insert(out.Indices.end(), made, made + 9);
		}
	}


	struct Vec3
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};

	uint32_t Hash_U32(int x, int y, int z, uint32_t seed)
	{
		uint32_t h = (uint32_t(x) * 0x9E3779B1u) ^ (uint32_t(y) * 0x85EBCA77u) ^ (uint32_t(z) * 0xC2B2AE3Du) ^ (seed * 0x27D4EB2Fu);
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		return h ^ (h >> 16);
	}

	float Smooth_Step(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	float Lerp_F(float a, float b, float t)
	{
		return a + (b - a) * t;
	}

	// C2-continuous quintic value noise so Jacobian normal transforms stay smooth across lattice lines.
	float Noise_2D(float x, float y, uint32_t seed)
	{
		int const ix = int(std::floor(x));
		int const iy = int(std::floor(y));
		float const fx = x - float(ix);
		float const fy = y - float(iy);
		float const ux = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
		float const uy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
		auto const val = [seed](int px, int py) {
			return float(Hash_U32(px, py, 0, seed) & 0xFFFFFFu) * (1.0f / 16777216.0f);
		};
		float const a = Lerp_F(val(ix, iy), val(ix + 1, iy), ux);
		float const b = Lerp_F(val(ix, iy + 1), val(ix + 1, iy + 1), ux);
		return Lerp_F(a, b, uy);
	}

	struct SmoothField
	{
		int W = 0, H = 0;
		std::vector<float> Data;

		float At(int x, int y) const
		{
			x = std::clamp(x, 0, W - 1);
			y = std::clamp(y, 0, H - 1);
			return Data[size_t(y) * size_t(W) + size_t(x)];
		}

		float Sample(float wx, float wy) const
		{
			if (W <= 0 || H <= 0 || Data.empty()) return 0.0f;
			float const cx = std::clamp(wx, 0.0f, float(W - 1));
			float const cy = std::clamp(wy, 0.0f, float(H - 1));
			int const x0 = int(std::floor(cx));
			int const y0 = int(std::floor(cy));
			int const x1 = std::min(x0 + 1, W - 1);
			int const y1 = std::min(y0 + 1, H - 1);
			float const fx = cx - float(x0);
			float const fy = cy - float(y0);
			float const a = At(x0, y0) + (At(x1, y0) - At(x0, y0)) * fx;
			float const b = At(x0, y1) + (At(x1, y1) - At(x0, y1)) * fx;
			return a + (b - a) * fy;
		}
	};

	std::shared_ptr<SmoothField const> _SmoothH;

	// Continuous map-space cliff displacement in mesh units (exact match across cell, chunk, and front-crest <-> rear-rim junctions).
	Vec3 Eval_Cliff_Disp(float mx, float my, float mz, Cell const & anchor, int level, Region const & region, int style, int high,
		bool is_rim, bool wet, bool has_crags, uint8_t cliff_geo, SmoothField const * smooth_h, float local_d, float pin_w)
	{
		float const top_z = LEVEL_H * float(high);
		// Critical continuity lock: rear rims (Level = high_level, mz ~ 0) live at the exact top crest of front walls (h = 1.0)!
		float const h = is_rim ? 1.0f : std::clamp(mz / top_z, 0.0f, 1.0f);
		float const rim = Smooth_Step(0.52f, 0.90f, h);
		// #82: Unlock full organic coastal crests (wet_w already strictly pins waterline z <= 3.5 to 0!),
		// and lift HALF crest/rim scaling smoothly to 0.88f while keeping front crest (h=1) == rear rim bit-exact!
		float const half_scale = (high == CliffKit::HALF) ? Lerp_F(0.75f, 0.88f, rim) : 1.0f;
		float const style_scale = (Is_Wide_Slope(region, style) ? 0.64f : 1.0f) * half_scale;
		float const wet_w = (wet && !is_rim) ? Smooth_Step(3.5f, 15.0f, mz) : 1.0f;
		float const back_edge = has_crags ? -0.38f : -0.29f;
		// Taper horizontal displacement on the outer flared talus toe (d > 0.56) so PART_O & wide slopes stay inside their cell.
		float const out_room = Smooth_Step(0.88f, 0.56f, local_d);
		float const w = pin_w * wet_w * style_scale;
		if (w <= 1.0e-5f) return {};

		float const wx = float(anchor.X) + mx / CELL_SIDE;
		float const wy = float(anchor.Y) - my / CELL_SIDE;
		float const wz = float(level) + mz / LEVEL_H;

		// Multi-octave organic horizontal relief: broad 6-8 cell canyon meander + 2.5-3.5 cell rocky promontories/bays
		// + 1.3-1.6 cell fractured rock brow ledges + dipping mid-face strata shear.
		float const bx = 2.0f * Noise_2D(wx * 0.135f, wy * 0.135f, 101u) - 1.0f;
		float const by = 2.0f * Noise_2D(wx * 0.135f, wy * 0.135f, 211u) - 1.0f;
		float const mxn = 2.0f * Noise_2D(wx * 0.33f + 3.7f, wy * 0.33f - 5.1f, 307u) - 1.0f;
		float const myn = 2.0f * Noise_2D(wx * 0.33f - 4.3f, wy * 0.33f + 2.9f, 409u) - 1.0f;
		float const cxn = 2.0f * Noise_2D(wx * 0.68f + 11.3f, wy * 0.68f - 8.7f, 823u) - 1.0f;
		float const cyn = 2.0f * Noise_2D(wx * 0.68f - 6.1f, wy * 0.68f + 9.4f, 947u) - 1.0f;
		float const dip = 2.0f * Noise_2D(wx * 0.21f, wy * 0.21f, 503u) - 1.0f;
		float const strata = std::sin(wz * 2.85f + 1.6f * dip) * Smooth_Step(0.08f, 0.25f, h) * (1.0f - Smooth_Step(0.78f, 0.96f, h));

		// Exact continuity lock: front crests (h=1.0) and rear rims (is_rim) evaluate the EXACT same meander vector!
		float const hx = 0.190f * bx + 0.098f * mxn + 0.046f * cxn * rim + 0.024f * strata;
		float const hy = 0.190f * by + 0.098f * myn + 0.046f * cyn * rim + 0.024f * strata;

		// #91: Anchor outer feathered plateau skirt edge (local_d <= -0.33) smoothly to 0 for BOTH meander (dx/dy)
		// and _SmoothH contour warp so diagonal meander (+/-0.27*sqrt(2)) can NEVER drag PART_O/PART_BO outer
		// uv.y=0.008 skirt vertices across d_sq=0 into BACKFILL_NONE low cells (keeps full meander on visible brow >= -0.18).
		float const skirt_anchor = has_crags ? Smooth_Step(-0.33f, -0.18f, local_d) : Smooth_Step(-0.29f, -0.14f, local_d);
		float const foot_scale = 0.62f + 0.38f * Smooth_Step(0.0f, 0.22f, h);
		float dx_cells = std::clamp(hx * Lerp_F(foot_scale, 1.0f, rim) * skirt_anchor, -0.27f, 0.27f);
		float dy_cells = std::clamp(hy * Lerp_F(foot_scale, 1.0f, rim) * skirt_anchor, -0.27f, 0.27f);
		if (dx_cells > 0.0f) dx_cells *= out_room;
		if (dy_cells > 0.0f) dy_cells *= out_room;

		// #76/#82/#91: Continuous map-space smoothed elevation contour warp (_SmoothH) — bit-identical across front crests &
		// rear rims while curving 90-deg mesa corners, I-O-I-O staircases & rear rims with outer skirt strictly anchored!
		float c_dx = 0.0f, c_dy = 0.0f;
		if (has_crags && smooth_h != nullptr) {
			float const hs = smooth_h->Sample(wx, wy);
			float const ge = 0.35f;
			float const gx = (smooth_h->Sample(wx + ge, wy) - smooth_h->Sample(wx - ge, wy)) / (2.0f * ge);
			float const gy = (smooth_h->Sample(wx, wy + ge) - smooth_h->Sample(wx, wy - ge)) / (2.0f * ge);
			float const glen = std::sqrt(gx * gx + gy * gy);
			float const g_w = Smooth_Step(0.08f, 0.35f, glen);
			if (g_w > 1.0e-4f && glen > 1.0e-4f) {
				float const out_x = -gx / glen;
				float const out_y = -gy / glen;
				float const mid_lvl = is_rim ? (float(level) - 0.5f * float(high)) : (float(level) + 0.5f * float(high));
				float const delta = std::clamp((hs - mid_lvl) / float(high), -0.50f, 0.50f);
				bool const mesa_or_slope = (cliff_geo == CLIFF_GEO_SANDSTONE || cliff_geo == CLIFF_GEO_PAINTED_BAD || Is_Wide_Slope(region, style));
				float const contour_out_room = Smooth_Step(0.92f, 0.42f, local_d);
				float c_shift = 0.0f;
				if (delta > 0.0f) {
					// Concave corners (I, BI, flanking S/B) & I-O-I-O staircases: identical outward sweep across front & rim!
					float const k_in = mesa_or_slope ? 1.65f : 1.40f;
					c_shift = std::min(delta * k_in, 0.58f) * contour_out_room * skirt_anchor;
				} else {
					// #82/#91: BIT-IDENTICAL convex brow pull between is_rim and !is_rim, anchored by skirt_anchor!
					float const brow_pull = Smooth_Step(-0.020f, -0.14f, local_d) * skirt_anchor;
					float const k_fan = mesa_or_slope ? 0.65f : 0.42f;
					float const fan_w = is_rim ? 0.0f : ((1.0f - Smooth_Step(0.18f, 0.72f, h)) * contour_out_room);
					c_shift = k_fan * (-delta) * fan_w - 0.38f * (-delta) * brow_pull;
				}
				float const cw = pin_w * wet_w * ((high == CliffKit::HALF) ? 0.90f : 1.0f) * g_w;
				c_dx = out_x * c_shift * cw;
				c_dy = out_y * c_shift * cw;
			}
		}

		// Vertical crest mounds strictly >= 0 (0 .. +0.34 levels) fading smoothly to 0 across outer feathered plateau skirt.
		float const ridge = 0.58f * Noise_2D(wx * 0.18f + 7.1f, wy * 0.18f - 2.3f, 613u)
			+ 0.42f * Noise_2D(wx * 0.46f - 1.9f, wy * 0.46f + 6.4f, 719u);
		float const crest_skirt = Smooth_Step(back_edge + 0.04f, -0.06f, local_d);
		float const dz_levels = 0.34f * ridge * Smooth_Step(0.50f, 0.92f, h) * Smooth_Step(0.04f, 0.18f, h) * crest_skirt;

		return { (dx_cells * w + c_dx) * CELL_SIDE, -(dy_cells * w + c_dy) * CELL_SIDE, dz_levels * LEVEL_H * w };
	}

	// Emits one half-buried angular scree slab / talus rock directly into the chunk mesh (zero extra draw calls, shares cliff atlas).
	void Add_Talus_Rock(GpuMeshMade & out, float cx, float cy, float cz, float rx, float ry, float rz, float yaw, uint32_t seed, float nearer, float v_min = 0.66f, float v_max = 0.92f)
	{
		constexpr int SIDES = 7;
		float rad[SIDES], ang[SIDES];
		auto const rnd = [&seed]() -> float {
			seed = seed * 1664525u + 1013904223u;
			return float((seed >> 8) & 0xFFFFu) * (1.0f / 65536.0f);
		};
		for (int k = 0; k < SIDES; ++k) {
			ang[k] = yaw + (float(k) + (rnd() - 0.5f) * 0.32f) * (6.2831853f / float(SIDES));
			rad[k] = 0.78f + 0.40f * rnd();
		}
		float const tilt_x = (rnd() - 0.5f) * 0.26f;
		float const tilt_y = (rnd() - 0.5f) * 0.26f;
		float const ring_z[3] = { -0.25f, 0.42f, 0.98f };
		float const ring_s[3] = { 1.12f, 0.94f, 0.58f };
		Vec3 ring[3][SIDES];
		for (int r = 0; r < 3; ++r) {
			for (int k = 0; k < SIDES; ++k) {
				float const s = ring_s[r] * rad[k] * (0.90f + 0.20f * rnd());
				float const ox = std::cos(ang[k]) * rx * s;
				float const oy = std::sin(ang[k]) * ry * s;
				float const oz = (ring_z[r] + (r > 0 ? (tilt_x * std::cos(ang[k]) + tilt_y * std::sin(ang[k])) : 0.0f) + (rnd() - 0.5f) * 0.06f) * rz;
				ring[r][k] = { cx + ox, cy + oy, cz + oz };
			}
		}
		Vec3 const crown_c = { cx + tilt_x * rx * 0.14f, cy + tilt_y * ry * 0.14f, cz + rz * 1.02f };
		float const v_base = Lerp_F(v_min, std::max(v_min, v_max - 0.14f), rnd());
		float const v_span = std::min(0.14f, std::max(0.05f, v_max - v_base));

		auto const emit_tri = [&](Vec3 const & a, Vec3 const & b, Vec3 const & c, float ua, float va, float ub, float vb, float uc, float vc) {
			float const e1x = b.X - a.X, e1y = b.Y - a.Y, e1z = b.Z - a.Z;
			float const e2x = c.X - a.X, e2y = c.Y - a.Y, e2z = c.Z - a.Z;
			float fx = e1y * e2z - e1z * e2y;
			float fy = e1z * e2x - e1x * e2z;
			float fz = e1x * e2y - e1y * e2x;
			float const flen = std::sqrt(fx * fx + fy * fy + fz * fz);
			if (flen < 1.0e-5f) return;
			fx /= flen; fy /= flen; fz /= flen;

			float const sun_dot = fx * (-0.42f) + fy * 0.42f + fz * 0.80f;
			float const u_band = std::clamp(0.36f + 0.20f * sun_dot + (rnd() - 0.5f) * 0.06f, 0.10f, 0.68f);
			Vec3 const pts[3] = { a, b, c };
			float const uv_u[3] = { ua, ub, uc };
			float const uv_v[3] = { va, vb, vc };
			uint32_t const base_i = uint32_t(out.Corners.size());
			for (int m = 0; m < 3; ++m) {
				float rxn = pts[m].X - cx;
				float ryn = pts[m].Y - cy;
				float rzn = std::max(pts[m].Z - cz, 0.08f * rz);
				float const rlen = std::sqrt(rxn * rxn + ryn * ryn + rzn * rzn);
				if (rlen > 1.0e-5f) { rxn /= rlen; ryn /= rlen; rzn /= rlen; }
				GpuMeshMade::Corner corner;
				corner.Pos[0] = pts[m].X;
				corner.Pos[1] = pts[m].Y;
				corner.Pos[2] = pts[m].Z;
				corner.Normal[0] = 0.34f * fx + 0.66f * rxn;
				corner.Normal[1] = 0.34f * fy + 0.66f * ryn;
				corner.Normal[2] = 0.34f * fz + 0.66f * rzn;
				float const nlen = std::sqrt(corner.Normal[0] * corner.Normal[0] + corner.Normal[1] * corner.Normal[1] + corner.Normal[2] * corner.Normal[2]);
				if (nlen > 1.0e-5f) { for (float & v : corner.Normal) v /= nlen; }
				Apply_Shade_Lift(corner.Normal);
				corner.Uv[0] = std::clamp(u_band + uv_u[m] * 0.06f, 0.05f, 0.72f);
				corner.Uv[1] = std::clamp(uv_v[m], 0.22f, 0.96f);
				corner.Near = nearer;
				out.Corners.push_back(corner);
			}
			out.Indices.push_back(base_i);
			out.Indices.push_back(base_i + 1u);
			out.Indices.push_back(base_i + 2u);
		};

		for (int r = 0; r < 2; ++r) {
			float const v0 = v_base + v_span * (1.0f - float(r) * 0.5f);
			float const v1 = v_base + v_span * (0.5f - float(r) * 0.5f);
			for (int k = 0; k < SIDES; ++k) {
				int const kn = (k + 1) % SIDES;
				emit_tri(ring[r][k], ring[r][kn], ring[r + 1][kn], 0.0f, v0, 1.0f, v0, 1.0f, v1);
				emit_tri(ring[r][k], ring[r + 1][kn], ring[r + 1][k], 0.0f, v0, 1.0f, v1, 0.0f, v1);
			}
		}
		float const vc = v_base;
		for (int k = 0; k < SIDES; ++k) {
			int const kn = (k + 1) % SIDES;
			emit_tri(crown_c, ring[2][k], ring[2][kn], 0.5f, vc, 0.0f, vc + 0.04f, 1.0f, vc + 0.04f);
		}
	}

	/*
	 * Puts the parts together about the anchor cell. On the loader's thread.
	 */
	void Put_Together(KitParts const & kit, SmoothField const * smooth_h, Region const & region, Cell const & anchor, int level, int style, int high,
		bool is_rim, bool wet, bool rock_edge, uint8_t cliff_geo, std::vector<Part> const & parts, GpuMeshMade & out)
	{
		int const row = CliffKit::Stock::Row(high);
		bool const has_crags = (style != STYLE_BANK) && kit.Stock.Crags[style][row];
		bool const can_displace = rock_edge && style != STYLE_BANK && style != STYLE_RETAIN;
		float const h_scale = (high == CliffKit::HALF) ? 0.68f : 1.0f;
		size_t corners = 0;
		size_t indices = 0;
		for (Part const & part : parts) {
			GpuMeshMade const & from = kit.Get(part);
			corners += from.Corners.size();
			indices += from.Indices.size();
		}
		out.Corners.reserve(corners + (can_displace && !wet ? parts.size() * 256u : 0u));
		out.Indices.reserve(indices + (can_displace && !wet ? parts.size() * 256u : 0u));

		for (Part const & part : parts) {
			GpuMeshMade const & from = kit.Get(part);
			int const quarters = part.Style == STYLE_BANK ? 0 : Quarters(part);
			float const cos_q = (quarters == 0) ? 1.0f : (quarters == 2) ? -1.0f : 0.0f;
			float const sin_q = (quarters == 1) ? 1.0f : (quarters == 3) ? -1.0f : 0.0f;
			float const ox = float(int(part.X) - int(anchor.X)) * CELL_SIDE;
			float const oy = float(int(anchor.Y) - int(part.Y)) * CELL_SIDE;		// The mesh's y runs against the map's.
			bool const mirror = (part.Flags & CliffKit::FLAG_MIRROR) != 0u;
			bool const is_corner_i = part.Type == CliffKit::PART_I;
			bool const is_corner_o = part.Type == CliffKit::PART_O;
			bool const is_rim_b = part.Type == CliffKit::PART_B;
			bool const is_rim_corner = part.Type == CliffKit::PART_BI || part.Type == CliffKit::PART_BO;
			bool const pin_l = (part.Flags & CliffKit::FLAG_PIN_LEFT) != 0u;
			bool const pin_r = (part.Flags & CliffKit::FLAG_PIN_RIGHT) != 0u;
			// Neighbours overlap a little; one of the two has to win everywhere.
			float const nearer = 0.002f * float((int(part.X) + 3 * int(part.Y) + 5 * int(part.Type)) & 7);

			auto const pin_weight = [&](float lpx, float lpy) -> float {
				if (!pin_l && !pin_r) return 1.0f;
				float pw = 1.0f;
				if (is_corner_i) {
					if (pin_l) pw *= Smooth_Step(0.02f, 0.28f, lpy / CELL_SIDE + 0.5f);
					if (pin_r) pw *= Smooth_Step(0.02f, 0.28f, 0.5f - lpx / CELL_SIDE);
				} else if (is_corner_o) {
					if (pin_l) pw *= Smooth_Step(0.02f, 0.22f, std::fabs(lpx / CELL_SIDE + 0.5f));
					if (pin_r) pw *= Smooth_Step(0.02f, 0.22f, std::fabs(0.5f - lpy / CELL_SIDE));
				} else if (is_rim_corner) {
					if (pin_l) pw *= Smooth_Step(0.02f, 0.22f, std::fabs(lpx / CELL_SIDE - 0.5f));
					if (pin_r) pw *= Smooth_Step(0.02f, 0.22f, std::fabs(lpy / CELL_SIDE + 0.5f));
				} else {
					float const u = lpx / CELL_SIDE + 0.5f;
					if (pin_l) pw *= Smooth_Step(0.02f, 0.28f, u);
					if (pin_r) pw *= Smooth_Step(0.02f, 0.28f, 1.0f - u);
				}
				return pw;
			};

			auto const eval_at = [&](float mx, float my, float mz) -> Vec3 {
				// Transform chunk-local (mx, my) back to part-local (lpx, lpy) for seamless curvilinear signed depth & pin weights.
				float const rx = mx - ox;
				float const ry = my - oy;
				float const lpx = cos_q * rx + sin_q * ry;
				float const lpy = -sin_q * rx + cos_q * ry;
				float local_d = 0.5f - lpy / CELL_SIDE;
				if (is_rim_b) {
					// Rear straight rim: file y = -0.5 - d (negative over plateau, positive over far drop-off).
					local_d = -0.5f - lpy / CELL_SIDE;
				} else if (is_rim_corner) {
					// Rear corner rim (BI/BO): file pivot (+0.5, -0.5); exact match to B(Turn=0) along x=+0.5 and B(Turn=1) along y=-0.5.
					float const odx = lpx / CELL_SIDE - 0.5f;
					float const ody = -0.5f - lpy / CELL_SIDE;
					if (odx >= 0.0f && ody >= 0.0f) {
						local_d = std::sqrt(odx * odx + ody * ody);
					} else if (odx <= 0.0f && ody <= 0.0f) {
						local_d = -std::sqrt(odx * odx + ody * ody);
					} else {
						local_d = (std::fabs(odx) > std::fabs(ody)) ? odx : ody;
					}
				} else if (is_corner_i) {
					// Signed distance from the concave filleted inner corner spine (matches widened R = 0.54; exact match to both straight seams).
					float const uw = 0.5f + lpx / CELL_SIDE;
					float const un = 0.5f - lpy / CELL_SIDE;
					float const r_fillet = 0.54f;
					if (uw < r_fillet && un < r_fillet) {
						float const du = r_fillet - uw, dv = r_fillet - un;
						local_d = r_fillet - std::sqrt(du * du + dv * dv);
					} else {
						local_d = std::min(uw, un);
					}
				} else if (is_corner_o) {
					// Signed radial distance from the NW corner pivot (-0.5, +0.5): positive on promontory, negative on NW plateau cap.
					float const odx = lpx / CELL_SIDE + 0.5f;
					float const ody = 0.5f - lpy / CELL_SIDE;
					if (odx >= 0.0f && ody >= 0.0f) {
						local_d = std::sqrt(odx * odx + ody * ody);
					} else if (odx <= 0.0f && ody <= 0.0f) {
						local_d = -std::sqrt(odx * odx + ody * ody);
					} else {
						local_d = (std::fabs(odx) > std::fabs(ody)) ? odx : ody;
					}
				}
				return Eval_Cliff_Disp(mx, my, mz, anchor, level, region, style, high, is_rim, wet, has_crags, cliff_geo, smooth_h, local_d, pin_weight(lpx, lpy));
			};

			uint32_t const first = uint32_t(out.Corners.size());
			std::vector<float> post_dsq;
			if (can_displace) {
				post_dsq.reserve(from.Corners.size());
			}
			for (GpuMeshMade::Corner corner : from.Corners) {
				float px = corner.Pos[0], py = corner.Pos[1];
				float nx = corner.Normal[0], ny = corner.Normal[1];
				if (mirror) {
					if (is_corner_i || is_corner_o) {
						float const tx = px, tnx = nx;
						px = -py; py = -tx;
						nx = -ny; ny = -tnx;
					} else {
						px = -px;
						nx = -nx;
					}
				}
				// At pinned seams (beside tunnels WALL_4_WRAP/TL/TR, EL/ER, or ramps), smoothly tuck the flared
				// steep-wall talus apron & wider -0.38..-0.29 brow back onto legacy seam stations!
				if (can_displace && !is_rim && (pin_l || pin_r) && has_crags && Is_Steep_Natural(region, style)
					&& !is_corner_i && !is_corner_o) {
					float const pw = pin_weight(px, py);
					if (pw < 0.999f) {
						float const d_c = 0.5f - py / CELL_SIDE;
						float const foot_pin = (high == CliffKit::FULL) ? 0.30f : 0.20f;
						if (d_c > foot_pin) {
							py = (0.5f - Lerp_F(foot_pin, d_c, pw)) * CELL_SIDE;
						} else if (d_c < -0.29f) {
							py = (0.5f - Lerp_F(-0.29f, d_c, pw)) * CELL_SIDE;
						}
					}
				}
				float const mx = cos_q * px - sin_q * py + ox;
				float const my = sin_q * px + cos_q * py + oy;
				float const mz = corner.Pos[2];
				float rnx = cos_q * nx - sin_q * ny;
				float rny = sin_q * nx + cos_q * ny;
				float rnz = corner.Normal[2];

				if (can_displace) {
					Vec3 const d0 = eval_at(mx, my, mz);
					corner.Pos[0] = mx + d0.X;
					corner.Pos[1] = my + d0.Y;
					corner.Pos[2] = mz + d0.Z;

					// Tightened post-displacement BACKFILL_NONE guard (#67): compute exact displaced square-cell depth and clamp
					// uv.y >= 0.208f strictly inside d_sq >= -0.025f (plus wide outer-corner rsq guard below so even under max
					// +/-0.27 crest meander, NO edge crossing d_sq=0 can EVER dip below shader's 0.148 opaque floor!).
					{
						float const drx = corner.Pos[0] - ox;
						float const dry = corner.Pos[1] - oy;
						float const dlpx = cos_q * drx + sin_q * dry;
						float const dlpy = -sin_q * drx + cos_q * dry;
						float dsq = 0.0f;
						float rsq = 0.0f;
						float uv_floor = 0.0f;
						if (is_rim_b) {
							dsq = -0.5f - dlpy / CELL_SIDE;
							if (dsq >= -0.025f) uv_floor = 0.208f;
							else if (dsq >= -0.075f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						} else if (part.Type == CliffKit::PART_BI) {
							// Concave rear corner: ONLY (odx > 0 && ody > 0) is the low drop cell; seams along odx=0/ody=0 stay feathered!
							float const odx = dlpx / CELL_SIDE - 0.5f;
							float const ody = -0.5f - dlpy / CELL_SIDE;
							rsq = std::sqrt(odx * odx + ody * ody);
							if (odx >= 0.0f && ody >= 0.0f) dsq = rsq;
							else if (odx <= 0.0f && ody <= 0.0f) dsq = -rsq;
							else dsq = std::min(odx, ody);
							if (dsq >= -0.025f) uv_floor = 0.208f;
							else if (dsq >= -0.075f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						} else if (is_rim_corner) {
							// Convex rear corner (PART_BO): BOTH odx > 0 and ody > 0 enter BACKFILL_NONE drop cells (#91 widened rsq < 0.78f!).
							float const odx = dlpx / CELL_SIDE - 0.5f;
							float const ody = -0.5f - dlpy / CELL_SIDE;
							dsq = std::max(odx, ody);
							rsq = std::sqrt(odx * odx + ody * ody);
							if (dsq > 0.001f || (dsq >= -0.025f && rsq < 0.78f)) uv_floor = 0.208f;
							else if (dsq >= -0.075f && rsq < 0.82f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						} else if (is_corner_i) {
							dsq = std::min(0.5f + dlpx / CELL_SIDE, 0.5f - dlpy / CELL_SIDE);
							if (dsq >= -0.025f) uv_floor = 0.208f;
							else if (dsq >= -0.075f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						} else if (is_corner_o) {
							// Convex front corner (PART_O): BOTH odx > 0 and ody > 0 enter BACKFILL_NONE cliff cells (#91 widened rsq < 0.78f!).
							float const odx = dlpx / CELL_SIDE + 0.5f;
							float const ody = 0.5f - dlpy / CELL_SIDE;
							dsq = std::max(odx, ody);
							rsq = std::sqrt(odx * odx + ody * ody);
							if (dsq > 0.001f || (dsq >= -0.025f && rsq < 0.78f)) uv_floor = 0.208f;
							else if (dsq >= -0.075f && rsq < 0.82f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						} else {
							dsq = 0.5f - dlpy / CELL_SIDE;
							if (dsq >= -0.025f) uv_floor = 0.208f;
							else if (dsq >= -0.075f) uv_floor = Lerp_F(0.155f, 0.208f, (dsq + 0.075f) / 0.050f);
						}
						post_dsq.push_back(dsq);
						if (uv_floor > 0.0f) {
							corner.Uv[1] = std::max(corner.Uv[1], uv_floor);
						}
					}

					// Analytic 3x3 Jacobian cofactor normal transform n' = normalize(adj(I + J_D)^T * n).
					float const eps = 1.5f;
					float const inv2e = 0.5f / eps;
					Vec3 const dxp = eval_at(mx + eps, my, mz), dxm = eval_at(mx - eps, my, mz);
					Vec3 const dyp = eval_at(mx, my + eps, mz), dym = eval_at(mx, my - eps, mz);
					Vec3 const dzp = eval_at(mx, my, mz + eps), dzm = eval_at(mx, my, mz - eps);
					Vec3 const c0 = { 1.0f + (dxp.X - dxm.X) * inv2e, (dxp.Y - dxm.Y) * inv2e, (dxp.Z - dxm.Z) * inv2e };
					Vec3 const c1 = { (dyp.X - dym.X) * inv2e, 1.0f + (dyp.Y - dym.Y) * inv2e, (dyp.Z - dym.Z) * inv2e };
					Vec3 const c2 = { (dzp.X - dzm.X) * inv2e, (dzp.Y - dzm.Y) * inv2e, 1.0f + (dzp.Z - dzm.Z) * inv2e };
					auto const cross3 = [](Vec3 const & a, Vec3 const & b) -> Vec3 {
						return { a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
					};
					Vec3 const cof0 = cross3(c1, c2);
					Vec3 const cof1 = cross3(c2, c0);
					Vec3 const cof2 = cross3(c0, c1);
					float const nnx = cof0.X * rnx + cof1.X * rny + cof2.X * rnz;
					float const nny = cof0.Y * rnx + cof1.Y * rny + cof2.Y * rnz;
					float const nnz = cof0.Z * rnx + cof1.Z * rny + cof2.Z * rnz;
					float const nlen = std::sqrt(nnx * nnx + nny * nny + nnz * nnz);
					if (nlen > 1.0e-5f) {
						rnx = nnx / nlen;
						rny = nny / nlen;
						rnz = nnz / nlen;
					}
				} else {
					corner.Pos[0] = mx;
					corner.Pos[1] = my;
				}
				corner.Normal[0] = rnx;
				corner.Normal[1] = rny;
				corner.Normal[2] = rnz;
				Apply_Shade_Lift(corner.Normal);
				corner.Near = nearer;
				out.Corners.push_back(corner);
			}
			// Exact post-displacement triangle-edge crossing guard: guarantees every edge straddling d_sq=0
			// interpolates uv.y >= 0.160f (> shader's 0.148 opaque floor) with ZERO effect on plateau-only triangles!
			if (can_displace) {
				auto const check_edge = [&](uint32_t ia, uint32_t ib) {
					float const da = post_dsq[ia], db = post_dsq[ib];
					if ((da < -1.0e-4f && db > 1.0e-4f) || (db < -1.0e-4f && da > 1.0e-4f)) {
						uint32_t const iu = (da < 0.0f) ? ia : ib;
						uint32_t const iv = (da < 0.0f) ? ib : ia;
						float const du = post_dsq[iu], dv = post_dsq[iv];
						float const t = (-du) / (dv - du);
						float & u_v = out.Corners[first + iv].Uv[1];
						u_v = std::max(u_v, 0.208f);
						float & u_u = out.Corners[first + iu].Uv[1];
						if (u_u + t * (u_v - u_u) < 0.165f) {
							float const need = (0.165f - t * u_v) / std::max(1.0e-4f, 1.0f - t);
							u_u = std::max(u_u, std::min(need, 0.172f));
						}
					}
				};
				for (size_t k = 0; k + 2 < from.Indices.size(); k += 3) {
					uint32_t const i0 = from.Indices[k], i1 = from.Indices[k + 1], i2 = from.Indices[k + 2];
					check_edge(i0, i1);
					check_edge(i1, i2);
					check_edge(i2, i0);
				}
			}
			for (size_t k = 0; k + 2 < from.Indices.size(); k += 3) {
				if (mirror) {
					out.Indices.push_back(first + from.Indices[k]);
					out.Indices.push_back(first + from.Indices[k + 2]);
					out.Indices.push_back(first + from.Indices[k + 1]);
				} else {
					out.Indices.push_back(first + from.Indices[k]);
					out.Indices.push_back(first + from.Indices[k + 1]);
					out.Indices.push_back(first + from.Indices[k + 2]);
				}
			}

			// Zero-draw-call half-buried angular scree slabs along flared dry cliff toes AND weathered rock brow outcrops along crests!
			if (can_displace && !wet && is_rim_b && !(pin_l && pin_r)) {
				uint32_t seed = Hash_U32(part.X, part.Y, 64 * style + 8 * int(part.Turn) + 7, 3037u);
				auto const rf = [&seed]() -> float {
					seed = seed * 1664525u + 1013904223u;
					return float((seed >> 8) & 0xFFFFu) * (1.0f / 65536.0f);
				};
				if (rf() < 0.82f) {
					int const count = 1 + int(rf() < 0.55f);
					float const u_lo = pin_l ? 0.34f : 0.14f;
					float const u_hi = pin_r ? 0.66f : 0.86f;
					for (int b = 0; b < count && u_hi > u_lo; ++b) {
						float const u = Lerp_F(u_lo, u_hi, rf());
						float const d = Lerp_F(-0.28f, -0.01f, rf());
						float const lpx = (u - 0.5f) * CELL_SIDE;
						float const lpy = (-0.5f - d) * CELL_SIDE;
						float const mx = cos_q * lpx - sin_q * lpy + ox;
						float const my = sin_q * lpx + cos_q * lpy + oy;
						Vec3 const disp = eval_at(mx, my, 0.0f);
						float const r = (0.082f + 0.072f * rf()) * h_scale;
						float const rx = r * CELL_SIDE * (1.15f + 0.45f * rf());
						float const ry = r * CELL_SIDE * (0.72f + 0.32f * rf());
						float const rz = (0.030f + 0.030f * rf()) * CELL_SIDE * h_scale;
						Add_Talus_Rock(out, mx + disp.X, my + disp.Y, 0.012f * LEVEL_H + disp.Z, rx, ry, rz, rf() * 6.2831853f, seed ^ 0x5A3Cu, nearer, 0.23f, 0.40f);
					}
				}
			} else if (can_displace && !is_rim && !wet && part.Turn < 2 && !(pin_l && pin_r)
				&& part.Type != CliffKit::PART_TL && part.Type != CliffKit::PART_TR) {
				float const foot = Is_Wide_Slope(region, style) ? ((high == CliffKit::FULL) ? 0.72f : 0.56f)
					: ((high == CliffKit::FULL) ? 0.46f : 0.32f);
				float const top_z = LEVEL_H * float(high);
				uint32_t seed = Hash_U32(part.X, part.Y, int(part.Type) + 16 * int(part.Turn) + 64 * style, 2027u);
				auto const rf = [&seed]() -> float {
					seed = seed * 1664525u + 1013904223u;
					return float((seed >> 8) & 0xFFFFu) * (1.0f / 65536.0f);
				};
				bool const is_snow_geo = (cliff_geo == CLIFF_GEO_ALPINE_SNOW);
				auto const plant_slab = [&](float lpx_c, float lpy_c, float rad_c, float h_c) {
					float const lpx = lpx_c * CELL_SIDE;
					float const lpy = lpy_c * CELL_SIDE;
					float const mx = cos_q * lpx - sin_q * lpy + ox;
					float const my = sin_q * lpx + cos_q * lpy + oy;
					Vec3 const disp = eval_at(mx, my, 2.0f);
					float const rx = rad_c * h_scale * CELL_SIDE * (is_snow_geo ? (1.28f + 0.42f * rf()) : (1.05f + 0.40f * rf()));
					float const ry = rad_c * h_scale * CELL_SIDE * (is_snow_geo ? (1.05f + 0.35f * rf()) : (0.85f + 0.35f * rf()));
					float const rz = h_c * h_scale * CELL_SIDE * (is_snow_geo ? 0.52f : 1.0f);
					Add_Talus_Rock(out, mx + disp.X, my + disp.Y, -0.025f * CELL_SIDE, rx, ry, rz, rf() * 6.2831853f, seed ^ 0xA5A5u, nearer,
						is_snow_geo ? 0.85f : 0.72f, is_snow_geo ? 0.97f : 0.93f);
				};
				auto const plant_brow_outcrop = [&](float lpx_c, float lpy_c, float rad_c, float h_c) {
					float const lpx = lpx_c * CELL_SIDE;
					float const lpy = lpy_c * CELL_SIDE;
					float const mx = cos_q * lpx - sin_q * lpy + ox;
					float const my = sin_q * lpx + cos_q * lpy + oy;
					Vec3 const disp = eval_at(mx, my, top_z);
					float const rx = rad_c * h_scale * CELL_SIDE * (1.18f + 0.45f * rf());
					float const ry = rad_c * h_scale * CELL_SIDE * (0.72f + 0.34f * rf());
					float const rz = h_c * h_scale * CELL_SIDE;
					Add_Talus_Rock(out, mx + disp.X, my + disp.Y, top_z + 0.010f * LEVEL_H + disp.Z, rx, ry, rz, rf() * 6.2831853f, seed ^ 0x3C9Eu, nearer, 0.22f, 0.38f);
				};
				if (is_corner_i && part.Turn == 0) {
					int const count = 3 + int(rf() < 0.65f);
					for (int b = 0; b < count; ++b) {
						float const d1 = std::min(0.76f, foot + 0.04f + 0.24f * rf());
						float const d2 = std::min(0.76f, foot + 0.04f + 0.24f * rf());
						float const r = 0.085f + 0.075f * rf();
						plant_slab(-0.5f + d1, 0.5f - d2, r, r * (0.62f + 0.34f * rf()));
					}
				} else if (is_corner_o) {
					if (part.Turn == 0) {
						int const count = 3 + int(rf() < 0.55f);
						for (int b = 0; b < count; ++b) {
							float const a = 0.14f + 1.29f * rf();
							float const dist = std::min(0.76f, foot + 0.03f + 0.22f * rf());
							float const r = 0.075f + 0.068f * rf();
							plant_slab(-0.5f + dist * std::cos(a), 0.5f - dist * std::sin(a), r, r * (0.58f + 0.32f * rf()));
						}
					}
					// #63: Broad low-profile weathered bedrock cap slabs across the rounded NW headland corner (BOTH Turn=0 & Turn=1!),
					// bridging the top-right \/ valley (Turn=0) and rounding off the bottom-left > peninsula tip into PART_B (Turn=1)!
					if (has_crags) {
						int const bcnt = 2 + int(rf() < 0.65f);
						for (int b = 0; b < bcnt; ++b) {
							float const phi = 0.22f + 1.13f * ((float(b) + 0.25f + 0.50f * rf()) / float(bcnt));
							float const rho = 0.20f + 0.34f * rf();
							float const r = 0.125f + 0.085f * rf();
							plant_brow_outcrop(-0.5f - rho * std::sin(phi), 0.5f + rho * std::cos(phi), r, 0.022f + 0.022f * rf());
						}
					}
				} else if (!is_corner_i && !is_corner_o && (rf() < 0.90f)) {
					float const u_lo = pin_l ? 0.34f : 0.12f;
					float const u_hi = pin_r ? 0.66f : 0.88f;
					if (u_hi > u_lo) {
						int const count = 2 + int(rf() < 0.68f);
						float const cluster_u = Lerp_F(u_lo, u_hi, rf());
						for (int b = 0; b < count; ++b) {
							float const u = std::clamp(cluster_u + (rf() - 0.5f) * 0.34f, u_lo, u_hi);
							float const d = std::min(0.76f, foot + 0.02f + 0.28f * rf());
							float const r = (b == 0) ? (0.088f + 0.072f * rf()) : (0.056f + 0.054f * rf());
							// Wide, low-profile half-buried scree slabs along flared ramp (safe for passing vehicles).
							float const flat = Lerp_F(0.76f, 0.44f, Smooth_Step(0.46f, 0.76f, d));
							plant_slab(u - 0.5f, 0.5f - d, r, r * flat * (0.85f + 0.30f * rf()));
						}
						// #57: Low, half-buried weathered bedrock brow outcrops breaking straight top crests into natural rocky lobes!
						if (has_crags && rf() < 0.68f) {
							int const ocnt = 1 + int(rf() < 0.45f);
							for (int b = 0; b < ocnt; ++b) {
								float const u = Lerp_F(u_lo, u_hi, rf());
								float const d = Lerp_F(-0.26f, -0.05f, rf());
								float const r = 0.085f + 0.075f * rf();
								plant_brow_outcrop(u - 0.5f, 0.5f - d, r, 0.026f + 0.028f * rf());
							}
						}
					}
				}
			}
		}
	}


	// Fills in what follows from a body's parts.
	void Finish_Body(BodyClass & body)
	{
		int const row = CliffKit::Stock::Row(body.High);
		bool const rock_edge = _Kit->Stock.Relief[body.Style][row] && (!body.IsRim || _Kit->RimBCount[body.Style][row] > 0);
		uint8_t const cliff_geo = Cliff_Geo_Of(_Region, body.Style);
		uint64_t mix = 0xCBF29CE484222325ull;
		auto const add = [&mix](int value) { mix = (mix ^ uint64_t(uint32_t(value))) * 0x100000001B3ull; mix ^= mix >> 29; };
		add(body.Style);
		add(int(body.Anchor.X));
		add(int(body.Anchor.Y));
		add(body.Level);
		add(int(body.Wet));
		add(int(body.IsRim));
		add(int(rock_edge));
		add(int(cliff_geo));
		if (_SmoothH != nullptr) {
			for (int sy = -1; sy <= 1; ++sy) {
				for (int sx = -1; sx <= 1; ++sx) {
					add(int(std::lround(_SmoothH->Sample(float(body.Anchor.X + sx * 4), float(body.Anchor.Y + sy * 4)) * 64.0f)));
				}
			}
		}
		for (char const * p = _Region.Name; *p; ++p) add(*p);
		int box[4] = { 100000, 100000, -100000, -100000 };
		for (Part const & part : body.Parts) {
			int const dx = int(part.X) - int(body.Anchor.X);
			int const dy = int(part.Y) - int(body.Anchor.Y);
			int const cv = _Kit->Corner_Variant(part);
			for (int const value : { dx, dy, int(part.Type), int(part.Turn), int(part.High), int(part.Relief), int(part.Flags), cv }) {
				add(value);
			}
			int const px = (dx - dy) * (ISO_TILE_PIXEL_W / 2);
			int const py = (dx + dy) * (ISO_TILE_PIXEL_H / 2);
			box[0] = std::min(box[0], px - ISO_TILE_PIXEL_W);
			box[1] = std::min(box[1], py - ISO_TILE_PIXEL_H - LEVEL_PIXEL_H_1 * (CliffKit::FULL + 2));
			box[2] = std::max(box[2], px + ISO_TILE_PIXEL_W);
			box[3] = std::max(box[3], py + ISO_TILE_PIXEL_H + LEVEL_PIXEL_H_1);
		}
		if (body.Style == STYLE_BANK) {
			box[0] -= ISO_TILE_PIXEL_W;
			box[2] += ISO_TILE_PIXEL_W;
			box[3] += 2 * ISO_TILE_PIXEL_H;
		}
		std::copy(box, box + 4, body.Box);
		std::snprintf(body.Wanted, sizeof(body.Wanted), "CLFB_%08X%08X", unsigned(mix >> 32), unsigned(mix & 0xFFFFFFFFu));
		body.Make = [kit = _Kit, smooth_h = _SmoothH, region = _Region, style = body.Style, anchor = body.Anchor, level = body.Level, parts = body.Parts,
			high = body.High, is_rim = body.IsRim, wet = body.Wet, rock_edge, cliff_geo](GpuMeshMade & out) {
			Put_Together(*kit, smooth_h.get(), region, anchor, level, style, high, is_rim, wet, rock_edge, cliff_geo, parts, out);
			if (!is_rim && style != STYLE_BANK) {
				bool const has_crags = kit->Stock.Crags[style][CliffKit::Stock::Row(high)];
				Lean const lean = Lean_Of(region, style, high, has_crags);
				Cut_At(lean.Rise, out);
				Cut_At(lean.To, out);
			}
		};
	}


	/*
	 * Which cells leave out their picture: those the layout has taken, but none beside a part of a body that is not there yet.
	 */
	void Settle_Covered(void)
	{
		_Covered.assign(_Layout.Cells.size(), uint8_t(0));
		for (int const i : _Watched) {
			_Covered[size_t(i)] = _Layout.Covers(i % _Layout.W, i / _Layout.W) ? 1 : 0;
		}
		for (auto const & entry : _Bodies) {
			if (entry.second.Style == STYLE_BANK) {
				if (entry.second.Shown[0]) {
					for (Cell const & cell : entry.second.Lit) {
						_Covered[size_t(cell.Y) * _Layout.W + cell.X] = 2;
					}
				}
				continue;
			}
			if (entry.second.Shown[0] != '\0') {
				continue;
			}
			for (Part const & part : entry.second.Parts) {
				for (int y = std::max(int(part.Y) - 1, 0); y <= std::min(int(part.Y) + 1, _Layout.H - 1); y++) {
					for (int x = std::max(int(part.X) - 1, 0); x <= std::min(int(part.X) + 1, _Layout.W - 1); x++) {
						uint8_t & covered = _Covered[size_t(y) * size_t(_Layout.W) + size_t(x)];
						if (covered == 1) covered = 0;
					}
				}
			}
		}
	}


	/*
	 * Lays the walls anew from the cells as they were last looked at. Only bodies whose parts have changed are made again.
	 */
	void Lay_Bank(std::map<BodyKey, BodyClass> & bodies, int x, int y)
	{
		Cell const origin(x, y);
		CellClass const & cell = Map[origin];
		if (cell.SubTile != 0 || cell.ITType < ISOTILE_FIRST || int(cell.ITType) >= IsometricTileTypes.Count()) return;
		int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
		for (size_t i = 0; i < std::size(BANKS); ++i) {
			if (further != BANKS[i].Further) continue;
			int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[further].FirstTile;
			if (piece < 0 || piece >= BANKS[i].Count) return;
			size_t const index = i * BANK_STRIDE + piece;
			if (_Kit->Banks[index].Indices.empty()) return;
			auto const * set = static_cast<IsoTileSet const *>(IsometricTileTypes[cell.ITType]->Get_Image_Data());
			if (!set || set->Map_Width() <= 0 || set->Tile_Count() <= 0) return;
			// A clipped or repainted shore keeps all its original tiles.
			std::vector<Cell> cells;
			for (int k = 0; k < set->Tile_Count(); ++k) {
				Cell const at(x + k % set->Map_Width(), y + k / set->Map_Width());
				if (at.X >= _Layout.W || at.Y >= _Layout.H || !Map.Is_Valid(at) || Map[at].ITType != cell.ITType
					|| int(Map[at].SubTile) != k || Map[at].Height != cell.Height || Map[at].Ramp != RAMP_NONE) return;
				cells.push_back(at);
			}
			BodyClass & body = bodies[BodyKey(x / CHUNK, y / CHUNK, cell.Height, STYLE_BANK, 0, false)];
			body.Style = STYLE_BANK;
			body.Wet = true;
			body.Level = cell.Height;
			body.Anchor = Cell(x / CHUNK * CHUNK + CHUNK / 2, y / CHUNK * CHUNK + CHUNK / 2);
			body.Lit.insert(body.Lit.end(), cells.begin(), cells.end());
			Part part;
			part.Style = STYLE_BANK;
			part.Type = uint8_t(index);
			part.X = int16_t(x);
			part.Y = int16_t(y);
			body.Parts.push_back(part);
			return;
		}
	}


	// A complete mouth supplies the roof height for its neighbouring cliffs, never a replacement road or roof.
	bool Mark_Portal(int x, int y)
	{
		CellClass const & cell = Map[Cell(x, y)];
		TunnelSet::Tile const tile = IsometricTileTypeClass::Tunnel_At(cell.ITType);
		if (!tile.Is_Floor()) return false;
		int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
		bool const stock = further < 0;
		// Elevated railway hoods sit on a level 3x3 base with no matching cliff edge.
		if (HalfCliff::Is_ElevRail_Tunnel(further) || cell.SubTile != (stock ? 0 : 1)) return false;

		int const lanes = stock ? 3 : TunnelSet::Shape_Of_Further(further).Lanes;
		CliffKit::Portal const shape{ TunnelSet::OPEN_SOUTH - tile.Piece, lanes, stock };
		// A further set's first occupied slot is 1. The stock set starts at slot 0.
		int const left = x - int(!stock);
		auto const position = [&](int along, int row) { return Cell(left + shape.X(along, row), y + shape.Y(along, row)); };
		Cell const anchor = position(shape.Axis(), shape.LowRow());
		if (!Map.Is_Valid(anchor)) return false;
		int const level = Map[anchor].Height;
		std::array<std::pair<size_t, uint8_t>, 15> footprint;
		size_t count = 0;
		for (int along = 0; along < shape.Width(); ++along) {
			for (int row = 0; row < shape.Depth(); ++row) {
				if (!shape.Present(along, row)) continue;
				Cell const at = position(along, row);
				if (at.X < 0 || at.Y < 0 || at.X >= _Layout.W || at.Y >= _Layout.H || !Map.Is_Valid(at)) return false;
				CellClass const & own = Map[at];
				if (shape.Side(along)) {
					int const side = shape.AcrossX() ? TunnelSet::SIDE_OF_SOUTH : TunnelSet::SIDE_OF_EAST;
					if (IsometricTileTypeClass::Tunnel_At(own.ITType).Piece != side) return false;
				} else if (own.ITType != cell.ITType) {
					return false;
				}
				bool const high = shape.Plateau(row);
				bool raised = stock ? shape.Side(along) && high : high && (!shape.Front() || !shape.Lane(along));
				// Snow's TUNNEX02 carries the top of the side strip on its picture at road level.
				if (shape.Side(along) && high && own.Height == level) {
					IsoTileRecord const * art = own.Terrain_Art();
					if (art && art->Height == 0) raised = false;
				}
				if (int(own.SubTile) != shape.Sub(along, row) || own.Ramp != RAMP_NONE
					|| int(own.Height) != level + (raised ? CliffKit::FULL : 0)) return false;
				if (count == footprint.size()) return false;
				// The stock model is anchored under the roof, one cell behind the visible face.
				uint8_t surface = (high && !raised ? RAISED : 0) | (stock && shape.Front() ? STOCK_SIDE : 0);
				if (shape.Side(along) && high && !raised) surface |= PAINTED_RETURN;
				footprint[count++] = { size_t(at.Y) * _Layout.W + at.X, surface };
			}
		}
		for (size_t i = 0; i < count; ++i) {
			_Portal[footprint[i].first] = footprint[i].second;
		}
		return true;
	}


	void Continue_Face(Part & part)
	{
		if (part.Style == STYLE_BANK) return;
		if ((part.Type == CliffKit::PART_TL || part.Type == CliffKit::PART_TR)
			&& part.Style == STYLE_WALL && part.High == CliffKit::FULL && _SidesReady) {
			int const side = part.Turn + (part.Type == CliffKit::PART_TL ? 3 : 1);
			int const x = part.X + CliffKit::Layout::DX(side);
			int const y = part.Y + CliffKit::Layout::DY(side);
			if (x >= 0 && y >= 0 && x < _Layout.W && y < _Layout.H && (_Portal[size_t(y) * _Layout.W + x] & STOCK_SIDE)) {
				part.Type = CliffKit::PART_S;
			}
			return;
		}
		// #82 Fix 3: Fuse compatible natural styles sharing identical 15-station cross-sections (e.g. WALL <-> CRYST,
		// BAD/WALL <-> BAD/PALE) by converting boundary EL/ER end-caps back into open straight faces!
		if ((part.Type == CliffKit::PART_EL || part.Type == CliffKit::PART_ER) && part.Turn < 2) {
			int const row = CliffKit::Stock::Row(part.High);
			int const cls = Natural_Profile_Class(_Region, part.Style, _Kit->Stock.Crags[part.Style][row]);
			if (cls >= 0) {
				int const side = (part.Turn + (part.Type == CliffKit::PART_EL ? 3 : 1)) & 3;
				int const nx = part.X + CliffKit::Layout::DX(side);
				int const ny = part.Y + CliffKit::Layout::DY(side);
				if (nx >= 0 && ny >= 0 && nx < _Layout.W && ny < _Layout.H
					&& _Portal[size_t(ny) * _Layout.W + nx] == NO_PORTAL && _Layout.At(nx, ny).Kind != CliffKit::MOUTH) {
					CliffKit::Layout::Border const b = _Layout.Border_Of(nx, ny, part.Turn);
					if (b.Laid && b.High == part.High && b.Style >= 0 && b.Style < STYLE_COUNT
						&& Natural_Profile_Class(_Region, b.Style, _Kit->Stock.Crags[b.Style][row]) == cls) {
						part.Type = CliffKit::PART_S;
					}
				}
			}
		}
	}


	void Assign_Part_Flags(Part & part)
	{
		if (part.Style == STYLE_BANK) return;
		bool const is_rim = part.Type == CliffKit::PART_B || part.Type == CliffKit::PART_BI || part.Type == CliffKit::PART_BO;
		int const row = CliffKit::Stock::Row(part.High);
		bool const rock_edge = _Kit->Stock.Relief[part.Style][row];
		bool const sculpted_rim = rock_edge && _Kit->RimBCount[part.Style][row] > 0;
		if (is_rim && !sculpted_rim) return;
		if (rock_edge && part.Relief == 0u) {
			if ((part.Type == CliffKit::PART_S || part.Type == CliffKit::PART_SB || part.Type == CliffKit::PART_S2) && part.Turn < 2) {
				if (Hash_U32(part.X, part.Y, part.Turn, 911u) & 1u) part.Flags |= CliffKit::FLAG_MIRROR;
			} else if ((part.Type == CliffKit::PART_I || part.Type == CliffKit::PART_O) && part.Turn == 0) {
				if (Hash_U32(part.X, part.Y, part.Type, 977u) & 1u) part.Flags |= CliffKit::FLAG_MIRROR;
			} else if (part.Type == CliffKit::PART_B) {
				if (Hash_U32(part.X, part.Y, part.Turn, 947u) & 1u) part.Flags |= CliffKit::FLAG_MIRROR;
			}
		}

		int const part_cls = Natural_Profile_Class(_Region, part.Style, _Kit->Stock.Crags[part.Style][row]);
		auto const compatible_style = [&](int other_style) -> bool {
			if (other_style == part.Style) return true;
			if (part_cls < 0 || other_style < 0 || other_style >= STYLE_COUNT) return false;
			return Natural_Profile_Class(_Region, other_style, _Kit->Stock.Crags[other_style][row]) == part_cls;
		};

		auto const is_portal = [](int x, int y) {
			if (x < 0 || y < 0 || x >= _Layout.W || y >= _Layout.H) return true;
			return _Portal[size_t(y) * size_t(_Layout.W) + size_t(x)] != NO_PORTAL || _Layout.At(x, y).Kind == CliffKit::MOUTH;
		};
		auto const same_laid = [&](int x, int y, int side) {
			side &= 3;
			// Pin front <-> rear-rim prow transitions (orthogonal local_d axes & mixed PART_O/PART_I Turn 1/3)
			// so East/West prow tips close watertight with zero BACKFILL_NONE sliver.
			if ((side >= 2) != is_rim && _Kit->Stock.Is(part.Style, part.High, CliffKit::PART_B)) return false;
			int const hx = x - CliffKit::Layout::DX(side), hy = y - CliffKit::Layout::DY(side);
			if (is_portal(x, y) || is_portal(hx, hy)) return false;
			CliffKit::Layout::Border const b = _Layout.Border_Of(x, y, side);
			return b.High == part.High && compatible_style(b.Style) && b.Laid;
		};

		if (is_rim) {
			if (part.Type == CliffKit::PART_B) {
				int const qt = (part.Turn + 2) & 3;
				int const lx = part.X + CliffKit::Layout::DX(qt), ly = part.Y + CliffKit::Layout::DY(qt);
				auto const check_rim_end = [&](int along) {
					int const nhx = part.X + CliffKit::Layout::DX(along), nhy = part.Y + CliffKit::Layout::DY(along);
					int const nlx = lx + CliffKit::Layout::DX(along), nly = ly + CliffKit::Layout::DY(along);
					if (is_portal(nhx, nhy) || is_portal(nlx, nly)) return true;
					CliffKit::Ground const nh = _Layout.At(nhx, nhy), nl = _Layout.At(nlx, nly);
					if (nh.Kind == CliffKit::OFF_MAP || nl.Kind == CliffKit::OFF_MAP || CliffKit::Layout::Is_Other(nh) || CliffKit::Layout::Is_Other(nl)) return true;
					if (same_laid(nlx, nly, qt)) return false;
					if (same_laid(nhx, nhy, along)) return false;
					if (same_laid(lx, ly, (along + 2) & 3)) return false;
					return true;
				};
				if (check_rim_end((qt + 3) & 3)) part.Flags |= CliffKit::FLAG_PIN_LEFT;
				if (check_rim_end((qt + 1) & 3)) part.Flags |= CliffKit::FLAG_PIN_RIGHT;
			} else if (part.Type == CliffKit::PART_BO) {
				if (!same_laid(part.X, part.Y - 1, 2)) part.Flags |= CliffKit::FLAG_PIN_LEFT;
				if (!same_laid(part.X - 1, part.Y, 3)) part.Flags |= CliffKit::FLAG_PIN_RIGHT;
			} else if (part.Type == CliffKit::PART_BI) {
				if (!same_laid(part.X - 1, part.Y - 1, 2)) part.Flags |= CliffKit::FLAG_PIN_LEFT;
				if (!same_laid(part.X - 1, part.Y - 1, 3)) part.Flags |= CliffKit::FLAG_PIN_RIGHT;
			}
			return;
		}

		int const t = part.Turn;
		if (part.Type == CliffKit::PART_I) {
			int const rx = part.X + CliffKit::Layout::DX(t + 1), ry = part.Y + CliffKit::Layout::DY(t + 1);
			bool const r_ok = same_laid(rx, ry, t)
				|| (!is_portal(rx, ry) && same_laid(rx - CliffKit::Layout::DX(t), ry - CliffKit::Layout::DY(t), t + 1));
			if (!r_ok) part.Flags |= CliffKit::FLAG_PIN_RIGHT;
			int const lx = part.X + CliffKit::Layout::DX(t), ly = part.Y + CliffKit::Layout::DY(t);
			bool const l_ok = same_laid(lx, ly, t + 1)
				|| (!is_portal(lx, ly) && same_laid(lx - CliffKit::Layout::DX(t + 1), ly - CliffKit::Layout::DY(t + 1), t));
			if (!l_ok) part.Flags |= CliffKit::FLAG_PIN_LEFT;
		} else if (part.Type == CliffKit::PART_O) {
			int const lx = part.X + CliffKit::Layout::DX(t + 3), ly = part.Y + CliffKit::Layout::DY(t + 3);
			if (!same_laid(lx, ly, t)) part.Flags |= CliffKit::FLAG_PIN_LEFT;
			int const rx = part.X + CliffKit::Layout::DX(t + 2), ry = part.Y + CliffKit::Layout::DY(t + 2);
			if (!same_laid(rx, ry, t + 1)) part.Flags |= CliffKit::FLAG_PIN_RIGHT;
		} else {
			int const hx = part.X - CliffKit::Layout::DX(t), hy = part.Y - CliffKit::Layout::DY(t);
			auto const check_end = [&](int along, bool is_closed) {
				if (is_closed) return true;
				int const nx = part.X + CliffKit::Layout::DX(along), ny = part.Y + CliffKit::Layout::DY(along);
				int const nhx = hx + CliffKit::Layout::DX(along), nhy = hy + CliffKit::Layout::DY(along);
				if (is_portal(nx, ny) || is_portal(nhx, nhy)) return true;
				CliffKit::Ground const nl = _Layout.At(nx, ny), nh = _Layout.At(nhx, nhy);
				if (nl.Kind == CliffKit::OFF_MAP || nh.Kind == CliffKit::OFF_MAP || CliffKit::Layout::Is_Other(nl) || CliffKit::Layout::Is_Other(nh)) return true;
				if (same_laid(nx, ny, t)) return false;
				if (same_laid(nhx, nhy, along)) return false;
				if (nl.Level >= _Layout.At(hx, hy).Level && same_laid(part.X, part.Y, along + 2)) return false;
				return true;
			};
			if (check_end((t + 3) & 3, part.Type == CliffKit::PART_TL || part.Type == CliffKit::PART_EL)) {
				part.Flags |= CliffKit::FLAG_PIN_LEFT;
			}
			if (check_end((t + 1) & 3, part.Type == CliffKit::PART_TR || part.Type == CliffKit::PART_ER)) {
				part.Flags |= CliffKit::FLAG_PIN_RIGHT;
			}
		}
	}


	void Lay_Walls(void)
	{
		std::map<BodyKey, BodyClass> bodies;
		_GroundFrom.assign(_Layout.Cells.size(), -1);
		_Portal.assign(_Layout.Cells.size(), NO_PORTAL);
		int portals = 0;
		for (int y = 0; y < _Layout.H; ++y) {
			for (int x = 0; x < _Layout.W; ++x) {
				if (_Layout.At(x, y).Kind == CliffKit::MOUTH && Mark_Portal(x, y)) ++portals;
			}
		}

		// Presentation-only Tokyo natural cliff routing: promote whole green-park / hillside STYLE_WALL components
		// (0 adjacent tunnels, <25% urban-adjacent cells, >=6 cells) to STYLE_BLUFF (Miura/Kazusa Kanto geology),
		// leaving downtown concrete walls, canals, and retaining structures 100% crisp and architectural!
		std::vector<size_t> tokyo_bluffs;
		if (Scen->Theater == THEATER_TOKYO && _Kit->Stock.Can(STYLE_BLUFF, CliffKit::FULL)
			&& _Kit->Stock.Can(STYLE_BLUFF, CliffKit::HALF)) {
			auto const is_urban_further = [](int f) -> bool {
				return f == HalfCliff::FURTHER_WIDE_ROADS || f == HalfCliff::FURTHER_NARROW_ROADS
					|| f == HalfCliff::FURTHER_WIDE_CROSSWALKS || f == HalfCliff::FURTHER_NARROW_CROSSWALKS
					|| f == HalfCliff::FURTHER_AIRPORT_RUNWAY || f == HalfCliff::FURTHER_AIRPORT_TAXIWAY
					|| f == HalfCliff::FURTHER_AIRPORT_APRON || f == HalfCliff::FURTHER_QUARANTINE_PAD
					|| f == HalfCliff::FURTHER_CREEKS || f == HalfCliff::FURTHER_SEA_WALLS
					|| f == HalfCliff::FURTHER_SEA_PATHS || f == HalfCliff::FURTHER_RETAINING_WALLS;
			};
			auto const is_paved_tile = [](IsometricTileTypeClass const * tile) -> bool {
				int const sb = tile->TileSetBaseID;
				auto const in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
				return in_set(IsometricTileTypeClass::PaveTile)
					|| in_set(IsometricTileTypeClass::MiscPaveTile)
					|| in_set(IsometricTileTypeClass::PavedRoads)
					|| in_set(IsometricTileTypeClass::PavedRoadEnds)
					|| in_set(IsometricTileTypeClass::PavedRoadSlopes)
					|| in_set(IsometricTileTypeClass::Medians)
					|| in_set(IsometricTileTypeClass::ClearToPaveLat);
			};
			int const w = _Layout.W, h = _Layout.H;
			std::vector<uint8_t> visited(_Layout.Cells.size(), uint8_t(0));
			std::vector<int> queue;
			int bluff_comps = 0, bluff_cells = 0, wall_comps = 0, wall_cells = 0;
			for (int sy = 0; sy < h; ++sy) {
				for (int sx = 0; sx < w; ++sx) {
					size_t const start = size_t(sy) * size_t(w) + size_t(sx);
					if (visited[start] || _Layout.Cells[start].Kind != CliffKit::STYLE_FIRST + STYLE_WALL) continue;
					queue.clear();
					queue.push_back(int(start));
					visited[start] = 1;
					size_t qhead = 0;
					bool has_tunnel = false;
					int urban_adj = 0;
					while (qhead < queue.size()) {
						int const idx = queue[qhead++];
						int const cx = idx % w, cy = idx / w;
						for (int dy = -1; dy <= 1; ++dy) {
							for (int dx = -1; dx <= 1; ++dx) {
								if (dx == 0 && dy == 0) continue;
								int const nx = cx + dx, ny = cy + dy;
								if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
								size_t const ni = size_t(ny) * size_t(w) + size_t(nx);
								if (!visited[ni] && _Layout.Cells[ni].Kind == CliffKit::STYLE_FIRST + STYLE_WALL) {
									visited[ni] = 1;
									queue.push_back(int(ni));
								}
							}
						}
						bool cell_urban = false;
						for (int dy = -2; dy <= 2 && (!has_tunnel || !cell_urban); ++dy) {
							for (int dx = -2; dx <= 2; ++dx) {
								int const nx = cx + dx, ny = cy + dy;
								if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
								size_t const ni = size_t(ny) * size_t(w) + size_t(nx);
								if (_Layout.Cells[ni].Kind == CliffKit::MOUTH || _Portal[ni] != NO_PORTAL) {
									has_tunnel = true;
									cell_urban = true;
									continue;
								}
								if (cell_urban) continue;
								Cell const at(nx, ny);
								if (!Map.Is_Valid(at)) continue;
								CellClass const & cc = Map[at];
								if (cc.Cell_Building() != NULL) {
									cell_urban = true;
									continue;
								}
								LandType const land = cc.Land_Type();
								if (land == LAND_ROAD || land == LAND_RAILROAD) {
									cell_urban = true;
									continue;
								}
								int const f = IsometricTileTypeClass::Further_Set(cc.ITType);
								if (is_urban_further(f)) {
									cell_urban = true;
									continue;
								}
								int const ttype = int(cc.ITType);
								if (ttype >= 0 && ttype < IsometricTileTypes.Count() && IsometricTileTypes[ttype] != NULL && cc.ITType != ISOTILE_INVALID) {
									IsometricTileTypeClass const * const tile = IsometricTileTypes[ttype];
									if (is_paved_tile(tile)) {
										cell_urban = true;
										continue;
									}
									IsometricTileType const dirt_slopes = IsometricTileTypeClass::DirtRoadSlopes;
									bool const dirt = cc.Is_Tile_Dirt_Road() || cc.Is_Tile_Footpath()
										|| (dirt_slopes != ISOTILE_INVALID && cc.ITType >= dirt_slopes && cc.ITType < dirt_slopes + 8);
									bool const water = (land == LAND_WATER);
									bool const natural_feature = (cc.Ramp != RAMP_NONE)
										|| HalfCliff::Is_Full_Slope(f) || HalfCliff::Is_Half_Slope(f)
										|| HalfCliff::Is_Walk_Path(f)
										|| f == HalfCliff::FURTHER_SLOPE_FEET || f == HalfCliff::FURTHER_GRAVEL_FEET
										|| f == HalfCliff::FURTHER_FOREST_FEET || f == HalfCliff::FURTHER_PALE_GRAVEL_FEET
										|| f == HalfCliff::FURTHER_GROWTH_FEET
										|| f == HalfCliff::FURTHER_LANDSLIDES || f == HalfCliff::FURTHER_EAST_LANDSLIDES
										|| f == HalfCliff::FURTHER_CURVED_RAMPS || f == HalfCliff::FURTHER_BEACH
										|| land == LAND_ROUGH || land == LAND_BEACH || land == LAND_ROCK;
									if (!water && !dirt && !natural_feature && !cc.Is_Tile_Cliff()
										&& land != LAND_WATER && land != LAND_ICE && !tile->IsAllowBuilding) {
										cell_urban = true;
									}
								}
							}
						}
						if (cell_urban) ++urban_adj;
					}
					if (!has_tunnel && queue.size() >= 6u && size_t(urban_adj) * 4u < queue.size()) {
						for (int const idx : queue) {
							_Layout.Cells[size_t(idx)].Kind = uint8_t(CliffKit::STYLE_FIRST + STYLE_BLUFF);
							tokyo_bluffs.push_back(size_t(idx));
						}
						++bluff_comps;
						bluff_cells += int(queue.size());
					} else {
						++wall_comps;
						wall_cells += int(queue.size());
					}
				}
			}
			DebugString("[CLIFF3D] TKY natural routing: %d BLUFF comps (%d cells), %d urban WALL comps (%d cells)\n",
				bluff_comps, bluff_cells, wall_comps, wall_cells);
		}

		// A road below a tunnel roof would otherwise leave a false rim across the top of the cliff.
		for (size_t i = 0; i < _Portal.size(); ++i) {
			if (_Portal[i] & RAISED) _Layout.Cells[i].Level += CliffKit::FULL;
		}
		// Build continuous map-space smoothed elevation field (_SmoothH, 3 passes of 5-tap [1,4,6,4,1]/16 Gaussian blur)
		// so Eval_Cliff_Disp curves 90-deg mesa corners, I-O-I-O staircases, and rear rims into sweeping geological contours!
		{
			std::shared_ptr<SmoothField> sf = std::make_shared<SmoothField>();
			int const fw = _Layout.W, fh = _Layout.H;
			sf->W = fw;
			sf->H = fh;
			sf->Data.resize(_Layout.Cells.size(), 0.0f);
			for (size_t i = 0; i < _Layout.Cells.size(); ++i) {
				sf->Data[i] = float(_Layout.Cells[i].Level);
			}
			std::vector<float> tmp(_Layout.Cells.size(), 0.0f);
			auto const at_buf = [fw, fh](std::vector<float> const & buf, int x, int y) {
				return buf[size_t(std::clamp(y, 0, fh - 1)) * size_t(fw) + size_t(std::clamp(x, 0, fw - 1))];
			};
			for (int pass = 0; pass < 3; ++pass) {
				for (int y = 0; y < fh; ++y) {
					for (int x = 0; x < fw; ++x) {
						tmp[size_t(y) * size_t(fw) + size_t(x)] = (
							at_buf(sf->Data, x - 2, y)
							+ 4.0f * at_buf(sf->Data, x - 1, y)
							+ 6.0f * at_buf(sf->Data, x, y)
							+ 4.0f * at_buf(sf->Data, x + 1, y)
							+ at_buf(sf->Data, x + 2, y)
						) * 0.0625f;
					}
				}
				for (int y = 0; y < fh; ++y) {
					for (int x = 0; x < fw; ++x) {
						sf->Data[size_t(y) * size_t(fw) + size_t(x)] = (
							at_buf(tmp, x, y - 2)
							+ 4.0f * at_buf(tmp, x, y - 1)
							+ 6.0f * at_buf(tmp, x, y)
							+ 4.0f * at_buf(tmp, x, y + 1)
							+ at_buf(tmp, x, y + 2)
						) * 0.0625f;
					}
				}
			}
			_SmoothH = sf;
		}
		_Layout.Lay(_Kit->Stock);
		_Layout.Vary_Rock(_Kit->Stock);
		CliffKit::Growth growth;
		for (int style = 0; style < STYLE_COUNT; style++) {
			PlantList const list = Plants_Of(style);
			growth.Top[style] = uint8_t(list.Top);
			growth.Ledge[style] = uint8_t(list.Ledge);
		}
		_Layout.Grow(growth, _LedgeCount);
		for (size_t i = 0; i < _Portal.size(); ++i) {
			if (_Portal[i] & RAISED) _Layout.Cells[i].Level -= CliffKit::FULL;
		}

		for (Part part : _Layout.Parts) {
			Continue_Face(part);
			Assign_Part_Flags(part);
			bool const is_rim = part.Type == CliffKit::PART_B || part.Type == CliffKit::PART_BI || part.Type == CliffKit::PART_BO;
			int const cx = int(part.X) / CHUNK;
			int const cy = int(part.Y) / CHUNK;
			BodyClass & body = bodies[BodyKey(cx, cy, part.Level, part.Style, part.High, is_rim)];
			body.High = part.High;
			body.IsRim = is_rim;
			body.Wet = !is_rim && part.Style == STYLE_COAST;
			body.Style = part.Style;
			body.Level = part.Level;
			body.Anchor = Cell(cx * CHUNK + CHUNK / 2, cy * CHUNK + CHUNK / 2);
			body.Parts.push_back(part);
			body.Lit.push_back(Cell(part.X, part.Y));
			if (part.Type != CliffKit::PART_O && !is_rim) {
				// The hill behind it: the wall reaches from one to the other and takes the middle of the two.
				body.Lit.push_back(Cell(part.X - CliffKit::Layout::DX(part.Turn), part.Y - CliffKit::Layout::DY(part.Turn)));
			}
		}
		// Restore STYLE_WALL in _Layout.Cells after layout/flags so Follow_Map()'s Look_At() stays 100% idempotent!
		for (size_t const idx : tokyo_bluffs) {
			_Layout.Cells[idx].Kind = uint8_t(CliffKit::STYLE_FIRST + STYLE_WALL);
		}
		if (_Kit->HasBanks) {
			for (int y = 0; y < _Layout.H; ++y) {
				for (int x = 0; x < _Layout.W; ++x) {
					if (Map.Is_Valid(Cell(x, y))) Lay_Bank(bodies, x, y);
				}
			}
		}
		int counts[CliffKit::FORMATIONS] = {};
		int crags[4] = {};
		for (Part const & part : _Layout.Parts) {
			if (part.Relief > CliffKit::RUN_PARTS) {
				int const index = part.Relief - CliffKit::RUN_PARTS - 1;
				for (int i = 0; i < CliffKit::CRAGS; ++i) {
					if (index == CliffKit::CRAG_START[i]) ++crags[CliffKit::CRAG_START[i + 1] - index - 2];
				}
			} else if (part.Relief) {
				++counts[(part.Relief - 1) / CliffKit::RUN_LENGTH];
			}
		}
		DebugString("[CLIFF3D] %s: formations by width 2-5: %d %d %d %d\n", _Region.Name, crags[0], crags[1], crags[2], crags[3]);
		DebugString("[CLIFF3D] %s: relief faces %d shelves, %d columns, %d slides\n", _Region.Name, counts[0], counts[1], counts[2]);
		int banks = 0;
		for (auto & entry : bodies) {
			if (entry.second.Style == STYLE_BANK) banks += int(entry.second.Parts.size());
			auto const before = _Bodies.find(entry.first);
			Finish_Body(entry.second);
			if (before != _Bodies.end() && std::strcmp(before->second.Shown, entry.second.Wanted) == 0) {
				std::copy(before->second.Shown, before->second.Shown + sizeof(before->second.Shown), entry.second.Shown);
			}
		}
		_Bodies.swap(bodies);
		DebugString("[CLIFF3D] %s: %d/%d borders, %d banks, %d bodies, %d portals\n", _Region.Name, _Layout.Taken, _Layout.Borders, banks, int(_Bodies.size()), portals);

		_Watched.clear();
		std::vector<uint8_t> near_wall(_Layout.Cells.size(), uint8_t(0));
		for (int y = 0; y < _Layout.H; y++) {
			for (int x = 0; x < _Layout.W; x++) {
				if (_Layout.At(x, y).Kind == CliffKit::MOUTH) {
					near_wall[size_t(y) * _Layout.W + x] = 1;
				}
				if (CliffKit::Layout::Is_Style(_Layout.At(x, y))) {
					int const at = y * _Layout.W + x;
					// Both halves of WCLIFF can have LAND_ROCK. Only its raised subtiles may borrow dry ground.
					bool dry = true;
					if (_Layout.At(x, y).Kind == CliffKit::STYLE_FIRST + STYLE_COAST) {
						CellClass const & cell = Map[Cell(x, y)];
						IsoTileRecord const * art = cell.Terrain_Art();
						LandType const land = cell.Land_Type();
						dry = art != NULL && art->Height > 0 && land != LAND_WATER && land != LAND_BEACH && land != LAND_ICE;
					}
					_GroundFrom[size_t(at)] = _Layout.Covers(x, y) && dry ? Find_Ground(x, y) : -1;
					for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, _Layout.H - 1); ny++) {
						for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, _Layout.W - 1); nx++) {
							near_wall[size_t(ny) * size_t(_Layout.W) + size_t(nx)] = 1;
						}
					}
				}
			}
		}
		for (size_t i = 0; i < near_wall.size(); i++) {
			if (near_wall[i] != 0) {
				_Watched.push_back(int(i));
			}
		}
		Settle_Covered();
	}


	/*
	 * Follows the map: all of it when it is a new one, else the cells of the walls and a few rows of the rest.
	 */
	void Follow_Map(void)
	{
		static ScenarioClass const * _last_scen = NULL;
		static Rect _last_rect;
		static long _last_frame = -1;

		int const side = std::min(Map.MapRect.Width + Map.MapRect.Height + 1, int(MAP_CELL_W));
		if (side <= 1) {
			return;
		}
		bool changed = false;
		if (_Stale || Scen != _last_scen || Map.MapRect != _last_rect || long(Frame) < _last_frame || _Layout.W != side) {
			if (Scen != _last_scen || Map.MapRect != _last_rect || _Layout.W != side) {
				_Bodies.clear();
			}
			_Layout.Size(side, side);
			for (int y = 0; y < side; y++) {
				for (int x = 0; x < side; x++) {
					Look_At(x, y);
				}
			}
			_ScanRow = 0;
			_WatchAt = 0;
			_Stale = false;
			changed = true;
		} else {
			int const watch = int(_Watched.size()) / WATCH_ROUND + 1;
			for (int n = 0; n < watch && !_Watched.empty(); n++) {
				_WatchAt = (_WatchAt + 1) % int(_Watched.size());
				int const at = _Watched[size_t(_WatchAt)];
				changed = Look_At(at % side, at / side) || changed;
			}
			for (int row = 0; row < SCAN_ROWS; row++) {
				_ScanRow = (_ScanRow + 1) % side;
				for (int x = 0; x < side; x++) {
					changed = Look_At(x, _ScanRow) || changed;
				}
			}
			if (changed) {
				// A cliff falls as a whole: what changed with this cell is taken in at once, not a few cells each picture.
				for (int const at : _Watched) {
					Look_At(at % side, at / side);
				}
			}
		}
		_last_scen = Scen;
		_last_rect = Map.MapRect;
		_last_frame = long(Frame);
		if (changed) {
			Lay_Walls();
		}
	}


	/*
	 * The middle of a cell in the view, with its ground at this level.
	 */
	Point2D Foot_Of(Cell const & cell, int level)
	{
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(Coord_Whole(Coord(cell)), pixel);
		return(Point2D(pixel.X, pixel.Y + ISO_TILE_PIXEL_H / 2 - LEVEL_PIXEL_H_1 * level));
	}


	// A body's origin.
	Point2D Foot_Of(BodyClass const & body)
	{
		return(Foot_Of(body.Anchor, body.Level));
	}


	/*
	 * Is the ground of any cell of a body drawn, below its walls or on the hill behind them?
	 */
	bool Is_Shown(BodyClass const & body, std::function<bool(Cell const &)> const & shows)
	{
		if (body.Style == STYLE_BANK) {
			return std::any_of(body.Lit.begin(), body.Lit.end(), shows);
		}
		for (Part const & part : body.Parts) {
			Cell const own(part.X, part.Y);
			Cell hill(part.X - CliffKit::Layout::DX(part.Turn), part.Y - CliffKit::Layout::DY(part.Turn));
			if (part.Type == CliffKit::PART_O) {
				hill = Cell(hill.X - CliffKit::Layout::DX(part.Turn + 1), hill.Y - CliffKit::Layout::DY(part.Turn + 1));
			}
			if (shows(own) || (!body.IsRim && Map.Is_Valid(hill) && shows(hill))) {
				return(true);
			}
		}
		return(false);
	}


	bool In_Reach(BodyClass const & body, Point2D const & foot, int margin)
	{
		return(foot.X + body.Box[2] > -margin && foot.X + body.Box[0] < TacticalRect.Width + margin
			&& foot.Y + body.Box[3] > -margin && foot.Y + body.Box[1] < TacticalRect.Height + margin);
	}


	/*
	 * Asks for a body as the map wants it now. True when what is shown has changed.
	 */
	bool Ask_For(BodyClass & body)
	{
		if (GpuMesh_Has_Made(body.Wanted, body.Make)) {
			if (std::strcmp(body.Shown, body.Wanted) == 0) {
				return(false);
			}
			bool const is_first = body.Shown[0] == '\0';
			std::copy(body.Wanted, body.Wanted + sizeof(body.Wanted), body.Shown);
			return(is_first);
		}
		int count = 0;
		int parents[GpuMeshPose::RIG_NODES_MAX] = {};
		float pivots[GpuMeshPose::RIG_NODES_MAX][3] = {};
		char const * names[GpuMeshPose::RIG_NODES_MAX] = {};
		if (body.Shown[0] != '\0' && !GpuMesh_Node_List(body.Shown, count, parents, pivots, names)) {
			body.Shown[0] = '\0';		// Thrown out to make room.
			return(true);
		}
		return(false);
	}


	/*
	 * The light of a cell as its raised picture takes it (tunnel3d.cpp has the same).
	 */
	LightConvertClass * Light_Of(CellClass & cell, int & brightness)
	{
		if (cell.Drawer == NULL) {
			cell.Init_Drawer();
		}
		LightConvertClass * drawer = cell.Drawer;
		brightness = cell.AltBrightness;
		if (GpuSprite_Light_Frame()) {
			int plain = cell.Brightness;
			int tile = cell.TileBrightness;
			int red = cell.RedTint;
			int green = cell.GreenTint;
			int blue = cell.BlueTint;
			cell.Pick_Gpu_Base_Drawer(drawer, plain, tile, brightness, red, green, blue);
			if (drawer == NULL) {
				drawer = cell.Drawer;
			}
		}
		return(drawer);
	}


	/*
	 * The mean light of some cells, such as those of a body. With the light pass on it is the light of the hour and the height alone, the same all over the
	 * body; the lamps come on top, pixel by pixel. False without any.
	 */
	bool Light(GpuMeshInstance & inst, std::span<Cell const> cells)
	{
		int const LIT_MOST = 8;
		float sum[3] = {};
		int count = 0;
		size_t const step = std::max<size_t>(cells.size() / LIT_MOST, 1);
		for (size_t i = 0; i < cells.size(); i += step | 1u) {		// Odd, so that low and high cells come in turn.
			if (!Map.Is_Valid(cells[i])) {
				continue;
			}
			int brightness = 0;
			LightConvertClass const * const drawer = Light_Of(Map[cells[i]], brightness);
			if (drawer == NULL) {
				continue;
			}
			bool const ion = drawer->UseIonLighting;
			int const tint[3] = {
				ion ? drawer->IonRedTint : drawer->NormalRedTint,
				ion ? drawer->IonGreenTint : drawer->NormalGreenTint,
				ion ? drawer->IonBlueTint : drawer->NormalBlueTint
			};
			for (int channel = 0; channel < 3; channel++) {
				sum[channel] += std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f) * float(tint[channel]) / 1000.0f;
			}
			count++;
		}
		if (count == 0) {
			return(false);
		}
		for (int channel = 0; channel < 3; channel++) {
			inst.Light[channel] = sum[channel] / float(count);
		}
		float stretch = 1.0f;
		float snow_day = 0.0f;
		GpuSprite_Get_Painted_Shadow(inst.ShadowDark, stretch, snow_day);
		inst.FixtureScale = Building3D::Bridge_Lamps();
		inst.NightWindow = inst.FixtureScale;
		return(true);
	}


	// The far model of a tree, for it is small enough here at every zoom.
	TerrainTypeClass const * Plant_Model(PlantKind const & kind, TreeMesh::Model & model, int stage = 0)
	{
		TerrainType const type = TerrainTypeClass::From_Name(kind.Type);
		if (type == TERRAIN_NONE) return NULL;
		TerrainTypeClass const * tree = TerrainTypes[type];
		for (int i = 0; i < stage; ++i) {
			TerrainTypeClass const * next = TiberiumFlora::Next(tree);
			if (next == NULL) break;
			tree = next;
		}
		if (!TreeMesh::Find(*tree, tree == TerrainTypes[type] ? kind.Form : 0, model)) {
			return(NULL);
		}
		if (model.HasFar && std::strlen(model.Key) + 4 <= sizeof(model.Key) && std::strlen(model.Path) + 4 <= sizeof(model.Path)) {
			std::strcat(model.Key, "_LO");
			std::strcat(model.Path, "_LO");
		}
		model.HasFar = false;
		return(tree);
	}


	/*
	 * The plants on the hill along the walls and on the ledges, where the pictures that had them are gone.
	 */
	void Draw_Plants(Rect const & cliprect, std::function<bool(Cell const &)> const & shows)
	{
		bool const far_zoom = Camera_Zoom() <= 1;
		int const MARGIN = 40;
		WeatheringState const weathering = Gpu_Weathering_For_Overlay(false);
		WeatheringScope const weather(weathering, weathering.active);
		for (CliffKit::Plant const & plant : _Layout.Plants) {
			if (GpuMesh_Remaining_Room() <= TreeMesh::ROOM_FOR_OTHERS) {
				return;
			}
			if (far_zoom && (plant.Ledge >= 0 || (plant.Pick & 3u) == 0u)) {
				continue;
			}
			Cell const cell(plant.X, plant.Y);
			if (_Covered[size_t(plant.Y) * size_t(_Layout.W) + size_t(plant.X)] == 0) {
				continue;
			}
			float x = plant.Along;
			float y = plant.Off;
			float up = float(plant.Level);
			if (plant.Ledge >= 0) {
				LedgePlace const & ledge = _Ledges[CliffKit::Stock::Row(plant.High)][plant.Ledge];
				float const out = ledge.Out - 0.5f;
				x = out * float(CliffKit::Layout::DX(plant.Turn)) + plant.Along * float(CliffKit::Layout::DX(plant.Turn + 1));
				y = out * float(CliffKit::Layout::DY(plant.Turn)) + plant.Along * float(CliffKit::Layout::DY(plant.Turn + 1));
				up += ledge.Up;
			}
			Point2D const middle = Foot_Of(cell, 0);
			float const px = float(middle.X) + (x - y) * float(ISO_TILE_PIXEL_W / 2);
			float const py = float(middle.Y) + (x + y) * float(ISO_TILE_PIXEL_H / 2) - up * float(LEVEL_PIXEL_H_1);
			if (px < -float(MARGIN) || py < -float(MARGIN) || px > float(TacticalRect.Width + MARGIN) || py > float(TacticalRect.Height + MARGIN) || !shows(cell)) {
				continue;
			}
			PlantList const list = Plants_Of(plant.Style);
			if (list.Count == 0) continue;
			int const stage = GpuTerrain_Cliff_Stage(plant.X, plant.Y);
			TreeMesh::Model model;
			TerrainTypeClass const * const type = Plant_Model(list.Kinds[plant.Pick % uint32_t(list.Count)], model, stage);
			if (stage && type) TreeMesh::Request(model);
			GpuMeshInstance inst;
			if (type == NULL || !Light(inst, { &cell, 1 })) {
				continue;
			}
			if (type->IsTheater) {
				float day[4];
				TheaterDayLift.Row(1.0f - float(IonStormClass::Render_Night_Level()) / 1024.0f, day);
				for (float & channel : inst.Light) {
					channel *= day[0];
				}
			}
			inst.FixtureScale = 1.0f;
			inst.CastShadow = false;
			inst.GroundShadowOff = true;
			inst.DrawX = px;
			inst.DrawY = py;
			Set_Mesh_Clip(inst, cliprect);
			inst.ZAdjust = -NEARER - 1 - int(up * float(LEVEL_PIXEL_H_1) + 0.5f);
			inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;
			// Turned any way, so that two of a kind side by side are not the same.
			GpuMeshPose::Mat34 root = GpuMeshPose::Mat34::RotZ(float((plant.Pick >> 8) & 255u) / 255.0f * 6.2831853f);
			float const size = (PLANT_SIZE + PLANT_MORE * float((plant.Pick >> 16) & 255u) / 255.0f) * (far_zoom ? 1.12f : 1.0f);
			for (int row = 0; row < 3; row++) {
				for (int column = 0; column < 3; column++) {
					root.M[row * 4 + column] *= (column == 2) ? size * PLANT_LOW : size;
				}
			}
			inst.Parts = &root;
			inst.PartCount = 1;
			TreeMesh::Draw(*type, model, plant.X, plant.Y, inst);
		}
	}
}


void Cliff3D::Read_Map(void)
{
	_LoggedSides = false;
	_LoggedRoof = false;
	_Stale = true;
	_Ready = false;
}


void Cliff3D::Update(void)
{
	_Ready = false;
	if (!Options.Cliffs3D || Scen == NULL || !GpuSprite_Skip_Cpu || !Building3D::Enabled() || GpuSprite_Ghost_Open()
		|| !GpuMesh_Has_Room() || !GpuTerrain_World_View_Active() || !ShroudFX_Replaces_Edges() || !Kit_Loaded()) {
		return;
	}
	Follow_Map();
	if (_Bodies.empty()) {
		return;
	}

	for (int style = 0; style < STYLE_COUNT; ++style) {
		PlantList const list = Plants_Of(style);
		for (int i = 0; i < list.Count; i++) {
			TreeMesh::Model model;
			if (Plant_Model(list.Kinds[i], model) != NULL) {
				TreeMesh::Request(model);
			}
		}
	}

	int in_view = 0;
	bool changed = false;
	int at = 0;
	int const spare = _SpareAt++ % int(_Bodies.size());
	for (auto & entry : _Bodies) {
		BodyClass & body = entry.second;
		Point2D const foot = Foot_Of(body);
		if (In_Reach(body, foot, 0)) {
			in_view++;
			changed = Ask_For(body) || changed;
		} else if (In_Reach(body, foot, VIEW_MARGIN)) {
			GpuMeshAsking const asking(GpuMeshAsking::AHEAD);
			changed = Ask_For(body) || changed;
		} else if (at == spare) {
			// The rest of the map while nothing else is to be done, so that a far view finds its walls ready.
			GpuMeshAsking const asking(GpuMeshAsking::SPARE);
			changed = Ask_For(body) || changed;
		}
		at++;
	}
	if (changed) {
		Settle_Covered();
	}
	_Ready = GpuMesh_Remaining_Room() >= in_view + ROOM_WANTED;
}


bool Cliff3D::Covers(CellClass const & cell)
{
	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	return(_Ready && x >= 0 && y >= 0 && x < _Layout.W && y < _Layout.H && _Covered[size_t(y) * size_t(_Layout.W) + size_t(x)] != 0);
}


bool Cliff3D::Water_Face(CellClass const & cell)
{
	return Covers(cell) && (_Covered[size_t(cell.CellID.Y) * _Layout.W + cell.CellID.X] == 2
		|| _Layout.At(cell.CellID.X, cell.CellID.Y).Kind == CliffKit::STYLE_FIRST + STYLE_COAST);
}


bool Cliff3D::Replaces_Tunnel_Return(Cell const & at)
{
	return _Ready && _SidesReady && at.X >= 0 && at.X < _Layout.W && at.Y >= 0 && at.Y < _Layout.H
		&& (_Portal[size_t(at.Y) * _Layout.W + at.X] & PAINTED_RETURN);
}


bool Cliff3D::Draw_Joined_Tunnel(Cell const & anchor, bool east, bool roof, GpuMeshInstance const & mouth)
{
	if (!_Ready || !_SidesReady || anchor.X < 0 || anchor.X >= _Layout.W || anchor.Y < 0 || anchor.Y >= _Layout.H
		|| !(_Portal[size_t(anchor.Y) * _Layout.W + anchor.X] & STOCK_SIDE)) return false;

	auto const at = [&](int along, int out) {
		return Cell(anchor.X + (east ? out : along), anchor.Y + (east ? along : out));
	};
	if (roof) {
		// Keep the stone edging where there is no upper ground behind the concrete.
		for (int lane = -1; lane <= 1; ++lane) {
			int height;
			Cell from;
			if (!Tunnel3D::Lid(Map[at(lane, 0)], height, from)) return false;
		}
		if (!GpuMesh_Add_Tunnel_Roof(mouth, east)) return false;
		if (!_LoggedRoof) {
			DebugString("[CLIFF3D] %s: blended %s into terrain\n", _Region.Name, mouth.Name);
			_LoggedRoof = true;
		}
		return true;
	}

	char atlas[32];
	char path[96];
	Atlas_Name(STYLE_WALL, atlas, path);
	GpuMeshInstance sides = mouth;
	std::snprintf(sides.Name, sizeof(sides.Name), "%s", east ? _SidesKeyEast : _SidesKey);
	sides.Wears = atlas;
	sides.Scenery = true;
	sides.IsCliff = true;
	sides.CliffAnchor[0] = float(anchor.X);
	sides.CliffAnchor[1] = float(anchor.Y);
	sides.CliffAnchor[2] = float(Map[anchor].Height);
	sides.RockEdge = _Kit->Stock.Relief[STYLE_WALL][0];
	sides.CliffGeo = Cliff_Geo_Of(_Region, STYLE_WALL);
	sides.PaintedLight = true;
	sides.CastShadow = false;
	// Use the cliff light at both ends of the roof.
	std::array<Cell, 4> const banks = { at(-3, 0), at(-3, 1), at(3, 0), at(3, 1) };
	if (!Light(sides, banks)) return false;
	GpuMeshPose::Mat34 const root = GpuMeshPose::Mat34::RotZ(0.0f);
	sides.Parts = &root;
	sides.PartCount = 1;
	if (!GpuMesh_Add_Joined_Tunnel(mouth, sides)) return false;
	if (!_LoggedSides) {
		DebugString("[CLIFF3D] %s: fitted %s to %s, original concrete shell\n", _Region.Name, _SidesKey, mouth.Name);
		_LoggedSides = true;
	}
	return true;
}


bool Cliff3D::Ground(CellClass const & cell, Cell & from, int & height)
{
	if (!Covers(cell)) {
		return(false);
	}
	int const at = _GroundFrom[size_t(cell.CellID.Y) * size_t(_Layout.W) + size_t(cell.CellID.X)];
	if (at < 0) {
		return(false);
	}
	from = Cell(at % _Layout.W, at / _Layout.W);
	height = int(cell.Height);
	return(true);
}


void Cliff3D::Draw(Rect const & cliprect, std::function<bool(Cell const &)> const & shows)
{
	if (!_Ready || !GpuSprite_Skip_Cpu) {
		return;
	}
	WeatheringState const weathering = Gpu_Weathering_For_Overlay(true, 0, 0, true);
	WeatheringScope const weather(weathering, weathering.active);
	GpuMeshPose::Mat34 const root = GpuMeshPose::Mat34::RotZ(0.0f);
	for (auto const & entry : _Bodies) {
		BodyClass const & body = entry.second;
		Point2D const foot = Foot_Of(body);
		if (body.Shown[0] == '\0' || !In_Reach(body, foot, 0)
			|| !Is_Shown(body, shows)) {
			continue;
		}
		GpuMeshInstance inst;
		if (!Light(inst, body.Lit)) {
			continue;
		}
		char atlas[32];
		char path[96];
		Atlas_Name(body.Style, atlas, path);
		std::snprintf(inst.Name, sizeof(inst.Name), "%s", body.Shown);
		inst.Wears = atlas;
		inst.IsBuilding = true;
		inst.Upright = true;
		int const row = CliffKit::Stock::Row(body.High);
		if (!body.IsRim && body.Style != STYLE_BANK) {
			Lean const lean = Lean_Of(_Region, body.Style, body.High, _Kit->Stock.Crags[body.Style][row]);
			inst.UprightRise = lean.Rise;
			inst.UprightTo = lean.To;
		}
		inst.Adjoins = true;
		inst.Scenery = true;
		inst.IsCliff = (body.Style != STYLE_BANK);
		inst.IsRim = body.IsRim;
		inst.CliffAnchor[0] = float(body.Anchor.X);
		inst.CliffAnchor[1] = float(body.Anchor.Y);
		inst.CliffAnchor[2] = float(body.Level);
		inst.PaintedLight = true;
		inst.Bridge = body.Wet;
		inst.RockEdge = _Kit->Stock.Relief[body.Style][row] && (!body.IsRim || _Kit->RimBCount[body.Style][row] > 0);
		inst.CliffGeo = Cliff_Geo_Of(_Region, body.Style);
		inst.CastShadow = false;			// The hill throws the shadow (docs/gpu_lighting.md).
		inst.GroundShadowOff = true;
		inst.DrawX = float(foot.X);
		inst.DrawY = float(foot.Y);
		Set_Mesh_Clip(inst, cliprect);
		inst.ZAdjust = -NEARER - LEVEL_PIXEL_H_1 * body.Level;
		inst.SteppedDepthKey = 0x8000 - inst.DrawY + inst.ZAdjust;
		inst.Parts = &root;
		inst.PartCount = 1;
		GpuMesh_Add_Instance(inst);
	}
	Draw_Plants(cliprect, shows);
}
