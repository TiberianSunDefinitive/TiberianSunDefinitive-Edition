// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#ifndef LIVEPLAY_OBJECTS_RULES_ONLY
#include "always.h"

#include "liveplayobjects.h"

#include "_keyboar.h"
#include "_map.h"
#include "_palette.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "classlist.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "gpumesh.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "isotype.h"
#include "landbrush.h"
#include "liveplay.h"
#include "liveplayfield.h"
#include "liveplayground.h"
#include "liveplayview.h"
#include "maplive.h"
#include "mapsession.h"
#include "matrix3d.h"
#include "motlib.h"
#include "observerzoom.h"
#include "overlay.hh"
#include "overtype.h"
#include "palette.h"
#include "ramp.hh"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shapeset.h"
#include "smudge.h"
#include "smudtype.h"
#include "spawnhouse.h"
#include "surface.h"
#include "tactical.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "voxmeta.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unittype.h"
#include "vector3.h"
#include "voxel.h"
#include "voxlib.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

extern Vector3 const * VoxelNormalTables[];
extern int VoxelNormalTableEntryCount[];
#else
#include <cstddef>
#include <string_view>
#endif

namespace LivePlay {
namespace Objects {
namespace Rules {

inline bool Equals_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}

// E-02: Hide internal dummy overlays and raw JPRAIL rail-bed overlay so mappers place TRACKS01..12 cleanly.
inline bool Is_Hidden_Overlay_Name(std::string_view ini_name) noexcept
{
	if (ini_name.size() >= 5 && Equals_NoCase(ini_name.substr(0, 5), "DUMMY")) return true;
	if (Equals_NoCase(ini_name, "JPRAIL")) return true;
	return false;
}

// E-01: Terrain placement check allowing IsRailPillar beneath elevated viaduct spans and on water (TKPIWM/TKPIWH).
inline char const * Terrain_Cell_Block_Reason(
	bool is_rail_pillar,
	bool is_water_based,
	bool is_under_bridge,
	bool is_elevated_rail,
	bool is_other_bridge_overlay,
	bool has_blocker_object,
	bool is_water,
	bool is_rock,
	bool is_wall) noexcept
{
	if (is_other_bridge_overlay || (is_under_bridge && !(is_rail_pillar && is_elevated_rail))) {
		return "A bridge is in the way.";
	}
	if (has_blocker_object) {
		return "Blocked. Choose open ground.";
	}
	if (is_water_based) {
		if (!is_water) {
			return "Must be placed on water.";
		}
	} else {
		if ((!is_rail_pillar && is_water) || is_rock || is_wall) {
			return "Cannot place on this ground.";
		}
	}
	return nullptr;
}

} // namespace Rules
} // namespace Objects
} // namespace LivePlay

#ifndef LIVEPLAY_OBJECTS_RULES_ONLY

namespace LivePlay {
namespace Objects {

namespace {

constexpr char const * KIND_LABELS[int(FeatureKind::COUNT)] = {
	"TREES", "TIBERIUM", "WALLS", "OVERLAYS", "SMUDGES", "STARTS"
};

constexpr char const * KIND_TITLES[int(FeatureKind::COUNT)] = {
	"Trees and rocks", "Tiberium and veins", "Walls and fences", "Overlays", "Smudges", "Start positions"
};

constexpr unsigned char CARD_DIGITS[10][7] = {
	{0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
	{0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
	{0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F},
	{0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E},
	{0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
	{0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
	{0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E},
	{0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
	{0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
	{0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};

struct ObjectToolState {
	int Kind = int(FeatureKind::TREES);
	int Page = 0;
	int Places = 27;

	CardKind ActiveKind = CardKind::NONE;
	int ChoiceId = -1;
	std::string ChoiceName;
	CardInfo ActiveCard;
	bool RemoveActive = false;

	int PlaceFacingIdx = 3;		// 3 * 32 = 96 (SE).
	bool BasePlanMode = false;

	int TibBrushIdx = 1;		// Index into LandBrush::BRUSH_SIZES -> 2x2 default.
	MapObjects::TiberiumDensity TibDensity = MapObjects::TiberiumDensity::MEDIUM;
	std::uint32_t TibSeed = 1u;
	int ActiveStartIdx = 0;		// 0..7 -> displayed as 1..8.

	int PendingKey = 0;

	// Drag state for Walls (Wall_Line_Cells) and Tiberium/Veins brushes.
	bool Dragging = false;
	MapLand::Place DragStart{-1, -1};
	MapLand::Place DragCurrent{-1, -1};
	std::vector<MapLand::Place> DragCells;
	std::unordered_set<std::uint64_t> DragCellSet;

	// Cached cards for current theatre and feature kind.
	TheaterType CardTheater = THEATER_NONE;
	int CardKindBuilt = -1;
	std::vector<CardInfo> Cards;
	TheaterType KindCacheTheater = THEATER_NONE;
	bool KindCached[int(FeatureKind::COUNT)] = {};
	std::vector<CardInfo> KindCards[int(FeatureKind::COUNT)];

	// Cached hover state.
	bool HoverOverField = false;
	bool HoverCanEdit = false;
	MapLand::Place HoverCell{-1, -1};
	PlaceCheck HoverTechno;
	LandPlan::Plan HoverOverlayPlan;
	std::vector<MapLand::Place> HoverCells;
	std::string HoverWhy;
	bool HoverValid = false;
};

ObjectToolState O;


std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (std::uint64_t(std::uint32_t(y)) << 32) | std::uint32_t(x);
}


TheaterType Current_Theater()
{
	if (Scen != nullptr && Scen->Theater >= THEATER_FIRST && Scen->Theater < THEATER_COUNT) {
		return Scen->Theater;
	}
	return LastTheater;
}


bool Valid_Cell(Cell const & cell)
{
	return cell != CELL_NONE && Map.In_Radar(cell) && Map.In_Local_Radar(cell);
}


int Current_Tib_Brush_Size() noexcept
{
	return LandBrush::BRUSH_SIZES[std::clamp(O.TibBrushIdx, 0, LandBrush::BRUSH_SIZE_COUNT - 1)];
}


char const * Density_Label(MapObjects::TiberiumDensity d) noexcept
{
	switch (d) {
	case MapObjects::TiberiumDensity::LIGHT: return "Light";
	case MapObjects::TiberiumDensity::MEDIUM: return "Medium";
	case MapObjects::TiberiumDensity::FULL: return "Full";
	default: return "Medium";
	}
}


MapObjects::TiberiumBrush Brush_For_Tiberium(int tib_idx)
{
	MapObjects::TiberiumBrush b;
	if (tib_idx >= 0 && tib_idx < Tiberiums.Count() && Tiberiums[tib_idx] != nullptr) {
		TiberiumClass const * const t = Tiberiums[tib_idx];
		if (t->Overlay != nullptr) {
			b.FirstOverlay = int(t->Overlay->HeapID);
			b.Variety = std::max(1, t->Variety);
			b.FrameCount = std::max(1, t->FrameCount);
		}
	}
	return b;
}


std::vector<int> All_Wall_Overlay_Ids()
{
	std::vector<int> ids;
	for (int i = 0; i < OverlayTypes.Count(); ++i) {
		if (OverlayTypes[i] != nullptr && OverlayTypes[i]->IsWall) ids.push_back(i);
	}
	return ids;
}


bool Is_Bridge_Overlay_Id(int ov_id)
{
	OverlayType const ov = static_cast<OverlayType>(ov_id);
	return Overlay_Is_High_Deck(ov) || Overlay_Is_Any_Low_Bridge(ov) || Low_Bridge_End_Index(ov) != 0;
}


std::string Trailing_Digits(std::string_view s)
{
	size_t i = s.size();
	while (i > 0 && std::isdigit(static_cast<unsigned char>(s[i - 1]))) --i;
	if (i == s.size()) return "";
	int num = 0;
	for (size_t k = i; k < s.size(); ++k) num = num * 10 + (s[k] - '0');
	return num > 0 ? std::to_string(num) : std::string(s.substr(i));
}


std::string Clean_Display_Name(char const * full_name, char const * ini_name)
{
	if (full_name != nullptr && full_name[0] != '\0') {
		std::string_view sv(full_name);
		if (sv.find("MISSING:") == std::string_view::npos) {
			return std::string(sv);
		}
	}
	return ini_name != nullptr ? std::string(ini_name) : "";
}


std::string Smudge_Display_Name(SmudgeTypeClass const & st)
{
	std::string const full = Clean_Display_Name(st.Full_Name(), "");
	if (!full.empty() && Compare_NoCase(full, st.Name()) != 0) return full;
	std::string_view const ini = st.Name() != nullptr ? std::string_view(st.Name()) : std::string_view{};
	std::string const num = Trailing_Digits(ini);
	if (st.IsCrater || (ini.size() >= 2 && Compare_NoCase(ini.substr(0, 2), "CR") == 0)) {
		return num.empty() ? "Crater" : ("Crater " + num);
	}
	if (st.IsScorch || (ini.size() >= 4 && Compare_NoCase(ini.substr(0, 4), "BURN") == 0)) {
		return num.empty() ? "Scorch" : ("Scorch " + num);
	}
	if (ini.size() >= 3 && Compare_NoCase(ini.substr(0, 3), "TIB") == 0) {
		return num.empty() ? "Tiberium mark" : ("Tiberium mark " + num);
	}
	return !ini.empty() ? std::string(ini) : "Smudge";
}


void Disambiguate_Card_Names(std::vector<CardInfo> & cards)
{
	std::unordered_map<std::string, int> totals;
	auto lower_of = [](std::string_view s) {
		std::string out(s.size(), '\0');
		for (size_t i = 0; i < s.size(); ++i) out[i] = Ascii_Lower(s[i]);
		return out;
	};
	for (CardInfo const & c : cards) ++totals[lower_of(c.Name)];

	std::unordered_map<std::string, int> seen;
	for (CardInfo & c : cards) {
		std::string const key = lower_of(c.Name);
		if (totals[key] <= 1) continue;
		int const ord = ++seen[key];
		c.Name += " " + std::to_string(ord);
	}
}


bool Has_Shape_Art(void const * data)
{
	ShapeSet const * const shape = static_cast<ShapeSet const *>(data);
	if (shape == nullptr) return false;
	if (shape->Get_Count() > 0 && shape->Get_Width() > 0 && shape->Get_Height() > 0) return true;
	tc32::TcSprite const * const sp = Tc32_Sprite(shape);
	return sp != nullptr && !sp->file.frames.empty();
}


void Build_Cards_For_Kind(int kind, std::vector<CardInfo> & out)
{
	out.clear();
	switch (static_cast<FeatureKind>(kind)) {
	case FeatureKind::TREES: {
		std::vector<CardInfo> trees, blossom, water, other;
		for (int i = 0; i < TerrainTypes.Count(); ++i) {
			TerrainTypeClass const * const tt = TerrainTypes[i];
			if (!tt || !tt->Name() || !tt->Name()[0] || tt->IsVeinhole) continue;
			if (!Has_Shape_Art(tt->Get_Image_Data())) continue;
			std::string name = Clean_Display_Name(tt->Full_Name(), tt->Name());
			CardInfo card{CardKind::TERRAIN, i, std::move(name), true, false};
			if (tt->IsTiberiumSpawn) blossom.push_back(std::move(card));
			else if (tt->IsWaterBased) water.push_back(std::move(card));
			else if (Compare_NoCase(std::string_view(tt->Name()).substr(0, std::min<size_t>(4, std::strlen(tt->Name()))), "TREE") == 0
				|| Compare_NoCase(std::string_view(tt->Name()).substr(0, std::min<size_t>(4, std::strlen(tt->Name()))), "FONA") == 0) {
				trees.push_back(std::move(card));
			} else {
				other.push_back(std::move(card));
			}
		}
		for (auto * group : {&trees, &blossom, &water, &other}) {
			for (CardInfo & c : *group) out.push_back(std::move(c));
		}
		for (int i = 0; i < OverlayTypes.Count(); ++i) {
			OverlayTypeClass const * const ov = OverlayTypes[i];
			if (!ov || !ov->IsARock || !Has_Shape_Art(ov->Get_Image_Data())) continue;
			std::string name = Clean_Display_Name(ov->Full_Name(), ov->Name());
			out.push_back({CardKind::OVERLAY_ROCK, i, std::move(name), true, false});
		}
		Disambiguate_Card_Names(out);
		break;
	}

	case FeatureKind::TIBERIUM: {
		for (int i = 0; i < Tiberiums.Count(); ++i) {
			TiberiumClass const * const tib = Tiberiums[i];
			if (!tib || tib->Overlay == nullptr || tib->Variety <= 0) continue;
			if (!Has_Shape_Art(tib->Overlay->Get_Image_Data())) continue;
			std::string name = Clean_Display_Name(tib->Full_Name(), tib->Name());
			if (Compare_NoCase(name, "Tiberium Riparius") == 0) name = "Green Tiberium";
			else if (Compare_NoCase(name, "Tiberium Cruentus") == 0) name = "Blue Tiberium";
			out.push_back({CardKind::TIBERIUM, i, std::move(name), true, false});
		}
		out.push_back({CardKind::CLEAR_TIBERIUM, -1, "Clear Tiberium", true, false});
		if (OVERLAY_VEINS >= 0 && int(OVERLAY_VEINS) < OverlayTypes.Count()
			&& OverlayTypes[OVERLAY_VEINS] != nullptr && Has_Shape_Art(OverlayTypes[OVERLAY_VEINS]->Get_Image_Data())) {
			out.push_back({CardKind::VEINS, int(OVERLAY_VEINS), "Tiberium veins", true, false});
		}
		if (OVERLAY_VEINHOLE >= 0 && int(OVERLAY_VEINHOLE) < OverlayTypes.Count()
			&& OverlayTypes[OVERLAY_VEINHOLE] != nullptr && Has_Shape_Art(OverlayTypes[OVERLAY_VEINHOLE]->Get_Image_Data())) {
			out.push_back({CardKind::VEINHOLE, int(OVERLAY_VEINHOLE), "Veinhole", true, false});
		}
		Disambiguate_Card_Names(out);
		break;
	}

	case FeatureKind::WALLS: {
		for (int i = 0; i < OverlayTypes.Count(); ++i) {
			OverlayTypeClass const * const ov = OverlayTypes[i];
			if (!ov || !ov->IsWall || !Has_Shape_Art(ov->Get_Image_Data())) continue;
			std::string name = Clean_Display_Name(ov->Full_Name(), ov->Name());
			if (name.empty()) continue;
			out.push_back({CardKind::WALL, i, std::move(name), true, false});
		}
		Disambiguate_Card_Names(out);
		break;
	}

	case FeatureKind::OVERLAYS: {
		std::vector<CardInfo> crates, props, tracks;
		for (int i = 0; i < OverlayTypes.Count(); ++i) {
			OverlayTypeClass const * const ov = OverlayTypes[i];
			if (!ov || !ov->Name() || !ov->Name()[0]) continue;
			if (ov->IsWall || ov->IsTiberium || ov->IsVeins || ov->IsVeinholeMonster || ov->IsARock) continue;
			if (Is_Bridge_Overlay_Id(i) || i == int(OVERLAY_VEINHOLE_DUMMY)) continue;
			std::string_view const ini = ov->Name();
			if (Rules::Is_Hidden_Overlay_Name(ini)) continue;
			if (!Has_Shape_Art(ov->Get_Image_Data())) continue;
			std::string name = Clean_Display_Name(ov->Full_Name(), ov->Name());
			if (name.empty()) continue;
			CardInfo card{CardKind::OVERLAY, i, std::move(name), true, false};
			if (ov->IsCrate) crates.push_back(std::move(card));
			else if (ov->Land == LAND_RAILROAD) tracks.push_back(std::move(card));
			else props.push_back(std::move(card));
		}
		for (auto * group : {&crates, &props, &tracks}) {
			for (CardInfo & c : *group) out.push_back(std::move(c));
		}
		Disambiguate_Card_Names(out);
		break;
	}

	case FeatureKind::SMUDGES: {
		for (int i = 0; i < SmudgeTypes.Count(); ++i) {
			SmudgeTypeClass const * const st = SmudgeTypes[i];
			if (!st || !st->Name() || !st->Name()[0]) continue;
			if (!Has_Shape_Art(st->Get_Image_Data())) continue;
			out.push_back({CardKind::SMUDGE, i, Smudge_Display_Name(*st), true, false});
		}
		Disambiguate_Card_Names(out);
		break;
	}

	case FeatureKind::STARTS: {
		for (int i = 0; i < MapObjects::START_COUNT; ++i) {
			out.push_back({CardKind::START, i, "Start " + std::to_string(i + 1), true, false});
		}
		break;
	}

	default:
		break;
	}
}


std::vector<CardInfo> const & Cached_Kind_Cards(int kind)
{
	TheaterType const theater = Current_Theater();
	if (O.KindCacheTheater != theater) {
		O.KindCacheTheater = theater;
		for (int i = 0; i < int(FeatureKind::COUNT); ++i) {
			O.KindCached[i] = false;
			O.KindCards[i].clear();
		}
	}
	if (kind < 0 || kind >= int(FeatureKind::COUNT)) {
		static std::vector<CardInfo> const empty;
		return empty;
	}
	if (!O.KindCached[kind]) {
		Build_Cards_For_Kind(kind, O.KindCards[kind]);
		O.KindCached[kind] = true;
	}
	return O.KindCards[kind];
}


void Ensure_Cards()
{
	TheaterType const theater = Current_Theater();
	if (O.CardTheater == theater && O.CardKindBuilt == O.Kind) return;
	O.CardTheater = theater;
	O.CardKindBuilt = O.Kind;
	O.Cards = Cached_Kind_Cards(O.Kind);
	O.Page = std::clamp(O.Page, 0, Pages() - 1);
}


bool Is_Card_Active(CardInfo const & card)
{
	if (O.RemoveActive || O.ActiveKind == CardKind::NONE) return false;
	if (card.Kind == CardKind::START && O.ActiveKind == CardKind::START) {
		return card.ChoiceId == O.ActiveStartIdx;
	}
	return card.Kind == O.ActiveKind && card.ChoiceId == O.ChoiceId;
}


// =============================================================================
// SHP & procedural card thumbnail rendering
// =============================================================================

void Fit_Into_Card(std::vector<std::uint32_t> const & src, int sw, int sh,
	int dw, int dh, std::vector<std::uint32_t> & out)
{
	constexpr std::uint32_t BG = 0xFF0E1215u;
	out.assign(size_t(dw) * size_t(dh), BG);
	if (sw <= 0 || sh <= 0 || src.size() != size_t(sw) * size_t(sh)) return;

	float const pad = 6.0f;
	float const avail_w = std::max(1.0f, float(dw) - pad * 2.0f);
	float const avail_h = std::max(1.0f, float(dh) - pad * 2.0f);
	float const scale = std::min(avail_w / float(sw), avail_h / float(sh));
	int const rw = std::max(1, int(std::lround(float(sw) * scale)));
	int const rh = std::max(1, int(std::lround(float(sh) * scale)));
	int const ox = (dw - rw) / 2;
	int const oy = (dh - rh) / 2;

	for (int dy = 0; dy < rh; ++dy) {
		int const py = oy + dy;
		if (py < 0 || py >= dh) continue;
		float const sy0 = float(dy) * float(sh) / float(rh);
		float const sy1 = std::max(sy0 + 1.0f, float(dy + 1) * float(sh) / float(rh));
		int const iy0 = std::clamp(int(std::floor(sy0)), 0, sh - 1);
		int const iy1 = std::clamp(int(std::ceil(sy1)), iy0 + 1, sh);

		for (int dx = 0; dx < rw; ++dx) {
			int const px = ox + dx;
			if (px < 0 || px >= dw) continue;
			float const sx0 = float(dx) * float(sw) / float(rw);
			float const sx1 = std::max(sx0 + 1.0f, float(dx + 1) * float(sw) / float(rw));
			int const ix0 = std::clamp(int(std::floor(sx0)), 0, sw - 1);
			int const ix1 = std::clamp(int(std::ceil(sx1)), ix0 + 1, sw);

			unsigned sum_r = 0, sum_g = 0, sum_b = 0, sum_a = 0, total = 0;
			for (int sy = iy0; sy < iy1; ++sy) {
				std::uint32_t const * row = src.data() + size_t(sy) * size_t(sw);
				for (int sx = ix0; sx < ix1; ++sx) {
					std::uint32_t const p = row[sx];
					unsigned const a = p >> 24;
					if (a > 0) {
						sum_r += ((p >> 16) & 0xFFu) * a;
						sum_g += ((p >> 8) & 0xFFu) * a;
						sum_b += (p & 0xFFu) * a;
						sum_a += a;
					}
					++total;
				}
			}
			if (sum_a == 0 || total == 0) continue;
			unsigned const avg_a = sum_a / total;
			unsigned const fg_r = sum_r / sum_a;
			unsigned const fg_g = sum_g / sum_a;
			unsigned const fg_b = sum_b / sum_a;
			unsigned const bg_r = (BG >> 16) & 0xFFu;
			unsigned const bg_g = (BG >> 8) & 0xFFu;
			unsigned const bg_b = BG & 0xFFu;
			unsigned const r = (fg_r * avg_a + bg_r * (255u - avg_a)) / 255u;
			unsigned const g = (fg_g * avg_a + bg_g * (255u - avg_a)) / 255u;
			unsigned const b = (fg_b * avg_a + bg_b * (255u - avg_a)) / 255u;
			out[size_t(py) * size_t(dw) + size_t(px)] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


bool Render_Shape_Pixels(ShapeSet const * shape, PaletteClass const & pal, int out_w, int out_h,
	std::vector<std::uint32_t> & out, int preferred_frame = 0)
{
	if (shape == nullptr || shape->Get_Count() <= 0) return false;
	int const total_frames = shape->Get_Count();
	int const max_probe = std::min(total_frames, 16);

	auto probe_order = [&](int limit) {
		std::vector<int> frames;
		if (preferred_frame >= 0 && preferred_frame < limit) frames.push_back(preferred_frame);
		for (int f = 0; f < std::min(limit, max_probe); ++f) {
			if (f != preferred_frame) frames.push_back(f);
		}
		return frames;
	};

	if (tc32::TcSprite const * sp = Tc32_Sprite(shape)) {
		int const tc_count = int(sp->file.frames.size());
		int const fscale = std::max(1, int(sp->file.scale));
		for (int f : probe_order(tc_count)) {
			// Only request 2x upscaled HD frames for small sprites; large trees/buildings already match 128x96 at 1x.
			int const lw = int(sp->file.frames[size_t(f)].w) / fscale;
			int const lh = int(sp->file.frames[size_t(f)].h) / fscale;
			tc32::TcFrameRT const * tf = (lw < 96 && lh < 72) ? sp->GetFrameScaled(f, 2) : sp->GetFrame(f);
			if (tf == nullptr) tf = sp->GetFrame(f);
			if (tf == nullptr || !tf->present || tf->shadow || tf->w <= 0 || tf->h <= 0
				|| tf->texels.size() != size_t(tf->w) * size_t(tf->h)) {
				continue;
			}
			int min_x = tf->w, min_y = tf->h, max_x = -1, max_y = -1;
			for (int y = 0; y < tf->h; ++y) {
				tc32::TcTexel const * row = tf->texels.data() + size_t(y) * size_t(tf->w);
				for (int x = 0; x < tf->w; ++x) {
					if (row[x].a == 0) continue;
					min_x = std::min(min_x, x);
					min_y = std::min(min_y, y);
					max_x = std::max(max_x, x);
					max_y = std::max(max_y, y);
				}
			}
			if (max_x < min_x || max_y < min_y) continue;
			int const cw = max_x - min_x + 1;
			int const ch = max_y - min_y + 1;
			std::vector<std::uint32_t> cropped(size_t(cw) * size_t(ch), 0u);
			for (int y = 0; y < ch; ++y) {
				tc32::TcTexel const * src_row = tf->texels.data() + size_t(min_y + y) * size_t(tf->w);
				for (int x = 0; x < cw; ++x) {
					tc32::TcTexel const & t = src_row[min_x + x];
					if (t.a == 0) continue;
					cropped[size_t(y) * size_t(cw) + size_t(x)] = (std::uint32_t(t.a) << 24)
						| (std::uint32_t(t.r) << 16)
						| (std::uint32_t(t.g) << 8)
						| std::uint32_t(t.b);
				}
			}
			Fit_Into_Card(cropped, cw, ch, out_w, out_h, out);
			return true;
		}
	}

	for (int f : probe_order(total_frames)) {
		Rect const r = shape->Get_Rect(f);
		std::uint8_t const * raw = static_cast<std::uint8_t const *>(shape->Get_Data(f));
		if (raw == nullptr || r.Width <= 0 || r.Height <= 0 || r.Width > 1024 || r.Height > 1024) continue;

		std::vector<std::uint8_t> indices(size_t(r.Width) * size_t(r.Height), 0u);
		if (shape->Is_RLE_Compressed(f)) {
			std::uint8_t const * row_ptr = raw;
			bool ok = true;
			for (int row = 0; row < r.Height && ok; ++row) {
				int const row_len = int(row_ptr[0]) | (int(row_ptr[1]) << 8);
				if (row_len < 2 || row_len > r.Width * 2 + 4) {
					ok = false;
					break;
				}
				std::uint8_t const * q = row_ptr + 2;
				std::uint8_t const * const end = row_ptr + row_len;
				int col = 0;
				while (q < end && col < r.Width) {
					std::uint8_t const v = *q++;
					if (v == 0) {
						if (q >= end) break;
						col += *q++;
					} else {
						indices[size_t(row) * size_t(r.Width) + size_t(col++)] = v;
					}
				}
				row_ptr = end;
			}
			if (!ok) continue;
		} else {
			std::copy(raw, raw + size_t(r.Width) * size_t(r.Height), indices.begin());
		}

		int min_x = r.Width, min_y = r.Height, max_x = -1, max_y = -1;
		for (int y = 0; y < r.Height; ++y) {
			for (int x = 0; x < r.Width; ++x) {
				if (indices[size_t(y) * size_t(r.Width) + size_t(x)] == 0) continue;
				min_x = std::min(min_x, x);
				min_y = std::min(min_y, y);
				max_x = std::max(max_x, x);
				max_y = std::max(max_y, y);
			}
		}
		if (max_x < min_x || max_y < min_y) continue;

		int const cw = max_x - min_x + 1;
		int const ch = max_y - min_y + 1;
		std::vector<std::uint32_t> cropped(size_t(cw) * size_t(ch), 0u);
		for (int y = 0; y < ch; ++y) {
			for (int x = 0; x < cw; ++x) {
				std::uint8_t const idx = indices[size_t(min_y + y) * size_t(r.Width) + size_t(min_x + x)];
				if (idx == 0) continue;
				RGBClass const & c = pal[idx];
				cropped[size_t(y) * size_t(cw) + size_t(x)] = 0xFF000000u
					| (std::uint32_t(c.Get_Red()) << 16)
					| (std::uint32_t(c.Get_Green()) << 8)
					| std::uint32_t(c.Get_Blue());
			}
		}
		Fit_Into_Card(cropped, cw, ch, out_w, out_h, out);
		return true;
	}
	return false;
}


void Draw_Card_Line(std::vector<std::uint32_t> & buf, int w, int h, float x0, float y0, float x1, float y1,
	std::uint32_t rgb, float thickness)
{
	int const min_x = std::max(0, int(std::floor(std::min(x0, x1) - thickness - 1.0f)));
	int const max_x = std::min(w - 1, int(std::ceil(std::max(x0, x1) + thickness + 1.0f)));
	int const min_y = std::max(0, int(std::floor(std::min(y0, y1) - thickness - 1.0f)));
	int const max_y = std::min(h - 1, int(std::ceil(std::max(y0, y1) + thickness + 1.0f)));
	float const dx = x1 - x0, dy = y1 - y0;
	float const len2 = dx * dx + dy * dy;
	float const r0 = float((rgb >> 16) & 0xFFu);
	float const g0 = float((rgb >> 8) & 0xFFu);
	float const b0 = float(rgb & 0xFFu);

	for (int y = min_y; y <= max_y; ++y) {
		for (int x = min_x; x <= max_x; ++x) {
			float const px = float(x) + 0.5f, py = float(y) + 0.5f;
			float const t = len2 > 1e-4f ? std::clamp(((px - x0) * dx + (py - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
			float const dist = std::hypot(px - (x0 + dx * t), py - (y0 + dy * t));
			float const cov = std::clamp(thickness + 0.5f - dist, 0.0f, 1.0f);
			if (cov <= 0.0f) continue;
			std::uint32_t & dst = buf[size_t(y) * size_t(w) + size_t(x)];
			float const dr = float((dst >> 16) & 0xFFu);
			float const dg = float((dst >> 8) & 0xFFu);
			float const db = float(dst & 0xFFu);
			unsigned const r = unsigned(std::clamp(r0 * cov + dr * (1.0f - cov), 0.0f, 255.0f));
			unsigned const g = unsigned(std::clamp(g0 * cov + dg * (1.0f - cov), 0.0f, 255.0f));
			unsigned const b = unsigned(std::clamp(b0 * cov + db * (1.0f - cov), 0.0f, 255.0f));
			dst = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


void Fill_Card_Rect(std::vector<std::uint32_t> & buf, int w, int h, int x0, int y0, int rw, int rh, std::uint32_t argb)
{
	int const x1 = std::min(w, x0 + rw);
	int const y1 = std::min(h, y0 + rh);
	x0 = std::max(0, x0);
	y0 = std::max(0, y0);
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) buf[size_t(y) * size_t(w) + size_t(x)] = argb;
	}
}


void Render_Start_Plate_Art(int start_index, int w, int h, std::vector<std::uint32_t> & out)
{
	out.assign(size_t(w) * size_t(h), 0xFF0E1215u);
	int const num = std::clamp(start_index + 1, 1, 8);
	float const cx = w * 0.5f;
	float const cy = h * 0.5f;
	float const u = std::min(float(w) / 128.0f, float(h) / 96.0f);

	int const pw = std::max(16, int(std::lround(56.0f * u)));
	int const ph = std::max(16, int(std::lround(58.0f * u)));
	int const px = int(std::lround(cx)) - pw / 2;
	int const py = int(std::lround(cy)) - ph / 2;
	Fill_Card_Rect(out, w, h, px, py, pw, ph, 0xFF1A2226u);
	Draw_Card_Line(out, w, h, float(px), float(py), float(px + pw), float(py), 0xFFD185u, 1.8f * u);
	Draw_Card_Line(out, w, h, float(px + pw), float(py), float(px + pw), float(py + ph), 0xFFD185u, 1.8f * u);
	Draw_Card_Line(out, w, h, float(px + pw), float(py + ph), float(px), float(py + ph), 0xFFD185u, 1.8f * u);
	Draw_Card_Line(out, w, h, float(px), float(py + ph), float(px), float(py), 0xFFD185u, 1.8f * u);

	int const sc = std::max(2, int(std::lround(5.0f * u)));
	int const gw = 5 * sc;
	int const gh = 7 * sc;
	int const gx = int(std::lround(cx)) - gw / 2;
	int const gy = int(std::lround(cy)) - gh / 2;
	unsigned char const * const rows = CARD_DIGITS[num];
	for (int r = 0; r < 7; ++r) {
		for (int c = 0; c < 5; ++c) {
			if ((rows[r] & (1u << (4 - c))) != 0) {
				Fill_Card_Rect(out, w, h, gx + c * sc, gy + r * sc, sc, sc, 0xFFFFF5D7u);
			}
		}
	}
}


void Render_Light_Post_Art(BuildingTypeClass const & b, int w, int h, std::vector<std::uint32_t> & out)
{
	out.assign(size_t(w) * size_t(h), 0xFF0E1215u);
	float const cx = w * 0.5f;
	float const cy = h * 0.5f;
	float const u = std::min(float(w) / 128.0f, float(h) / 96.0f);
	unsigned rr = 255, gg = 220, bb = 110;
	if (b.LightIntensity < 0) {
		rr = 175; gg = 145; bb = 245;
	} else if (b.LightRedTint != 1000 || b.LightGreenTint != 1000 || b.LightBlueTint != 1000) {
		rr = unsigned(std::clamp(b.LightRedTint * 255 / 1000, 64, 255));
		gg = unsigned(std::clamp(b.LightGreenTint * 255 / 1000, 64, 255));
		bb = unsigned(std::clamp(b.LightBlueTint * 255 / 1000, 64, 255));
	}
	std::uint32_t const col = (rr << 16) | (gg << 8) | bb;
	float const rad = 28.0f * u;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			float const d = std::hypot(float(x) + 0.5f - cx, float(y) + 0.5f - cy);
			if (d >= rad) continue;
			float const glow = std::pow(1.0f - d / rad, 1.8f);
			std::uint32_t & dst = out[size_t(y) * size_t(w) + size_t(x)];
			unsigned const r = unsigned(std::clamp(float((dst >> 16) & 0xFFu) + float(rr) * glow * 0.85f, 0.0f, 255.0f));
			unsigned const g = unsigned(std::clamp(float((dst >> 8) & 0xFFu) + float(gg) * glow * 0.85f, 0.0f, 255.0f));
			unsigned const bl = unsigned(std::clamp(float(dst & 0xFFu) + float(bb) * glow * 0.85f, 0.0f, 255.0f));
			dst = 0xFF000000u | (r << 16) | (g << 8) | bl;
		}
	}
	Draw_Card_Line(out, w, h, cx - 18.0f * u, cy, cx + 18.0f * u, cy, col, 2.0f * u);
	Draw_Card_Line(out, w, h, cx, cy - 18.0f * u, cx, cy + 18.0f * u, col, 2.0f * u);
	Draw_Card_Line(out, w, h, cx - 11.0f * u, cy - 11.0f * u, cx + 11.0f * u, cy + 11.0f * u, col, 1.5f * u);
	Draw_Card_Line(out, w, h, cx - 11.0f * u, cy + 11.0f * u, cx + 11.0f * u, cy - 11.0f * u, col, 1.5f * u);
}


// =============================================================================
// Veinhole 3x3 overlay planner
// =============================================================================

LandPlan::Plan Plan_Veinhole_At(MapLand::Land const & land, MapLand::Place at,
	std::vector<LandPlan::Standing> const & standing)
{
	LandPlan::Plan plan;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			plan.Shown.push_back({at.X + dx, at.Y + dy});
		}
	}
	for (MapLand::Place const & p : plan.Shown) {
		if (!land.In_Bounds(p.X, p.Y)) {
			plan.Why = "Stay inside the map.";
			return plan;
		}
		Cell const c(p.X, p.Y);
		if (!Valid_Cell(c)) {
			plan.Why = "Stay inside the map.";
			return plan;
		}
		CellClass const & cc = Map[c];
		if (cc.Ramp != RAMP_NONE || !cc.Is_Clear_To_Build()) {
			plan.Why = "Veinhole needs flat open 3x3 ground.";
			return plan;
		}
		if (cc.IsUnderBridge || cc.Is_Overlay_Bridge() || cc.Is_Overlay_Low_Bridge() || cc.Is_Overlay_Rail_Bridge()) {
			plan.Why = "A bridge is in the way.";
			return plan;
		}
	}
	for (LandPlan::Standing const & s : standing) {
		for (MapLand::Place const & sc : s.Cells) {
			if (std::abs(sc.X - at.X) <= 1 && std::abs(sc.Y - at.Y) <= 1) {
				plan.Why = "Something is in the way.";
				return plan;
			}
		}
	}
	for (MapLand::Place const & p : plan.Shown) {
		MapLand::Cell const * cur = land.Get(p.X, p.Y);
		if (!cur) continue;
		MapLand::Cell next = *cur;
		next.Overlay = (p == at) ? int(OVERLAY_VEINHOLE) : int(OVERLAY_VEINHOLE_DUMMY);
		next.OverlayData = 0;
		if (next != *cur) plan.Cells.Edits.push_back({p.X, p.Y, *cur, next});
	}
	return plan;
}


// =============================================================================
// Terrain / Smudge / Building / Aircraft validation
// =============================================================================

bool Is_Ignored(ObjectClass const * obj, std::vector<ObjectClass const *> const & ignore)
{
	return std::find(ignore.begin(), ignore.end(), obj) != ignore.end();
}


bool Cell_Open_For_Terrain(TerrainTypeClass const & tt, Cell const & origin, std::string & out_why,
	std::vector<MapLand::Place> & out_cells)
{
	out_cells.clear();
	Cell const * list = tt.Occupy_List(false);
	if (list != nullptr) {
		for (; *list != REFRESH_EOL; ++list) {
			out_cells.push_back({origin.X + list->X, origin.Y + list->Y});
		}
	}
	if (out_cells.empty()) out_cells.push_back({origin.X, origin.Y});

	for (MapLand::Place const & p : out_cells) {
		Cell const c(p.X, p.Y);
		if (!Valid_Cell(c)) {
			out_why = "Stay inside the map.";
			return false;
		}
		CellClass const & here = Map[c];
		LandType const land = here.Land_Type();
		if (char const * const why = Rules::Terrain_Cell_Block_Reason(
				tt.IsRailPillar,
				tt.IsWaterBased,
				here.IsUnderBridge,
				here.Is_Overlay_Elevated_Rail(),
				here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge(),
				here.Cell_Building() != nullptr || here.Cell_Terrain() != nullptr || here.Cell_Occupier() != nullptr,
				land == LAND_WATER,
				land == LAND_ROCK,
				land == LAND_WALL)) {
			out_why = why;
			return false;
		}
	}
	if (MapSession::Is_Open() && MapObjects::Find_Terrain_At(MapSession::Project().Text(), {origin.X, origin.Y}).has_value()) {
		out_why = "A tree or rock already stands here.";
		return false;
	}
	return true;
}


bool Cell_Open_For_Smudge(SmudgeTypeClass const & st, Cell const & origin, std::string & out_why,
	std::vector<MapLand::Place> & out_cells)
{
	out_cells.clear();
	int const w = std::max(1, st.Width);
	int const h = std::max(1, st.Height);
	for (int dy = 0; dy < h; ++dy) {
		for (int dx = 0; dx < w; ++dx) {
			out_cells.push_back({origin.X + dx, origin.Y + dy});
		}
	}
	for (MapLand::Place const & p : out_cells) {
		Cell const c(p.X, p.Y);
		if (!Valid_Cell(c)) {
			out_why = "Stay inside the map.";
			return false;
		}
		CellClass const & here = Map[c];
		LandType const land = here.Land_Type();
		if (land == LAND_WATER || land == LAND_ROCK) {
			out_why = "Cannot place on this ground.";
			return false;
		}
	}
	return true;
}


bool Cell_Open_For_Foot(Cell const & cell, TechnoTypeClass const & type, HouseClass const * house,
	std::vector<ObjectClass const *> const & ignore)
{
	if (!Valid_Cell(cell)) return false;
	CellClass const & here = Map[cell];
	if (here.Overlay != OVERLAY_NONE && OverlayTypes[here.Overlay] && OverlayTypes[here.Overlay]->IsWall) return false;
	if (here.IsUnderBridge || here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge()) return false;
	if (here.Cell_Building() && !Is_Ignored(here.Cell_Building(), ignore)) return false;
	if (here.Cell_Solid_Terrain()) return false;

	bool const infantry = type.RTTI == RTTI_INFANTRYTYPE;
	int soldiers = 0;
	bool vehicle = false;
	for (ObjectClass * obj = here.Cell_Occupier(); obj; obj = obj->Next) {
		if (!obj->Is_Techno() || Is_Ignored(obj, ignore)) continue;
		bool const soldier = obj->RTTI == RTTI_INFANTRY;
		if (soldier) {
			if (!infantry || (house != nullptr && obj->Owner_HouseClass() != nullptr && !obj->Owner_HouseClass()->Is_Ally(house))) {
				return false;
			}
			++soldiers;
		} else {
			vehicle = true;
		}
	}
	if (vehicle || soldiers >= (infantry ? 3 : 1)) return false;
	return type.Speed == SPEED_WINGED ? here.Is_Clear_To_Move(SPEED_FOOT, true, true)
		: here.Is_Clear_To_Move(type.Speed, true, true, -1, type.MZone);
}


bool Cell_Open_For_Aircraft(Cell const & cell, HouseClass const * house,
	std::vector<ObjectClass const *> const & ignore)
{
	if (!Valid_Cell(cell)) return false;
	CellClass const & here = Map[cell];
	if (here.IsUnderBridge || here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge()) return false;
	if (here.Cell_Solid_Terrain()) return false;
	if (BuildingClass * b = here.Cell_Building(); b != nullptr && !Is_Ignored(b, ignore)) {
		if (!b->Class || !b->Class->IsHelipad || (house != nullptr && b->House != house)) return false;
	}
	for (ObjectClass * obj = here.Cell_Occupier(); obj; obj = obj->Next) {
		if (!obj->Is_Techno() || Is_Ignored(obj, ignore)) continue;
		if (obj->RTTI == RTTI_BUILDING) continue;
		return false;
	}
	LandType const land = here.Land_Type();
	return land != LAND_WATER && land != LAND_ROCK && land != LAND_WALL;
}


int Pick_Free_Infantry_Spot(Cell const & cell)
{
	if (!Valid_Cell(cell)) return 2;
	CellClass const & here = Map[cell];
	for (int spot : {2, 3, 4}) {
		if (here.Is_Spot_Free(spot)) return spot;
	}
	return 2;
}


void Clear_Drag_State()
{
	O.Dragging = false;
	O.DragStart = {-1, -1};
	O.DragCurrent = {-1, -1};
	O.DragCells.clear();
	O.DragCellSet.clear();
}


void Invalidate_Hover()
{
	O.HoverValid = false;
	O.HoverTechno = {};
	O.HoverOverlayPlan = {};
	O.HoverCells.clear();
	O.HoverWhy.clear();
}


void Rebuild_Feature_Hover()
{
	O.HoverOverlayPlan = {};
	O.HoverCells.clear();
	O.HoverWhy.clear();

	if (!O.HoverOverField || !O.HoverCanEdit) {
		O.HoverValid = true;
		return;
	}
	MapLand::Land const * const land = Ground::Current_Land();
	if (land == nullptr) {
		O.HoverWhy = "The map ground could not be read.";
		O.HoverValid = true;
		return;
	}
	std::vector<LandPlan::Standing> const & standing = Ground::Current_Standing();
	MapLand::Place const at = O.HoverCell;
	Cell const cell(at.X, at.Y);

	if (O.RemoveActive) {
		O.HoverCells.push_back(at);
		if (!land->In_Bounds(at.X, at.Y)) O.HoverWhy = "Stay inside the map.";
		O.HoverValid = true;
		return;
	}

	switch (O.ActiveKind) {
	case CardKind::TERRAIN:
		if (O.ChoiceId >= 0 && O.ChoiceId < TerrainTypes.Count() && TerrainTypes[O.ChoiceId] != nullptr) {
			Cell_Open_For_Terrain(*TerrainTypes[O.ChoiceId], cell, O.HoverWhy, O.HoverCells);
		}
		break;

	case CardKind::OVERLAY_ROCK:
	case CardKind::OVERLAY:
		O.HoverOverlayPlan = MapObjects::Place_Overlay(*land, O.ChoiceId, 0, at, false, standing);
		O.HoverCells = O.HoverOverlayPlan.Shown;
		if (O.HoverCells.empty()) O.HoverCells.push_back(at);
		O.HoverWhy = O.HoverOverlayPlan.Why;
		break;

	case CardKind::TIBERIUM: {
		std::vector<MapLand::Place> const cells = O.Dragging
			? O.DragCells
			: LandBrush::Brush_Cells(*land, at, Current_Tib_Brush_Size());
		O.HoverOverlayPlan = MapObjects::Paint_Tiberium(*land, cells, Brush_For_Tiberium(O.ChoiceId), O.TibDensity, O.TibSeed, standing);
		O.HoverCells = cells.empty() ? std::vector<MapLand::Place>{at} : cells;
		O.HoverWhy = O.HoverOverlayPlan.Why;
		break;
	}

	case CardKind::CLEAR_TIBERIUM: {
		std::vector<MapLand::Place> const cells = O.Dragging
			? O.DragCells
			: LandBrush::Brush_Cells(*land, at, Current_Tib_Brush_Size());
		O.HoverCells = cells.empty() ? std::vector<MapLand::Place>{at} : cells;
		if (!land->In_Bounds(at.X, at.Y)) O.HoverWhy = "Stay inside the map.";
		break;
	}

	case CardKind::VEINS: {
		std::vector<MapLand::Place> const cells = O.Dragging
			? O.DragCells
			: LandBrush::Brush_Cells(*land, at, Current_Tib_Brush_Size());
		O.HoverOverlayPlan = MapObjects::Paint_Veins(*land, cells, O.ChoiceId, standing);
		O.HoverCells = cells.empty() ? std::vector<MapLand::Place>{at} : cells;
		O.HoverWhy = O.HoverOverlayPlan.Why;
		break;
	}

	case CardKind::VEINHOLE:
		O.HoverOverlayPlan = Plan_Veinhole_At(*land, at, standing);
		O.HoverCells = O.HoverOverlayPlan.Shown;
		O.HoverWhy = O.HoverOverlayPlan.Why;
		break;

	case CardKind::WALL: {
		MapLand::Place const from = O.Dragging ? O.DragStart : at;
		MapLand::Place const to = O.Dragging ? O.DragCurrent : at;
		MapObjects::WallSpec spec{O.ChoiceId, {}};
		O.HoverOverlayPlan = MapObjects::Plan_Wall_Line(*land, spec, from, to, standing);
		O.HoverCells = MapObjects::Wall_Line_Cells(from, to);
		O.HoverWhy = O.HoverOverlayPlan.Why;
		break;
	}

	case CardKind::SMUDGE:
		if (O.ChoiceId >= 0 && O.ChoiceId < SmudgeTypes.Count() && SmudgeTypes[O.ChoiceId] != nullptr) {
			Cell_Open_For_Smudge(*SmudgeTypes[O.ChoiceId], cell, O.HoverWhy, O.HoverCells);
		}
		break;

	case CardKind::START:
		O.HoverCells.push_back(at);
		if (!Valid_Cell(cell)) O.HoverWhy = "Stay inside the map.";
		break;

	default:
		break;
	}
	O.HoverValid = true;
}

} // namespace


void Reset_Session()
{
	O = ObjectToolState{};
}


void On_Restarted()
{
	Clear_Drag_State();
	O.PendingKey = 0;
	O.CardTheater = THEATER_NONE;
	O.CardKindBuilt = -1;
	O.KindCacheTheater = THEATER_NONE;
	Invalidate_Hover();
}


void Clear_Tool()
{
	Clear_Drag_State();
	O.ActiveKind = CardKind::NONE;
	O.ChoiceId = -1;
	O.ChoiceName.clear();
	O.ActiveCard = {};
	O.RemoveActive = false;
	O.PendingKey = 0;
	Invalidate_Hover();
}


bool Tool_Active()
{
	return O.ActiveKind != CardKind::NONE || O.RemoveActive;
}


int Kind_Count()
{
	return int(FeatureKind::COUNT);
}


char const * Kind_Label(int index)
{
	return (index >= 0 && index < int(FeatureKind::COUNT)) ? KIND_LABELS[index] : "";
}


char const * Kind_Title(int index)
{
	return (index >= 0 && index < int(FeatureKind::COUNT)) ? KIND_TITLES[index] : "";
}


int Active_Kind()
{
	return O.Kind;
}


void Select_Kind(int index)
{
	if (index < 0 || index >= int(FeatureKind::COUNT)) return;
	if (O.Kind == index) return;
	O.Kind = index;
	O.Page = 0;
	O.CardKindBuilt = -1;
	Ensure_Cards();
}


void Fit(int places)
{
	O.Places = std::max(1, places);
	if (O.CardKindBuilt >= 0) {
		O.Page = std::clamp(O.Page, 0, Pages() - 1);
	}
}


int Page()
{
	return O.Page;
}


int Pages()
{
	Ensure_Cards();
	return std::max(1, (int(O.Cards.size()) + O.Places - 1) / std::max(1, O.Places));
}


void Turn_Page(int delta)
{
	O.Page = std::clamp(O.Page + delta, 0, Pages() - 1);
}


bool Card_At(int place, bool can_edit, CardInfo & out)
{
	Ensure_Cards();
	int const idx = O.Page * O.Places + place;
	if (place < 0 || idx < 0 || idx >= int(O.Cards.size())) return false;
	out = O.Cards[size_t(idx)];
	out.Active = Is_Card_Active(out);
	out.Enabled = can_edit;
	return true;
}


void Cards_For_Kind(int kind, std::vector<CardInfo> & out)
{
	out = Cached_Kind_Cards(kind);
}


std::string Card_Internal_Id(CardInfo const & card)
{
	switch (card.Kind) {
	case CardKind::TERRAIN:
		if (card.ChoiceId >= 0 && card.ChoiceId < TerrainTypes.Count() && TerrainTypes[card.ChoiceId] != nullptr
			&& TerrainTypes[card.ChoiceId]->Name() != nullptr) {
			return TerrainTypes[card.ChoiceId]->Name();
		}
		break;
	case CardKind::TIBERIUM:
		if (card.ChoiceId >= 0 && card.ChoiceId < Tiberiums.Count() && Tiberiums[card.ChoiceId] != nullptr
			&& Tiberiums[card.ChoiceId]->Name() != nullptr) {
			return Tiberiums[card.ChoiceId]->Name();
		}
		break;
	case CardKind::OVERLAY_ROCK:
	case CardKind::VEINS:
	case CardKind::VEINHOLE:
	case CardKind::WALL:
	case CardKind::OVERLAY:
		if (card.ChoiceId >= 0 && card.ChoiceId < OverlayTypes.Count() && OverlayTypes[card.ChoiceId] != nullptr
			&& OverlayTypes[card.ChoiceId]->Name() != nullptr) {
			return OverlayTypes[card.ChoiceId]->Name();
		}
		break;
	case CardKind::SMUDGE:
		if (card.ChoiceId >= 0 && card.ChoiceId < SmudgeTypes.Count() && SmudgeTypes[card.ChoiceId] != nullptr
			&& SmudgeTypes[card.ChoiceId]->Name() != nullptr) {
			return SmudgeTypes[card.ChoiceId]->Name();
		}
		break;
	case CardKind::START:
		return "START" + std::to_string(card.ChoiceId + 1);
	default:
		break;
	}
	return {};
}


bool Card_Is_Active(CardInfo const & card)
{
	return Is_Card_Active(card);
}


bool Card_Tip_For(CardInfo const & card, bool can_edit, char const * blocked_reason, std::string & title, std::string & body)
{
	title = card.Name;
	if (!can_edit && blocked_reason != nullptr && blocked_reason[0] != '\0') {
		body = blocked_reason;
		return true;
	}
	switch (card.Kind) {
	case CardKind::TERRAIN:
	case CardKind::OVERLAY_ROCK:
		body = "Click open ground to place this tree or rock.";
		break;
	case CardKind::TIBERIUM:
		body = "Click or drag to paint Tiberium. [ and ] change brush size. D changes density.";
		break;
	case CardKind::CLEAR_TIBERIUM:
		body = "Click or drag to clear Tiberium. [ and ] change brush size.";
		break;
	case CardKind::VEINS:
		body = "Click or drag on flat ground to paint Tiberium veins. [ and ] change brush size.";
		break;
	case CardKind::VEINHOLE:
		body = "Click flat open 3x3 ground to place a veinhole.";
		break;
	case CardKind::WALL:
		body = "Click or drag to lay a straight or L-shaped wall line.";
		break;
	case CardKind::OVERLAY:
		body = "Click to place this overlay on the cell.";
		break;
	case CardKind::SMUDGE:
		body = "Click ground to place this crater or scorch mark.";
		break;
	case CardKind::START:
		body = "Click to place or move multiplayer start position " + std::to_string(card.ChoiceId + 1) + ".";
		break;
	default:
		body.clear();
		break;
	}
	return true;
}


bool Card_Tip(int place, bool can_edit, char const * blocked_reason, std::string & title, std::string & body)
{
	CardInfo card;
	if (!Card_At(place, can_edit, card)) return false;
	return Card_Tip_For(card, can_edit, blocked_reason, title, body);
}


bool Is_Remove_Active()
{
	return O.RemoveActive;
}


bool Render_Card_Art(CardInfo const & card, int width, int height, std::vector<std::uint32_t> & out_argb)
{
	if (width <= 0 || height <= 0) return false;
	switch (card.Kind) {
	case CardKind::TERRAIN:
		if (card.ChoiceId >= 0 && card.ChoiceId < TerrainTypes.Count() && TerrainTypes[card.ChoiceId] != nullptr) {
			TerrainTypeClass const * const tt = TerrainTypes[card.ChoiceId];
			PaletteClass const & pal = (tt->IsTiberiumSpawn || tt->IsVeinhole)
				? SchemePalette
				: IsometricTileTypeClass::Ground_Palette(tt->Is_Ground_Art_Borrowed());
			if (Render_Shape_Pixels(static_cast<ShapeSet const *>(tt->Get_Image_Data()), pal, width, height, out_argb, 0)) {
				return true;
			}
		}
		break;

	case CardKind::TIBERIUM:
		if (card.ChoiceId >= 0 && card.ChoiceId < Tiberiums.Count() && Tiberiums[card.ChoiceId] != nullptr
			&& Tiberiums[card.ChoiceId]->Overlay != nullptr) {
			TiberiumClass const * const tib = Tiberiums[card.ChoiceId];
			int const frame = std::min(7, std::max(0, tib->FrameCount - 1));
			if (Render_Shape_Pixels(static_cast<ShapeSet const *>(tib->Overlay->Get_Image_Data()),
					SchemePalette, width, height, out_argb, frame)) {
				return true;
			}
		}
		break;

	case CardKind::CLEAR_TIBERIUM:
		out_argb.assign(size_t(width) * size_t(height), 0xFF0E1215u);
		if (Tiberiums.Count() > 0 && Tiberiums[0] != nullptr && Tiberiums[0]->Overlay != nullptr) {
			Render_Shape_Pixels(static_cast<ShapeSet const *>(Tiberiums[0]->Overlay->Get_Image_Data()),
				SchemePalette, width, height, out_argb, 6);
		}
		Draw_Card_Line(out_argb, width, height, width * 0.22f, height * 0.78f, width * 0.78f, height * 0.22f,
			0xFF6953u, std::max(2.0f, float(width) / 36.0f));
		return true;

	case CardKind::VEINS:
	case CardKind::VEINHOLE:
	case CardKind::WALL:
	case CardKind::OVERLAY:
	case CardKind::OVERLAY_ROCK:
		if (card.ChoiceId >= 0 && card.ChoiceId < OverlayTypes.Count() && OverlayTypes[card.ChoiceId] != nullptr) {
			OverlayTypeClass const * const ov = OverlayTypes[card.ChoiceId];
			bool const uses_scheme = ov->IsTiberium || ov->IsWall
				|| ov->HeapID == OVERLAY_VEINS || ov->HeapID == OVERLAY_VEINHOLE || ov->HeapID == OVERLAY_VEINHOLE_DUMMY;
			PaletteClass const & pal = uses_scheme
				? SchemePalette
				: IsometricTileTypeClass::Ground_Palette(ov->Is_Ground_Art_Borrowed());
			int const pref = (card.Kind == CardKind::VEINS) ? MapObjects::VEIN_SOLID_DATA : 0;
			if (Render_Shape_Pixels(static_cast<ShapeSet const *>(ov->Get_Image_Data()), pal, width, height, out_argb, pref)) {
				return true;
			}
		}
		break;

	case CardKind::SMUDGE:
		if (card.ChoiceId >= 0 && card.ChoiceId < SmudgeTypes.Count() && SmudgeTypes[card.ChoiceId] != nullptr) {
			SmudgeTypeClass const * const st = SmudgeTypes[card.ChoiceId];
			PaletteClass const & pal = IsometricTileTypeClass::Ground_Palette(st->Is_Ground_Art_Borrowed());
			if (Render_Shape_Pixels(static_cast<ShapeSet const *>(st->Get_Image_Data()), pal, width, height, out_argb, 0)) {
				return true;
			}
		}
		break;

	case CardKind::START:
		Render_Start_Plate_Art(card.ChoiceId, width, height, out_argb);
		return true;

	default:
		break;
	}
	out_argb.assign(size_t(width) * size_t(height), 0xFF0E1215u);
	return true;
}


bool Render_Voxel_Pixels(TechnoTypeClass const & type, PaletteClass const & pal, int out_w, int out_h,
	std::vector<std::uint32_t> & out)
{
	VoxelDataStruct const * const parts[3] = {&type.Voxel, &type.AuxVoxel, &type.AuxVoxel2};
	Matrix3D view = Get_Isometric_View_Matrix();
	Matrix3D body(true);
	body.Rotate_Z(0.70f);
	Matrix3D const base_mtx = view * body;

	struct LayerJob {
		VoxelLibrary::LayerInfoStruct const * Info = nullptr;
		Matrix3D Mtx;
	};
	std::vector<LayerJob> jobs;
	float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;

	for (VoxelDataStruct const * part : parts) {
		if (!part || part->VoxLib == nullptr) continue;
		unsigned const lcount = part->VoxLib->Get_Layer_Count();
		bool const has_hva = part->MotLib != nullptr && part->MotLib->Get_Frame_Count() > 0;
		for (unsigned layer = 0; layer < lcount; ++layer) {
			VoxelLibrary::LayerInfoStruct const & li = part->VoxLib->Get_Layer_Info(int(layer), 0);
			if (li.XSize == 0 || li.YSize == 0 || li.ZSize == 0 || !li.StartOffset || !li.DataOffset) continue;
			Matrix3D lm = (has_hva && layer < part->MotLib->Get_Layer_Count())
				? part->MotLib->Get_Layer_Matrix(int(layer), 0)
				: Matrix3D(true);
			Matrix3D const mtx = base_mtx * lm;
			for (int c = 0; c < VOXEL_BOUNDS_COUNT; ++c) {
				Vector3 const p = mtx * li.BoxCorner[c];
				float const px = p.X;
				float const py = -p.Y;
				min_x = std::min(min_x, px);
				max_x = std::max(max_x, px);
				min_y = std::min(min_y, py);
				max_y = std::max(max_y, py);
			}
			jobs.push_back({&li, mtx});
		}
	}
	if (jobs.empty() || max_x <= min_x || max_y <= min_y) return false;

	float const span_x = max_x - min_x;
	float const span_y = max_y - min_y;
	float const scale = std::clamp(std::min(112.0f / span_x, 84.0f / span_y), 0.5f, 4.0f);
	int const bw = std::clamp(int(std::ceil(span_x * scale)) + 6, 8, 160);
	int const bh = std::clamp(int(std::ceil(span_y * scale)) + 6, 8, 128);
	float const ox = 3.0f - min_x * scale;
	float const oy = 3.0f - min_y * scale;

	std::vector<std::uint32_t> buf(size_t(bw) * size_t(bh), 0u);
	std::vector<float> zbuf(size_t(bw) * size_t(bh), -1e9f);
	Vector3 light(0.45f, 0.55f, 0.70f);
	float const llen = light.Length();
	if (llen > 1e-4f) light = light * (1.0f / llen);
	int const splat_x = std::clamp(int(std::ceil(scale)) + 1, 2, 4);
	int const splat_y = std::clamp(int(std::ceil(scale)), 1, 4);

	for (LayerJob & job : jobs) {
		VoxelLibrary::LayerInfoStruct const & li = *job.Info;
		float shades[VOXEL_PALETTE_SIZE];
		for (int i = 0; i < VOXEL_PALETTE_SIZE; ++i) shades[i] = 1.0f;
		if (li.NormalType >= 1 && li.NormalType <= 4 && ::VoxelNormalTables[li.NormalType] != nullptr) {
			Vector3 const * const ntab = ::VoxelNormalTables[li.NormalType];
			int const ncnt = std::min(::VoxelNormalTableEntryCount[li.NormalType], int(VOXEL_PALETTE_SIZE));
			for (int i = 0; i < ncnt; ++i) {
				Vector3 n = job.Mtx.Rotate_Vector(ntab[i]);
				float const nl = n.Length();
				float const ndl = (nl > 1e-4f) ? std::max(0.0f, (n.X * light.X + n.Y * light.Y + n.Z * light.Z) / nl) : 0.5f;
				shades[i] = std::clamp(0.48f + 0.68f * ndl, 0.35f, 1.15f);
			}
		}

		Vector3 const & bmin = li.BoxCorner[2];
		Vector3 const & bmax = li.BoxCorner[4];
		float const dx = (bmax.X - bmin.X) / float(li.XSize);
		float const dy = (bmax.Y - bmin.Y) / float(li.YSize);
		float const dz = (bmax.Z - bmin.Z) / float(li.ZSize);
		unsigned int const * const offsets = reinterpret_cast<unsigned int const *>(li.StartOffset);
		bool const has_normals = (li.NormalType != 0);

		for (unsigned y = 0; y < li.YSize; ++y) {
			float const ly = bmin.Y + (float(y) + 0.5f) * dy;
			for (unsigned x = 0; x < li.XSize; ++x) {
				unsigned int const off = offsets[y * li.XSize + x];
				if (off == UINT_MAX) continue;
				float const lx = bmin.X + (float(x) + 0.5f) * dx;
				unsigned char const * ptr = li.DataOffset + off;
				unsigned z = 0;
				while (z < li.ZSize) {
					unsigned const skip = *ptr++;
					z += skip;
					if (z >= li.ZSize) break;
					unsigned const run = *ptr++;
					if (skip == 0 && run == 0) break;
					for (unsigned r = 0; r < run && z < li.ZSize; ++r, ++z) {
						unsigned char const col = *ptr++;
						unsigned char const norm = *ptr++;
						if (col == 0) continue;
						Vector3 const p = job.Mtx * Vector3(lx, ly, bmin.Z + (float(z) + 0.5f) * dz);
						int const px = int(std::lround(p.X * scale + ox));
						int const py = int(std::lround(-p.Y * scale + oy));
						RGBClass const & c = pal[col];
						float const sh = has_normals ? shades[norm] : 1.0f;
						unsigned const rr = unsigned(std::clamp(int(std::lround(float(c.Get_Red()) * sh)), 0, 255));
						unsigned const gg = unsigned(std::clamp(int(std::lround(float(c.Get_Green()) * sh)), 0, 255));
						unsigned const bb = unsigned(std::clamp(int(std::lround(float(c.Get_Blue()) * sh)), 0, 255));
						std::uint32_t const argb = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
						for (int sy = 0; sy < splat_y; ++sy) {
							int const qy = py + sy;
							if (qy < 0 || qy >= bh) continue;
							for (int sx = 0; sx < splat_x; ++sx) {
								int const qx = px + sx;
								if (qx < 0 || qx >= bw) continue;
								size_t const idx = size_t(qy) * size_t(bw) + size_t(qx);
								if (p.Z >= zbuf[idx]) {
									zbuf[idx] = p.Z;
									buf[idx] = argb;
								}
							}
						}
					}
					ptr++;
				}
			}
		}
	}

	// Fill isolated 1px pinholes between solid voxels.
	for (int y = 1; y + 1 < bh; ++y) {
		for (int x = 1; x + 1 < bw; ++x) {
			size_t const idx = size_t(y) * size_t(bw) + size_t(x);
			if (buf[idx] == 0u && buf[idx - bw] != 0u && buf[idx + bw] != 0u && buf[idx - 1] != 0u && buf[idx + 1] != 0u) {
				buf[idx] = buf[idx - bw];
			}
		}
	}

	int cmin_x = bw, cmin_y = bh, cmax_x = -1, cmax_y = -1;
	for (int y = 0; y < bh; ++y) {
		for (int x = 0; x < bw; ++x) {
			if (buf[size_t(y) * size_t(bw) + size_t(x)] == 0u) continue;
			cmin_x = std::min(cmin_x, x);
			cmin_y = std::min(cmin_y, y);
			cmax_x = std::max(cmax_x, x);
			cmax_y = std::max(cmax_y, y);
		}
	}
	if (cmax_x < cmin_x || cmax_y < cmin_y) return false;

	int const cw = cmax_x - cmin_x + 1;
	int const ch = cmax_y - cmin_y + 1;
	std::vector<std::uint32_t> cropped(size_t(cw) * size_t(ch), 0u);
	for (int y = 0; y < ch; ++y) {
		for (int x = 0; x < cw; ++x) {
			cropped[size_t(y) * size_t(cw) + size_t(x)] = buf[size_t(cmin_y + y) * size_t(bw) + size_t(cmin_x + x)];
		}
	}
	Fit_Into_Card(cropped, cw, ch, out_w, out_h, out);
	return true;
}


PaletteClass const & Techno_Card_Palette(TechnoTypeClass const & type, HouseClass const * house)
{
	if (type.RTTI == RTTI_BUILDINGTYPE) {
		auto const & b = static_cast<BuildingTypeClass const &>(type);
		if (b.IsTerrainPalette) {
			return IsometricTileTypeClass::Ground_Palette(b.Is_Ground_Art_Borrowed());
		}
	}
	if (type.IsRemappable && house != nullptr && house->Scheme >= 0 && house->Scheme < ColorSchemes.Count()
		&& ColorSchemes[house->Scheme] != nullptr) {
		return ColorSchemes[house->Scheme]->Palette;
	}
	return SchemePalette;
}


bool Render_Techno_Fallback_Art(TechnoTypeClass const * type, HouseClass const * house,
	int width, int height, std::vector<std::uint32_t> & out_argb)
{
	if (!type || width <= 0 || height <= 0) return false;
	if (type->RTTI == RTTI_BUILDINGTYPE) {
		auto const * const b = static_cast<BuildingTypeClass const *>(type);
		if (b->IsInvisibleInGame && b->LightIntensity != 0) {
			Render_Light_Post_Art(*b, width, height, out_argb);
			return true;
		}
	}
	PaletteClass const & pal = Techno_Card_Palette(*type, house);
	if (void const * img = type->Get_Image_Data()) {
		if (Render_Shape_Pixels(static_cast<ShapeSet const *>(img), pal, width, height, out_argb, 0)) {
			return true;
		}
	}
	if (type->Voxel.VoxLib != nullptr && Render_Voxel_Pixels(*type, pal, width, height, out_argb)) {
		return true;
	}
	if (type->IsVoxel && type->Graphic_Name()[0] != '\0') {
		float lo[3] = {}, hi[3] = {};
		bool has_box = GpuMesh_Bounds(type->Graphic_Name(), lo, hi);
		if (!has_box) {
			if (VoxMeta::Entry const * const meta = VoxMeta::Global().Find(type->Graphic_Name())) {
				if (meta->HasBoxMin && meta->HasBoxMax) {
					std::copy(meta->BoxMin, meta->BoxMin + 3, lo);
					std::copy(meta->BoxMax, meta->BoxMax + 3, hi);
					has_box = true;
				}
			}
		}
		if (has_box) {
			out_argb.assign(size_t(width) * size_t(height), 0xFF13191Du);
			Matrix3D view = Get_Isometric_View_Matrix();
			Matrix3D body(true);
			body.Rotate_Z(0.70f);
			Matrix3D const mtx = view * body;
			float sx[8] = {}, sy[8] = {};
			float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f;
			for (int i = 0; i < 8; ++i) {
				Vector3 const p = mtx * Vector3((i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1], (i & 4) ? hi[2] : lo[2]);
				sx[i] = p.X;
				sy[i] = -p.Y;
				min_x = std::min(min_x, sx[i]);
				max_x = std::max(max_x, sx[i]);
				min_y = std::min(min_y, sy[i]);
				max_y = std::max(max_y, sy[i]);
			}
			float const span = std::max({ max_x - min_x, max_y - min_y, 1.0f });
			float const scale = (std::min(width, height) * 0.70f) / span;
			float const mx = 0.5f * (min_x + max_x);
			float const my = 0.5f * (min_y + max_y);
			float const cx = width * 0.5f;
			float const cy = height * 0.5f;
			for (int i = 0; i < 8; ++i) {
				sx[i] = cx + (sx[i] - mx) * scale;
				sy[i] = cy + (sy[i] - my) * scale;
			}
			static int const EDGES[12][2] = {
				{0, 1}, {1, 3}, {3, 2}, {2, 0},
				{4, 5}, {5, 7}, {7, 6}, {6, 4},
				{0, 4}, {1, 5}, {2, 6}, {3, 7}
			};
			float const thick = std::max(1.2f, std::min(float(width) / 96.0f, float(height) / 72.0f));
			for (auto const & e : EDGES) {
				Draw_Card_Line(out_argb, width, height, sx[e[0]], sy[e[0]], sx[e[1]], sy[e[1]], 0x7FB8BEu, thick);
			}
			return true;
		}
	}
	out_argb.assign(size_t(width) * size_t(height), 0xFF13191Du);
	float const cx = width * 0.5f;
	float const cy = height * 0.5f;
	float const u = std::min(float(width) / 128.0f, float(height) / 96.0f);
	Draw_Card_Line(out_argb, width, height, cx - 26.0f * u, cy, cx, cy - 16.0f * u, 0x8FA4A8u, 1.8f * u);
	Draw_Card_Line(out_argb, width, height, cx, cy - 16.0f * u, cx + 26.0f * u, cy, 0x8FA4A8u, 1.8f * u);
	Draw_Card_Line(out_argb, width, height, cx + 26.0f * u, cy, cx, cy + 16.0f * u, 0x8FA4A8u, 1.8f * u);
	Draw_Card_Line(out_argb, width, height, cx, cy + 16.0f * u, cx - 26.0f * u, cy, 0x8FA4A8u, 1.8f * u);
	return true;
}


namespace {

bool Activate_Card(CardInfo const & card, std::string & out_msg)
{
	Clear_Tool();
	O.ActiveKind = card.Kind;
	O.ChoiceId = card.ChoiceId;
	O.ChoiceName = card.Name;
	O.ActiveCard = card;
	O.ActiveCard.Active = true;
	if (card.Kind == CardKind::START) {
		O.ActiveStartIdx = std::clamp(card.ChoiceId, 0, MapObjects::START_COUNT - 1);
	}
	out_msg.clear();
	return true;
}

} // namespace


bool Click_Card(int place, std::string & out_msg)
{
	Ensure_Cards();
	int const idx = O.Page * O.Places + place;
	if (place < 0 || idx < 0 || idx >= int(O.Cards.size())) return false;
	return Activate_Card(O.Cards[size_t(idx)], out_msg);
}


bool Pick_Card(int kind, CardInfo const & card, std::string & out_msg)
{
	if (kind >= 0 && kind < int(FeatureKind::COUNT)) {
		Select_Kind(kind);
	}
	return Activate_Card(card, out_msg);
}


bool Start_Remove(std::string & out_msg)
{
	if (O.RemoveActive) {
		Clear_Tool();
		return false;
	}
	Clear_Tool();
	O.RemoveActive = true;
	O.ActiveCard = {CardKind::NONE, -1, "Remove", true, true};
	out_msg.clear();
	return true;
}


bool Copy_At(Cell const & cell, std::string & out_msg)
{
	if (!MapSession::Is_Open() || !Valid_Cell(cell)) {
		out_msg = "There is no feature here.";
		return false;
	}
	MapText::Document const & doc = MapSession::Project().Text();
	MapLand::Place const at{cell.X, cell.Y};

	// 1. Start position at cell.
	if (int const start = MapObjects::Find_Start_At(doc, at); start >= 0) {
		Select_Kind(int(FeatureKind::STARTS));
		Set_Active_Start(start);
		O.ActiveKind = CardKind::START;
		O.ChoiceId = start;
		O.ChoiceName = "Start " + std::to_string(start + 1);
		O.ActiveCard = {CardKind::START, start, O.ChoiceName, true, true};
		out_msg.clear();
		return true;
	}

	// 2. Terrain tree/rock at cell.
	if (auto const tref = MapObjects::Find_Terrain_At(doc, at)) {
		if (auto const t = MapObjects::Get_Terrain(doc, tref->Key)) {
			TerrainType const tid = TerrainTypeClass::From_Name(t->Type.c_str());
			if (tid != TERRAIN_NONE) {
				Select_Kind(int(FeatureKind::TREES));
				for (size_t i = 0; i < O.Cards.size(); ++i) {
					if (O.Cards[i].Kind == CardKind::TERRAIN && O.Cards[i].ChoiceId == int(tid)) {
						O.Page = int(i) / std::max(1, O.Places);
						Click_Card(int(i) % std::max(1, O.Places), out_msg);
						return true;
					}
				}
			}
		}
	}

	// 3. Non-bridge overlay at cell.
	if (MapLand::Land const * const land = Ground::Current_Land()) {
		if (MapLand::Cell const * const lc = land->Get(at.X, at.Y);
			lc && lc->Overlay != MapLand::OVERLAY_NONE && !Is_Bridge_Overlay_Id(lc->Overlay)) {
			int const ov_id = lc->Overlay;
			if (ov_id >= 0 && ov_id < OverlayTypes.Count() && OverlayTypes[ov_id] != nullptr) {
				OverlayTypeClass const * const ov = OverlayTypes[ov_id];
				int target_kind = int(FeatureKind::OVERLAYS);
				if (ov->IsWall) target_kind = int(FeatureKind::WALLS);
				else if (ov->IsTiberium || ov->IsVeins || ov->IsVeinholeMonster) target_kind = int(FeatureKind::TIBERIUM);
				else if (ov->IsARock) target_kind = int(FeatureKind::TREES);
				Select_Kind(target_kind);
				for (size_t i = 0; i < O.Cards.size(); ++i) {
					bool match = O.Cards[i].ChoiceId == ov_id;
					if (ov->IsTiberium && O.Cards[i].Kind == CardKind::TIBERIUM) {
						MapObjects::TiberiumBrush const tb = Brush_For_Tiberium(O.Cards[i].ChoiceId);
						match = (ov_id >= tb.FirstOverlay && ov_id < tb.FirstOverlay + tb.Variety);
					}
					if (match) {
						O.Page = int(i) / std::max(1, O.Places);
						Click_Card(int(i) % std::max(1, O.Places), out_msg);
						return true;
					}
				}
			}
		}
	}

	// 4. Smudge at cell.
	if (auto const sref = MapObjects::Find_Smudge_At(doc, at)) {
		if (auto const sm = MapObjects::Get_Smudge(doc, sref->Key)) {
			SmudgeType const sid = SmudgeTypeClass::From_Name(sm->Type.c_str());
			if (sid != SMUDGE_NONE) {
				Select_Kind(int(FeatureKind::SMUDGES));
				for (size_t i = 0; i < O.Cards.size(); ++i) {
					if (O.Cards[i].Kind == CardKind::SMUDGE && O.Cards[i].ChoiceId == int(sid)) {
						O.Page = int(i) / std::max(1, O.Places);
						Click_Card(int(i) % std::max(1, O.Places), out_msg);
						return true;
					}
				}
			}
		}
	}

	out_msg = "There is no feature here.";
	return false;
}


bool Supports_Drag()
{
	return !O.RemoveActive && (O.ActiveKind == CardKind::TIBERIUM || O.ActiveKind == CardKind::CLEAR_TIBERIUM
		|| O.ActiveKind == CardKind::VEINS || O.ActiveKind == CardKind::WALL);
}


bool Is_Dragging()
{
	return O.Dragging;
}


bool Begin_Drag(Cell const & cell, std::string & out_msg)
{
	if (!Supports_Drag()) return false;
	MapLand::Land const * const land = Ground::Current_Land();
	if (!land) {
		out_msg = "The map ground could not be read.";
		return false;
	}
	MapLand::Place const at{cell.X, cell.Y};
	if (!land->In_Bounds(at.X, at.Y)) {
		out_msg = "Stay inside the map.";
		return false;
	}

	O.Dragging = true;
	O.DragStart = at;
	O.DragCurrent = at;
	O.DragCells.clear();
	O.DragCellSet.clear();
	if (O.ActiveKind != CardKind::WALL) {
		for (MapLand::Place const & p : LandBrush::Brush_Cells(*land, at, Current_Tib_Brush_Size())) {
			if (O.DragCellSet.insert(Pack_Place(p.X, p.Y)).second) O.DragCells.push_back(p);
		}
	}
	Invalidate_Hover();
	out_msg.clear();
	return true;
}


bool Drag_Move(Cell const & cell, std::string & out_msg)
{
	if (!O.Dragging) return false;
	MapLand::Land const * const land = Ground::Current_Land();
	if (!land) return false;
	MapLand::Place const at{cell.X, cell.Y};
	if (!land->In_Bounds(at.X, at.Y) || at == O.DragCurrent) return false;

	O.DragCurrent = at;
	if (O.ActiveKind != CardKind::WALL) {
		for (MapLand::Place const & p : LandBrush::Brush_Cells(*land, at, Current_Tib_Brush_Size())) {
			if (O.DragCellSet.insert(Pack_Place(p.X, p.Y)).second) O.DragCells.push_back(p);
		}
	}
	Invalidate_Hover();
	out_msg.clear();
	return true;
}


bool End_Drag(std::string & out_msg)
{
	if (!O.Dragging) return false;
	MapLand::Place const from = O.DragStart;
	MapLand::Place const to = O.DragCurrent;
	std::vector<MapLand::Place> const cells = O.DragCells;
	Clear_Drag_State();

	MapLand::Land const * const land = Ground::Current_Land();
	if (!land) {
		out_msg = "The map ground could not be read.";
		return false;
	}
	std::vector<LandPlan::Standing> const & standing = Ground::Current_Standing();

	LandPlan::Plan plan;
	std::string label;
	if (O.ActiveKind == CardKind::WALL) {
		MapObjects::WallSpec spec{O.ChoiceId, {}};
		plan = MapObjects::Plan_Wall_Line(*land, spec, from, to, standing);
		label = "Lay " + O.ChoiceName;
	} else if (O.ActiveKind == CardKind::TIBERIUM) {
		plan = MapObjects::Paint_Tiberium(*land, cells, Brush_For_Tiberium(O.ChoiceId), O.TibDensity, O.TibSeed++, standing);
		label = "Paint " + O.ChoiceName;
	} else if (O.ActiveKind == CardKind::CLEAR_TIBERIUM) {
		// Clear across all Tiberium varieties by applying each variety's clear brush in turn.
		MapLand::Land work = *land;
		for (int i = 0; i < Tiberiums.Count(); ++i) {
			if (!Tiberiums[i] || !Tiberiums[i]->Overlay || Tiberiums[i]->Variety <= 0) continue;
			LandPlan::Plan const part = MapObjects::Clear_Tiberium(work, cells, Brush_For_Tiberium(i));
			if (part.Can() && !part.Cells.Empty()) work.Apply(part.Cells);
		}
		plan.Cells = MapLand::Land::Diff(*land, work);
		plan.Shown = cells;
		label = "Clear Tiberium";
	} else if (O.ActiveKind == CardKind::VEINS) {
		plan = MapObjects::Paint_Veins(*land, cells, O.ChoiceId, standing);
		label = "Paint veins";
	} else {
		return false;
	}

	Invalidate_Hover();
	return Ground::Commit_Overlay_Plan(label, plan, out_msg);
}


void Cancel_Drag()
{
	if (!O.Dragging) return;
	Clear_Drag_State();
	Invalidate_Hover();
}


bool Commit_Object_Change(std::string_view label,
	std::function<void(MapText::Document &)> const & edit,
	std::vector<MapObjects::ObjectRef> const * select_after)
{
	if (!MapSession::Is_Open()) return false;
	bool const changed = MapSession::Change_Text(label, edit);
	if (!changed) return false;

	MapObjects::LiveSyncReport const rep = MapObjects::Sync_Live(MapSession::Project().Text());
	if (select_after != nullptr && !select_after->empty()) {
		MapObjects::Select_Live(*select_after);
	}
	MapSession::Note_Live_Sync(rep.NeedsReload);
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Invalidate_Hover();
	return true;
}


bool Click_Map(Cell const & cell, std::string & out_msg)
{
	if (O.RemoveActive) return Remove_At(cell, nullptr, out_msg);
	if (O.ActiveKind == CardKind::NONE) return false;
	if (Supports_Drag()) {
		if (!Begin_Drag(cell, out_msg)) return false;
		return End_Drag(out_msg);
	}
	if (!MapSession::Is_Open()) {
		out_msg = "A random map has no file.";
		return false;
	}
	MapLand::Land const * const land = Ground::Current_Land();
	if (!land) {
		out_msg = "The map ground could not be read.";
		return false;
	}
	MapLand::Place const at{cell.X, cell.Y};
	std::vector<LandPlan::Standing> const & standing = Ground::Current_Standing();

	switch (O.ActiveKind) {
	case CardKind::TERRAIN: {
		if (O.ChoiceId < 0 || O.ChoiceId >= TerrainTypes.Count() || !TerrainTypes[O.ChoiceId]) return false;
		TerrainTypeClass const & tt = *TerrainTypes[O.ChoiceId];
		std::vector<MapLand::Place> cells;
		if (!Cell_Open_For_Terrain(tt, cell, out_msg, cells)) return false;
		bool const ok = Commit_Object_Change("Place " + O.ChoiceName, [&](MapText::Document & doc) {
			MapObjects::Terrain t;
			t.At = at;
			t.Type = tt.Name();
			MapObjects::Add_Terrain(doc, std::move(t));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	case CardKind::OVERLAY_ROCK:
	case CardKind::OVERLAY: {
		LandPlan::Plan const plan = MapObjects::Place_Overlay(*land, O.ChoiceId, 0, at, false, standing);
		return Ground::Commit_Overlay_Plan("Place " + O.ChoiceName, plan, out_msg);
	}

	case CardKind::VEINHOLE: {
		LandPlan::Plan const plan = Plan_Veinhole_At(*land, at, standing);
		return Ground::Commit_Overlay_Plan("Place Veinhole", plan, out_msg);
	}

	case CardKind::SMUDGE: {
		if (O.ChoiceId < 0 || O.ChoiceId >= SmudgeTypes.Count() || !SmudgeTypes[O.ChoiceId]) return false;
		SmudgeTypeClass const & st = *SmudgeTypes[O.ChoiceId];
		std::vector<MapLand::Place> cells;
		if (!Cell_Open_For_Smudge(st, cell, out_msg, cells)) return false;
		bool const ok = Commit_Object_Change("Place " + O.ChoiceName, [&](MapText::Document & doc) {
			MapObjects::Smudge sm;
			sm.Type = st.Name();
			sm.At = at;
			sm.Data = 0;
			MapObjects::Add_Smudge(doc, std::move(sm));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	case CardKind::START: {
		if (!Valid_Cell(cell)) {
			out_msg = "Stay inside the map.";
			return false;
		}
		int const idx = std::clamp(O.ActiveStartIdx, 0, MapObjects::START_COUNT - 1);
		bool const ok = Commit_Object_Change("Move start " + std::to_string(idx + 1), [&](MapText::Document & doc) {
			MapObjects::Set_Start(doc, idx, at);
		});
		if (ok) {
			out_msg = "Start " + std::to_string(idx + 1) + " set.";
		}
		return ok;
	}

	default:
		return false;
	}
}


bool Remove_At(Cell const & cell, ObjectClass * obj, std::string & out_msg)
{
	if (!MapSession::Is_Open()) {
		out_msg = "A random map has no file.";
		return false;
	}
	MapLand::Place const at{cell.X, cell.Y};
	MapText::Document const & doc = MapSession::Project().Text();

	// 1. Start position if on Starts kind or standing on a start waypoint.
	if (int const start = MapObjects::Find_Start_At(doc, at); start >= 0) {
		bool const ok = Commit_Object_Change("Remove start " + std::to_string(start + 1), [&](MapText::Document & d) {
			MapObjects::Remove_Start(d, start);
		});
		if (ok) {
			out_msg = "Start " + std::to_string(start + 1) + " removed.";
			return true;
		}
	}

	// 2. Terrain tree/rock at cell.
	if (auto const tref = MapObjects::Find_Terrain_At(doc, at)) {
		bool const ok = Commit_Object_Change("Remove tree", [&](MapText::Document & d) {
			MapObjects::Remove_Object(d, *tref);
		});
		if (ok) {
			out_msg = "Feature removed.";
			return true;
		}
	}

	// 3. Non-bridge overlay at cell (walls, Tiberium, veins, crates, props, rocks, tracks).
	if (MapLand::Land const * const land = Ground::Current_Land()) {
		if (MapLand::Cell const * const lc = land->Get(at.X, at.Y);
			lc && lc->Overlay != MapLand::OVERLAY_NONE && !Is_Bridge_Overlay_Id(lc->Overlay)) {
			LandPlan::Plan plan;
			if (lc->Overlay == int(OVERLAY_VEINHOLE)) {
				// Clear the 3x3 veinhole and its dummy ring together.
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						MapLand::Cell const * const nc = land->Get(at.X + dx, at.Y + dy);
						if (!nc) continue;
						if (nc->Overlay == int(OVERLAY_VEINHOLE) || nc->Overlay == int(OVERLAY_VEINHOLE_DUMMY)) {
							MapLand::Cell cleared = *nc;
							cleared.Overlay = MapLand::OVERLAY_NONE;
							cleared.OverlayData = 0;
							plan.Cells.Edits.push_back({at.X + dx, at.Y + dy, *nc, cleared});
						}
					}
				}
			} else {
				plan = MapObjects::Clear_Overlay_At(*land, at, All_Wall_Overlay_Ids());
			}
			if (plan.Can() && !plan.Cells.Empty()) {
				if (Ground::Commit_Overlay_Plan("Remove overlay", plan, out_msg)) {
					out_msg = "Overlay removed.";
					return true;
				}
			}
		}
	}

	// 4. Smudge at cell.
	if (auto const sref = MapObjects::Find_Smudge_At(doc, at)) {
		bool const ok = Commit_Object_Change("Remove smudge", [&](MapText::Document & d) {
			MapObjects::Remove_Object(d, *sref);
		});
		if (ok) {
			out_msg = "Smudge removed.";
			return true;
		}
	}

	// 5. Base node if Base plan mode is active.
	if (O.BasePlanMode) {
		int const side = Palette_Side();
		HouseClass const * const house = (side >= 0 && side < Houses.Count()) ? Houses[side] : nullptr;
		if (house != nullptr) {
			std::string const hname = Map_House_Name(house);
			std::vector<MapObjects::BaseNode> const nodes = MapObjects::Read_Base_Nodes(doc, hname);
			for (int i = int(nodes.size()) - 1; i >= 0; --i) {
				if (nodes[size_t(i)].At == at) {
					bool const changed = MapSession::Change_Text("Remove base node", [&](MapText::Document & d) {
						MapObjects::Remove_Base_Node(d, hname, nodes[size_t(i)].Index);
					});
					if (changed) {
						MapSession::Note_Live_Sync(true);
						Map.Flag_To_Redraw(GS_REDRAW_ALL);
						out_msg = "Base node removed.";
						return true;
					}
				}
			}
		}
	}

	(void)obj;
	out_msg = "There is no feature here.";
	return false;
}


// =============================================================================
// House name mapping
// =============================================================================

bool Is_Passive_House(HouseClass const * house)
{
	if (!house || !house->Class) return false;
	return house->Class->IsMultiplayPassive
		|| Compare_NoCase(house->Class->Name(), "Neutral") == 0
		|| Compare_NoCase(house->Class->Name(), "Special") == 0
		|| Compare_NoCase(house->Class->Name(), "Civilian") == 0;
}


std::string Map_House_Name(HouseClass const * house)
{
	if (!house || !house->Class) return "Neutral";
	if (Session.Type == GAME_NORMAL) return house->Class->Name();
	if (Is_Passive_House(house)) return house->Class->Name();
	if (house->SpawnWaypoint >= 0 && house->SpawnWaypoint < SPAWN_HOUSE_COUNT) {
		return Spawn_House_Name(house->SpawnWaypoint);
	}
	return house->Class->Name();
}


std::string Friendly_House_Label(std::string_view ini_house)
{
	if (ini_house.empty()) return "Side";
	std::string const copy(ini_house);
	int const wp = Spawn_House_Waypoint(copy.c_str());
	if (wp >= 0) {
		for (int i = 0; i < Houses.Count(); ++i) {
			HouseClass const * const h = Houses[i];
			if (!h || h->IsObserver || Is_Passive_House(h)) continue;
			if (h->SpawnWaypoint == wp) {
				if (h == PlayerPtr) return "You";
				return (char const *)h->IniName;
			}
		}
		return "Start " + std::to_string(wp + 1);
	}
	for (int i = 0; i < Houses.Count(); ++i) {
		HouseClass const * const h = Houses[i];
		if (!h || !h->Class) continue;
		if (Compare_NoCase(h->Class->Name(), ini_house) == 0) {
			if (h == PlayerPtr) return "You";
			return h->Class->Name();
		}
	}
	return copy;
}


// =============================================================================
// Techno placement validation & execution (Buildings, Upgrades, Units, Infantry, Aircraft, Base nodes)
// =============================================================================

PlaceCheck Check_Techno_Place(TechnoTypeClass const * type, HouseClass const * house, Cell const & cell, bool base_plan,
	std::vector<ObjectClass const *> const & ignore)
{
	PlaceCheck res;
	if (!type || !house) {
		res.Why = "Choose a side and type first.";
		return res;
	}
	if (!Valid_Cell(cell)) {
		res.Cells.push_back({cell.X, cell.Y});
		res.Why = "Stay inside the map.";
		return res;
	}

	if (type->RTTI == RTTI_BUILDINGTYPE) {
		auto const * const btype = static_cast<BuildingTypeClass const *>(type);

		// Base plan node mode: only needs footprint inside map bounds.
		if (base_plan) {
			if (!btype->PowersUpBuilding.empty()) {
				res.Cells.push_back({cell.X, cell.Y});
				res.Why = "Upgrades cannot be added as base plan nodes.";
				return res;
			}
			bool all_in = true;
			if (Cell const * list = btype->Occupy_List(false)) {
				for (; *list != REFRESH_EOL; ++list) {
					Cell const c(cell.X + list->X, cell.Y + list->Y);
					res.Cells.push_back({c.X, c.Y});
					if (!Valid_Cell(c)) all_in = false;
				}
			}
			if (res.Cells.empty()) res.Cells.push_back({cell.X, cell.Y});
			res.Valid = all_in;
			if (!all_in) res.Why = "Stay inside the map.";
			return res;
		}

		// Building upgrade (e.g. Power Turbine, Vulcan/RPG/SAM upgrade, Plugs).
		if (!btype->PowersUpBuilding.empty()) {
			BuildingClass * const host = Map[cell].Cell_Building();
			if (!host || !host->Class || !host->IsActive || host->IsInLimbo) {
				res.Cells.push_back({cell.X, cell.Y});
				res.Why = "Place on a matching building.";
				return res;
			}
			Cell const origin = host->PositionCoord.As_Cell();
			if (Cell const * list = host->Class->Occupy_List(false)) {
				for (; *list != REFRESH_EOL; ++list) res.Cells.push_back({origin.X + list->X, origin.Y + list->Y});
			}
			if (res.Cells.empty()) res.Cells.push_back({origin.X, origin.Y});

			if (Compare_NoCase(host->Class->Name(), (char const *)btype->PowersUpBuilding) != 0) {
				res.Why = "Needs a " + std::string(btype->PowersUpBuilding) + " underneath.";
				StructType const req_id = BuildingTypeClass::From_Name((char const *)btype->PowersUpBuilding);
				if (req_id != STRUCT_NONE && int(req_id) < BuildingTypes.Count() && BuildingTypes[req_id]) {
					res.Why = "Place on a " + std::string(BuildingTypes[req_id]->Full_Name()) + ".";
				}
				return res;
			}
			if (host->House != house) {
				res.Why = "That building belongs to another side.";
				return res;
			}
			if (!MapSession::Is_Open()) {
				res.Why = "A random map has no file.";
				return res;
			}
			std::vector<MapObjects::Structure> const structs = MapObjects::Read_Structures(MapSession::Project().Text());
			for (MapObjects::Structure const & s : structs) {
				if (s.At.X == origin.X && s.At.Y == origin.Y && Compare_NoCase(s.Type, host->Class->Name()) == 0) {
					int const max_slots = std::min(host->Class->Upgrades, MapObjects::MAX_UPGRADES);
					if (s.UpgradeCount >= max_slots) {
						res.Why = "No free upgrade slot on this building.";
						return res;
					}
					res.HostKey = s.Key;
					res.Valid = true;
					return res;
				}
			}
			res.Why = "This building is not in the map file.";
			return res;
		}

		// Regular building (including civilian structures and invisible light posts).
		bool const is_light_post = btype->IsInvisibleInGame && btype->LightIntensity != 0;
		if (Cell const * list = btype->Occupy_List(false)) {
			for (; *list != REFRESH_EOL; ++list) {
				res.Cells.push_back({cell.X + list->X, cell.Y + list->Y});
			}
		}
		if (res.Cells.empty()) res.Cells.push_back({cell.X, cell.Y});

		int const base_h = Map[cell].Height;
		for (MapLand::Place const & p : res.Cells) {
			Cell const c(p.X, p.Y);
			if (!Valid_Cell(c)) {
				res.Why = "Stay inside the map.";
				return res;
			}
			CellClass const & here = Map[c];
			if (is_light_post) {
				if (here.Cell_Building() != nullptr && !Is_Ignored(here.Cell_Building(), ignore)) {
					res.Why = "A building is already here.";
					return res;
				}
				continue;
			}
			if (here.IsUnderBridge || here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge()) {
				res.Why = "A bridge is in the way.";
				return res;
			}
			if (here.Ramp != RAMP_NONE || here.Height != base_h) {
				res.Why = "Ground must be flat.";
				return res;
			}
			LandType const land = here.Land_Type();
			if (land == LAND_WATER || land == LAND_ROCK || land == LAND_WALL) {
				res.Why = (land == LAND_WATER) ? "Cannot build on water." : "Cannot build on this ground.";
				return res;
			}
			if (here.Cell_Solid_Terrain()) {
				res.Why = "Blocked by terrain.";
				return res;
			}
			for (ObjectClass * obj = here.Cell_Occupier(); obj; obj = obj->Next) {
				if (!Is_Ignored(obj, ignore)) {
					res.Why = "Blocked. Choose open ground.";
					return res;
				}
			}
			if (here.Cell_Building() != nullptr && !Is_Ignored(here.Cell_Building(), ignore)) {
				res.Why = "Blocked. Choose open ground.";
				return res;
			}
		}
		res.Valid = true;
		return res;
	}

	res.Cells.push_back({cell.X, cell.Y});
	if (type->RTTI == RTTI_AIRCRAFTTYPE) {
		res.Valid = Cell_Open_For_Aircraft(cell, house, ignore);
		if (!res.Valid) res.Why = "Blocked. Choose open ground or a helipad.";
		return res;
	}

	res.Valid = Cell_Open_For_Foot(cell, *type, house, ignore);
	if (!res.Valid) res.Why = "Blocked. Choose open ground.";
	return res;
}


bool Place_Techno(TechnoTypeClass const * type, HouseClass const * house, Cell const & cell, std::string & out_msg)
{
	if (!MapSession::Is_Open()) {
		out_msg = "A random map has no file.";
		return false;
	}
	bool const base_plan = O.BasePlanMode && type != nullptr && type->RTTI == RTTI_BUILDINGTYPE;
	PlaceCheck const chk = Check_Techno_Place(type, house, cell, base_plan);
	if (!chk.Valid) {
		out_msg = chk.Why.empty() ? "Blocked. Choose open ground." : chk.Why;
		return false;
	}

	std::string const house_name = Map_House_Name(house);
	int const facing = Place_Facing();
	std::string const mission = (house == PlayerPtr || Is_Passive_House(house)) ? "Guard" : "Area Guard";

	if (type->RTTI == RTTI_BUILDINGTYPE) {
		auto const * const btype = static_cast<BuildingTypeClass const *>(type);
		if (base_plan) {
			bool const changed = MapSession::Change_Text("Add base node", [&](MapText::Document & doc) {
				MapObjects::Add_Base_Node(doc, house_name, btype->Name(), {cell.X, cell.Y}, Session.Type != GAME_NORMAL);
			});
			if (changed) {
				MapSession::Note_Live_Sync(true);
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
				Invalidate_Hover();
				out_msg.clear();
			}
			return changed;
		}
		if (!chk.HostKey.empty()) {
			int const max_slots = std::min(Map[cell].Cell_Building()->Class->Upgrades, MapObjects::MAX_UPGRADES);
			bool const ok = Commit_Object_Change("Upgrade " + std::string(btype->Full_Name()), [&](MapText::Document & doc) {
				MapObjects::Add_Structure_Upgrade(doc, chk.HostKey, btype->Name(), max_slots);
			});
			if (ok) out_msg.clear();
			return ok;
		}
		bool const ok = Commit_Object_Change("Place " + std::string(btype->Full_Name()), [&](MapText::Document & doc) {
			MapObjects::Structure s;
			s.House = house_name;
			s.Type = btype->Name();
			s.Health = MapObjects::MAX_HEALTH;
			s.At = {cell.X, cell.Y};
			s.Facing = facing;
			s.Powered = true;
			MapObjects::Add_Structure(doc, std::move(s));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	if (type->RTTI == RTTI_AIRCRAFTTYPE) {
		bool const ok = Commit_Object_Change("Place " + std::string(type->Full_Name()), [&](MapText::Document & doc) {
			MapObjects::Aircraft air;
			air.House = house_name;
			air.Type = type->Name();
			air.Health = MapObjects::MAX_HEALTH;
			air.At = {cell.X, cell.Y};
			air.Facing = facing;
			air.Mission = mission;
			MapObjects::Add_Aircraft(doc, std::move(air));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	if (type->RTTI == RTTI_INFANTRYTYPE) {
		int const spot = Pick_Free_Infantry_Spot(cell);
		bool const ok = Commit_Object_Change("Place " + std::string(type->Full_Name()), [&](MapText::Document & doc) {
			MapObjects::Infantry inf;
			inf.House = house_name;
			inf.Type = type->Name();
			inf.Health = MapObjects::MAX_HEALTH;
			inf.At = {cell.X, cell.Y};
			inf.Spot = spot;
			inf.Mission = mission;
			inf.Facing = facing;
			MapObjects::Add_Infantry(doc, std::move(inf));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	if (type->RTTI == RTTI_UNITTYPE) {
		bool const ok = Commit_Object_Change("Place " + std::string(type->Full_Name()), [&](MapText::Document & doc) {
			MapObjects::Unit u;
			u.House = house_name;
			u.Type = type->Name();
			u.Health = MapObjects::MAX_HEALTH;
			u.At = {cell.X, cell.Y};
			u.Facing = facing;
			u.Mission = mission;
			MapObjects::Add_Unit(doc, std::move(u));
		});
		if (ok) out_msg.clear();
		return ok;
	}

	return false;
}


// =============================================================================
// Placing & Feature options
// =============================================================================

int Place_Facing()
{
	return MapObjects::Compass_Dir(O.PlaceFacingIdx);
}


bool Step_Place_Facing(int delta)
{
	O.PlaceFacingIdx = Cycle_Index(O.PlaceFacingIdx, MapObjects::COMPASS_COUNT, delta);
	Invalidate_Hover();
	return true;
}


bool Is_Base_Plan_Mode()
{
	return O.BasePlanMode;
}


bool Toggle_Base_Plan_Mode()
{
	O.BasePlanMode = !O.BasePlanMode;
	Invalidate_Hover();
	return true;
}


int Tib_Brush_Size()
{
	return Current_Tib_Brush_Size();
}


bool Set_Tib_Brush_Size(int size)
{
	if (O.Dragging) return false;
	for (int i = 0; i < LandBrush::BRUSH_SIZE_COUNT; ++i) {
		if (LandBrush::BRUSH_SIZES[i] == size) {
			O.TibBrushIdx = i;
			Invalidate_Hover();
			return true;
		}
	}
	return false;
}


bool Step_Tib_Brush_Size(int delta)
{
	if (O.Dragging) return false;
	O.TibBrushIdx = Cycle_Index(O.TibBrushIdx, LandBrush::BRUSH_SIZE_COUNT, delta);
	Invalidate_Hover();
	return true;
}


MapObjects::TiberiumDensity Tib_Density()
{
	return O.TibDensity;
}


bool Step_Tib_Density(int delta)
{
	if (O.Dragging) return false;
	int const next = Cycle_Index(int(O.TibDensity), 3, delta);
	O.TibDensity = static_cast<MapObjects::TiberiumDensity>(next);
	Invalidate_Hover();
	return true;
}


int Active_Start()
{
	return O.ActiveStartIdx;
}


bool Set_Active_Start(int index)
{
	if (index < 0 || index >= MapObjects::START_COUNT) return false;
	O.ActiveStartIdx = index;
	if (O.ActiveKind == CardKind::START) {
		O.ChoiceId = index;
		O.ChoiceName = "Start " + std::to_string(index + 1);
		O.ActiveCard = {CardKind::START, index, O.ChoiceName, true, true};
	}
	Invalidate_Hover();
	return true;
}


// =============================================================================
// Bottom-bar options (Features, Placing, and Multi-selection Properties)
// =============================================================================

bool Active_Tool_Card(CardInfo & out)
{
	if (!Tool_Active()) return false;
	out = O.ActiveCard;
	return true;
}


std::string Active_Tool_Subtitle()
{
	// Leave empty wherever the bottom-bar buttons beside it already show the state.
	return "";
}


std::vector<BarOption> Feature_Options()
{
	std::vector<BarOption> out;
	if (O.RemoveActive) return out;

	auto add_tib_sizes = [&]() {
		int const cur = Current_Tib_Brush_Size();
		for (int i = 0; i < LandBrush::BRUSH_SIZE_COUNT; ++i) {
			int const sz = LandBrush::BRUSH_SIZES[i];
			std::string const num = std::to_string(sz);
			out.push_back({
				num, BarSign::NONE, BarKind::NUMBER, "[ / ]",
				"Brush " + num + "x" + num,
				"Sets the brush size to " + num + " by " + num + " cells.",
				cur == sz, true, 0, BarAction::TIB_BRUSH_SIZE, sz
			});
		}
	};

	if (O.ActiveKind == CardKind::TIBERIUM) {
		add_tib_sizes();
		out.push_back({
			Density_Label(O.TibDensity), BarSign::DENSITY, BarKind::BUTTON, "D",
			std::string("Density: ") + Density_Label(O.TibDensity),
			"Steps Tiberium fill density between Light, Medium and Full.",
			O.TibDensity == MapObjects::TiberiumDensity::FULL, true, 1, BarAction::TIB_DENSITY, 1
		});
	} else if (O.ActiveKind == CardKind::CLEAR_TIBERIUM || O.ActiveKind == CardKind::VEINS) {
		add_tib_sizes();
	} else if (O.ActiveKind == CardKind::START) {
		for (int i = 0; i < MapObjects::START_COUNT; ++i) {
			std::string const num = std::to_string(i + 1);
			out.push_back({
				num, BarSign::NONE, BarKind::NUMBER, num,
				"Start " + num,
				"Places multiplayer start position " + num + ".",
				O.ActiveStartIdx == i, true, 0, BarAction::START_NUMBER, i + 1
			});
		}
	}
	return out;
}


std::vector<BarOption> Place_Options(TechnoTypeClass const * held_type, bool on_building_tab)
{
	std::vector<BarOption> out;
	if (!held_type) return out;

	bool const is_building = held_type->RTTI == RTTI_BUILDINGTYPE;
	bool const is_upgrade = is_building && !static_cast<BuildingTypeClass const *>(held_type)->PowersUpBuilding.empty();

	if (!O.BasePlanMode && !is_upgrade) {
		char const * const dir = MapObjects::Compass_Label(O.PlaceFacingIdx);
		out.push_back({
			std::string("Face ") + dir, BarSign::FACING, BarKind::BUTTON, "R",
			std::string("Facing: ") + dir,
			"Turns the object clockwise before placing.",
			false, true, 0, BarAction::OBJ_FACING, 1
		});
	}
	if ((on_building_tab || is_building) && !is_upgrade && MapSession::Is_Open()) {
		out.push_back({
			"Base plan", BarSign::BASE_PLAN, BarKind::BUTTON, "B",
			"Base plan",
			"Places numbered AI base plan ghosts instead of standing structures.",
			O.BasePlanMode, true, 1, BarAction::BASE_PLAN, 0
		});
	}
	return out;
}


std::vector<BarOption> Selection_Options(std::vector<int> const & seats)
{
	std::vector<BarOption> out;
	if (!MapSession::Is_Open()) return out;
	std::vector<MapObjects::ObjectRef> const refs = MapObjects::Live_Selected();
	if (refs.empty()) return out;

	MapObjects::SelectionSummary const sum = MapObjects::Summarize_Selection(MapSession::Project().Text(), refs);
	if (sum.Count <= 0) return out;

	if (sum.House.Present) {
		std::string const val = sum.House.Mixed ? "Mixed" : Friendly_House_Label(sum.House.Value);
		out.push_back({
			val, BarSign::SIDE, BarKind::BUTTON, "",
			"Side: " + val,
			"Changes the owning side of every selected object.",
			false, !seats.empty(), 0, BarAction::OBJ_SIDE, 1
		});
	}
	if (sum.Facing.Present) {
		std::string const val = sum.Facing.Mixed
			? "Mixed"
			: std::string(MapObjects::Compass_Label(MapObjects::Nearest_Compass(sum.Facing.Value)));
		out.push_back({
			sum.Facing.Mixed ? "Mixed" : ("Face " + val), BarSign::FACING, BarKind::BUTTON, "R",
			"Facing: " + val,
			"Turns every selected object clockwise.",
			false, true, 0, BarAction::OBJ_FACING, 1
		});
	}
	if (sum.Health.Present) {
		std::string const val = sum.Health.Mixed ? "Mixed" : Format_Health_Percent(sum.Health.Value);
		out.push_back({
			val, BarSign::HEALTH, BarKind::BUTTON, "",
			"Health: " + val,
			"Steps health through 100%, 75%, 50% and 25%.",
			false, true, 0, BarAction::OBJ_HEALTH, 1
		});
	}
	if (sum.Rank.Present) {
		std::string const val = sum.Rank.Mixed ? "Mixed" : std::string(MapObjects::Rank_Label(sum.Rank.Value));
		out.push_back({
			val, BarSign::RANK, BarKind::BUTTON, "",
			"Rank: " + val,
			"Steps rank between Rookie, Veteran and Elite.",
			!sum.Rank.Mixed && sum.Rank.Value >= MapObjects::RANK_VETERAN, true, 0, BarAction::OBJ_RANK, 1
		});
	}
	out.push_back({
		"More...", BarSign::MORE, BarKind::BUTTON, "F8",
		"Object properties",
		"Opens the full properties page for the selected object(s).",
		false, true, 0, BarAction::OBJ_MORE, 0
	});
	return out;
}


bool Apply_Option(BarAction action, int value, std::vector<int> const & seats, bool using_place_tool, std::string & out_msg)
{
	switch (action) {
	case BarAction::TIB_BRUSH_SIZE:
		return Set_Tib_Brush_Size(value);
	case BarAction::TIB_DENSITY:
		return Step_Tib_Density(value != 0 ? value : 1);
	case BarAction::START_NUMBER:
		return Set_Active_Start(value - 1);
	case BarAction::BASE_PLAN:
		return Toggle_Base_Plan_Mode();
	case BarAction::OBJ_MORE:
		if (!MapSession::Is_Open() || MapObjects::Live_Selected().empty()) return false;
		MapObjects::Request_Properties_Dialog();
		return true;
	case BarAction::OBJ_FACING:
		if (using_place_tool) {
			return Step_Place_Facing(value != 0 ? value : 1);
		}
		break;
	default:
		break;
	}

	if (!MapSession::Is_Open()) return false;
	std::vector<MapObjects::ObjectRef> const refs = MapObjects::Live_Selected();
	if (refs.empty()) return false;

	MapObjects::SelectionSummary const sum = MapObjects::Summarize_Selection(MapSession::Project().Text(), refs);
	MapObjects::PropertyPatch patch;
	std::string label;

	switch (action) {
	case BarAction::OBJ_SIDE: {
		if (!sum.House.Present || seats.empty()) return false;
		std::vector<std::string> names;
		names.reserve(seats.size());
		for (int seat : seats) {
			if (seat >= 0 && seat < Houses.Count() && Houses[seat] != nullptr) {
				names.push_back(Map_House_Name(Houses[seat]));
			}
		}
		if (names.empty()) return false;
		int cur = -1;
		if (!sum.House.Mixed) {
			for (int i = 0; i < int(names.size()); ++i) {
				if (Compare_NoCase(names[size_t(i)], sum.House.Value) == 0) {
					cur = i;
					break;
				}
			}
		}
		int const next = (cur < 0) ? 0 : Cycle_Index(cur, int(names.size()), value != 0 ? value : 1);
		patch.House = names[size_t(next)];
		label = "Change side";
		break;
	}

	case BarAction::OBJ_FACING: {
		if (!sum.Facing.Present) return false;
		int const delta = value != 0 ? value : 1;
		int const base_idx = sum.Facing.Mixed ? 0 : MapObjects::Nearest_Compass(sum.Facing.Value);
		int const next_dir = MapObjects::Compass_Dir(base_idx + delta);
		patch.Facing = next_dir;
		label = "Turn object";
		break;
	}

	case BarAction::OBJ_HEALTH: {
		if (!sum.Health.Present) return false;
		int const next_hp = sum.Health.Mixed ? MapObjects::MAX_HEALTH : Step_Health_Value(sum.Health.Value);
		patch.Health = next_hp;
		label = "Set health";
		break;
	}

	case BarAction::OBJ_RANK: {
		if (!sum.Rank.Present) return false;
		int const next_rank = sum.Rank.Mixed ? MapObjects::RANK_VETERAN : MapObjects::Step_Rank(sum.Rank.Value, value != 0 ? value : 1);
		patch.Rank = next_rank;
		label = "Set rank";
		break;
	}

	default:
		return false;
	}

	bool const ok = Commit_Object_Change(label, [&](MapText::Document & doc) {
		MapObjects::Apply_Property_Patch(doc, refs, patch);
	}, &refs);
	if (ok) out_msg.clear();
	return ok;
}


// =============================================================================
// Hotkeys
// =============================================================================

bool Wants_Key(int key, Tool tool_in_hand, bool at_start, bool on_building_tab)
{
	if (O.Dragging) return false;
	if (key == KN_F8) {
		return tool_in_hand == Tool::ORDERS && at_start && MapSession::Is_Open() && !MapObjects::Live_Selected().empty();
	}
	if (key == KN_R) {
		if (tool_in_hand == Tool::PLACE) return true;
		if (tool_in_hand == Tool::ORDERS && at_start && MapSession::Is_Open() && !MapObjects::Live_Selected().empty()) return true;
		return false;
	}
	if (key == KN_B) {
		return (on_building_tab || tool_in_hand == Tool::PLACE) && at_start && MapSession::Is_Open();
	}
	if (tool_in_hand == Tool::FEATURE && !O.RemoveActive) {
		if (key == KN_LBRACKET || key == KN_RBRACKET) {
			return O.ActiveKind == CardKind::TIBERIUM || O.ActiveKind == CardKind::CLEAR_TIBERIUM || O.ActiveKind == CardKind::VEINS;
		}
		if (key == KN_D) return O.ActiveKind == CardKind::TIBERIUM;
		if (O.ActiveKind == CardKind::START && key >= KN_1 && key <= KN_8) return true;
	}
	return false;
}


bool Queue_Key(int key, Tool tool_in_hand, bool at_start, bool on_building_tab)
{
	if (!Wants_Key(key, tool_in_hand, at_start, on_building_tab)) return false;
	O.PendingKey = key;
	return true;
}


bool Process_Key(Tool tool_in_hand, bool at_start, std::vector<int> const & seats, std::string & out_msg)
{
	int const key = std::exchange(O.PendingKey, 0);
	if (key == 0 || O.Dragging) return false;
	if (key == KN_F8) {
		if (tool_in_hand == Tool::ORDERS && at_start) {
			return Apply_Option(BarAction::OBJ_MORE, 0, seats, false, out_msg);
		}
		return false;
	}
	if (key == KN_R) {
		if (tool_in_hand == Tool::PLACE) return Step_Place_Facing(1);
		if (tool_in_hand == Tool::ORDERS && at_start) {
			return Apply_Option(BarAction::OBJ_FACING, 1, seats, false, out_msg);
		}
		return false;
	}
	if (key == KN_B) {
		return Toggle_Base_Plan_Mode();
	}
	if (key == KN_LBRACKET) return Step_Tib_Brush_Size(-1);
	if (key == KN_RBRACKET) return Step_Tib_Brush_Size(1);
	if (key == KN_D) return Step_Tib_Density(1);
	if (key >= KN_1 && key <= KN_8 && O.ActiveKind == CardKind::START) {
		return Set_Active_Start(key - KN_1);
	}
	return false;
}


// =============================================================================
// Hover preview & battlefield drawing
// =============================================================================

void Update_Hover(Point2D const & pointer, bool on_battlefield, bool can_edit,
	TechnoTypeClass const * held_type, HouseClass const * owner)
{
	O.HoverOverField = on_battlefield;
	O.HoverCanEdit = can_edit;

	if (!on_battlefield || !TacticalMap) {
		O.HoverCell = {-1, -1};
		Invalidate_Hover();
		return;
	}

	Cell cell = CELL_NONE;
	Coord coord;
	ObjectClass * object = nullptr;
	bool fog = false, shadow = false;
	if (!Map.Resolve_Point(Observer_Zoom_Screen_To_View(pointer) - TacticalRect.Top_Left(), cell, coord, object, fog, shadow)) {
		cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(pointer));
	}
	O.HoverCell = {cell.X, cell.Y};

	if (held_type != nullptr && owner != nullptr) {
		bool const base_plan = O.BasePlanMode && held_type->RTTI == RTTI_BUILDINGTYPE;
		O.HoverTechno = Check_Techno_Place(held_type, owner, cell, base_plan);
		O.HoverValid = true;
		return;
	}

	if (Tool_Active()) {
		Rebuild_Feature_Hover();
	} else {
		Invalidate_Hover();
	}
}


void Draw_Preview(Surface & surface, Point2D const & pointer, bool on_battlefield, bool can_edit,
	TechnoTypeClass const * held_type, HouseClass const * owner, int active_tab)
{
	// 1. Always show invisible light posts while time is held so they can be seen and clicked.
	Draw_Light_Post_Markers(surface);

	// 2. Show start-position plates 1..8 when on Starts kind or placing a start position.
	bool const show_starts = (active_tab == FEATURES_TAB && O.Kind == int(FeatureKind::STARTS))
		|| (O.ActiveKind == CardKind::START);
	if (show_starts) {
		Draw_Start_Plates(surface, pointer, O.ActiveKind == CardKind::START ? O.ActiveStartIdx : -1);
	}

	// 3. Show AI base-plan ghosts when toggled on while viewing Structures or Defences, or holding a building.
	if (O.BasePlanMode && (active_tab == STRUCTURES_TAB || active_tab == DEFENCES_TAB
		|| (held_type != nullptr && held_type->RTTI == RTTI_BUILDINGTYPE)) && owner != nullptr) {
		Draw_Base_Plan_Ghosts(surface, Map_House_Name(owner));
	}

	if (!on_battlefield || !O.HoverValid) return;

	// 4. Techno (building / upgrade / aircraft / unit / infantry) footprint & facing preview.
	if (held_type != nullptr && owner != nullptr) {
		bool const ok = O.HoverTechno.Valid;
		bool const base_plan = O.BasePlanMode && held_type->RTTI == RTTI_BUILDINGTYPE;
		float const r = ok ? (base_plan ? 0.36f : 0.44f) : 0.96f;
		float const g = ok ? (base_plan ? 0.88f : 0.92f) : 0.36f;
		float const b = ok ? (base_plan ? 0.98f : 0.58f) : 0.30f;
		for (MapLand::Place const & p : O.HoverTechno.Cells) {
			Draw_Field_Diamond(surface, Cell(p.X, p.Y), r, g, b, ok ? 0.22f : 0.28f, 0.88f, 1.0f);
		}
		if (ok && !base_plan && O.HoverTechno.HostKey.empty()) {
			Draw_Field_Arrow(surface, Cell(O.HoverCell.X, O.HoverCell.Y), Place_Facing(), 0.98f, 0.92f, 0.54f);
		}
		return;
	}

	// 5. Feature tool preview (trees, rocks, Tiberium/vein brush, wall drag-line, overlays, smudges, starts).
	if (Tool_Active() && can_edit) {
		bool const ok = O.HoverWhy.empty();
		float const r = ok ? 0.44f : 0.96f;
		float const g = ok ? 0.92f : 0.36f;
		float const b = ok ? 0.58f : 0.30f;
		for (MapLand::Place const & p : O.HoverCells) {
			Draw_Field_Diamond(surface, Cell(p.X, p.Y), r, g, b, ok ? 0.22f : 0.28f, 0.88f, 1.0f);
		}
		if (O.ActiveKind == CardKind::START && ok) {
			Draw_Field_Plate(surface, Cell(O.HoverCell.X, O.HoverCell.Y), O.ActiveStartIdx + 1, true, true);
		}
	}
}


std::string Advice(bool & out_warning, TechnoTypeClass const * held_type, HouseClass const * owner)
{
	out_warning = false;

	if (held_type != nullptr && owner != nullptr) {
		if (O.HoverOverField && O.HoverValid && !O.HoverTechno.Valid && !O.HoverTechno.Why.empty()) {
			out_warning = true;
			return O.HoverTechno.Why;
		}
		std::string const side = (owner == PlayerPtr) ? "you"
			: (Is_Passive_House(owner) || Session.Type == GAME_NORMAL ? owner->Class->Name() : (char const *)owner->IniName);
		if (O.BasePlanMode && held_type->RTTI == RTTI_BUILDINGTYPE) {
			return std::string(held_type->Full_Name()) + " base plan for " + side + ": click to add. Right-click to stop.";
		}
		return std::string(held_type->Full_Name()) + " for " + side + ": click to place. Right-click to stop.";
	}

	if (!Tool_Active()) return "";

	if (O.HoverOverField && O.HoverValid && !O.HoverWhy.empty()) {
		out_warning = true;
		return O.HoverWhy;
	}

	if (O.RemoveActive) {
		return "Remove: click a tree, overlay, smudge or start position to clear it. Right-click to stop.";
	}
	switch (O.ActiveKind) {
	case CardKind::TIBERIUM:
	case CardKind::CLEAR_TIBERIUM:
	case CardKind::VEINS:
		return O.Dragging
			? (O.ChoiceName + ": release to finish. Right-click or Escape to cancel.")
			: (O.ChoiceName + ": click or drag to paint. Right-click to stop.");
	case CardKind::WALL:
		return O.Dragging
			? (O.ChoiceName + ": release to lay wall line. Right-click or Escape to cancel.")
			: (O.ChoiceName + ": click or drag to lay a wall line. Right-click to stop.");
	case CardKind::START:
		return "Start " + std::to_string(O.ActiveStartIdx + 1) + ": click to place. Right-click to stop.";
	default:
		return O.ChoiceName + ": click to place. Right-click to stop.";
	}
}

}
}

#endif // LIVEPLAY_OBJECTS_RULES_ONLY
