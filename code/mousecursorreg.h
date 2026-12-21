#pragma once

#include "mouse.hh"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// Pure registry and frame/hotspot resolver for MOUSE.INI ([MouseTypes]).
namespace MouseCursorReg {

enum class HotspotMode {
	Min,
	Center,
	Max,
	Pixel
};

struct HotspotSpec {
	HotspotMode Mode = HotspotMode::Min;
	int PixelOffset = 0;

	bool operator==(HotspotSpec const &) const = default;
};

struct CursorDef {
	std::string Name;
	int StartFrame = 0;
	int FrameCount = 1;
	int FrameRate = 0;
	int SmallFrame = -1;
	int SmallFrameCount = 0;
	int SmallFrameRate = 0;
	HotspotSpec HotspotX;
	HotspotSpec HotspotY;
	bool Customized = false;
};

struct Point {
	int X = 0;
	int Y = 0;

	bool operator==(Point const &) const = default;
};

inline std::string Trim_Ascii(std::string_view text)
{
	std::size_t start = 0;
	while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
		++start;
	}
	std::size_t end = text.size();
	while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
		--end;
	}
	return std::string(text.substr(start, end - start));
}

inline bool Ascii_Equal_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'a' && ca <= 'z') {
			ca = static_cast<unsigned char>(ca - ('a' - 'A'));
		}
		if (cb >= 'a' && cb <= 'z') {
			cb = static_cast<unsigned char>(cb - ('a' - 'A'));
		}
		if (ca != cb) {
			return false;
		}
	}
	return true;
}

inline bool Parse_Strict_Int(std::string_view raw, int & out)
{
	std::string const trimmed = Trim_Ascii(raw);
	if (trimmed.empty()) {
		return false;
	}
	std::size_t idx = 0;
	bool negative = false;
	if (trimmed[0] == '-' || trimmed[0] == '+') {
		negative = (trimmed[0] == '-');
		idx = 1;
	}
	if (idx >= trimmed.size()) {
		return false;
	}
	long long value = 0;
	for (; idx < trimmed.size(); ++idx) {
		unsigned char const ch = static_cast<unsigned char>(trimmed[idx]);
		if (ch < '0' || ch > '9') {
			return false;
		}
		value = value * 10 + (ch - '0');
		if (value > static_cast<long long>(std::numeric_limits<int>::max()) + (negative ? 1LL : 0LL)) {
			return false;
		}
	}
	value = negative ? -value : value;
	if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
		return false;
	}
	out = static_cast<int>(value);
	return true;
}

inline bool Has_Small_Variant(CursorDef const & def)
{
	return def.SmallFrame >= 0 && def.SmallFrameCount > 0;
}

inline bool Parse_Hotspot_X(std::string_view token, HotspotSpec & out)
{
	std::string const t = Trim_Ascii(token);
	if (Ascii_Equal_Ignore_Case(t, "left") || Ascii_Equal_Ignore_Case(t, "min")) {
		out = HotspotSpec{HotspotMode::Min, 0};
		return true;
	}
	if (Ascii_Equal_Ignore_Case(t, "center") || Ascii_Equal_Ignore_Case(t, "middle")) {
		out = HotspotSpec{HotspotMode::Center, 0};
		return true;
	}
	if (Ascii_Equal_Ignore_Case(t, "right") || Ascii_Equal_Ignore_Case(t, "max")) {
		out = HotspotSpec{HotspotMode::Max, 0};
		return true;
	}
	int px = 0;
	if (Parse_Strict_Int(t, px)) {
		out = HotspotSpec{HotspotMode::Pixel, px};
		return true;
	}
	return false;
}

inline bool Parse_Hotspot_Y(std::string_view token, HotspotSpec & out)
{
	std::string const t = Trim_Ascii(token);
	if (Ascii_Equal_Ignore_Case(t, "top") || Ascii_Equal_Ignore_Case(t, "min")) {
		out = HotspotSpec{HotspotMode::Min, 0};
		return true;
	}
	if (Ascii_Equal_Ignore_Case(t, "middle") || Ascii_Equal_Ignore_Case(t, "center")) {
		out = HotspotSpec{HotspotMode::Center, 0};
		return true;
	}
	if (Ascii_Equal_Ignore_Case(t, "bottom") || Ascii_Equal_Ignore_Case(t, "max")) {
		out = HotspotSpec{HotspotMode::Max, 0};
		return true;
	}
	int px = 0;
	if (Parse_Strict_Int(t, px)) {
		out = HotspotSpec{HotspotMode::Pixel, px};
		return true;
	}
	return false;
}

inline bool Parse_Cursor_Line(char const * value, CursorDef & out)
{
	if (value == nullptr || value[0] == '\0') {
		return false;
	}
	std::vector<std::string> fields;
	std::string_view const view(value);
	std::size_t start = 0;
	while (true) {
		std::size_t const comma = view.find(',', start);
		if (comma == std::string_view::npos) {
			fields.push_back(Trim_Ascii(view.substr(start)));
			break;
		}
		fields.push_back(Trim_Ascii(view.substr(start, comma - start)));
		start = comma + 1;
	}
	if (fields.size() != 8) {
		return false;
	}

	CursorDef parsed;
	if (!Parse_Strict_Int(fields[0], parsed.StartFrame) ||
		!Parse_Strict_Int(fields[1], parsed.FrameCount) ||
		!Parse_Strict_Int(fields[2], parsed.FrameRate) ||
		!Parse_Strict_Int(fields[3], parsed.SmallFrame) ||
		!Parse_Strict_Int(fields[4], parsed.SmallFrameCount) ||
		!Parse_Strict_Int(fields[5], parsed.SmallFrameRate) ||
		!Parse_Hotspot_X(fields[6], parsed.HotspotX) ||
		!Parse_Hotspot_Y(fields[7], parsed.HotspotY)) {
		return false;
	}
	if (parsed.StartFrame < 0 || parsed.FrameCount < 1 || parsed.FrameRate < 0 ||
		parsed.SmallFrame < -1 || parsed.SmallFrameCount < 0 || parsed.SmallFrameRate < 0) {
		return false;
	}

	parsed.Name = out.Name;
	parsed.Customized = true;
	out = std::move(parsed);
	return true;
}

inline int Active_Frame_Count(CursorDef const & def, bool is_small, int shape_frame_count)
{
	if (shape_frame_count <= 0) {
		return 0;
	}
	if (is_small && Has_Small_Variant(def) && def.SmallFrame < shape_frame_count) {
		return std::max(1, std::min(def.SmallFrameCount, shape_frame_count - def.SmallFrame));
	}
	if (def.StartFrame < 0 || def.StartFrame >= shape_frame_count) {
		return 1;
	}
	return std::max(1, std::min(def.FrameCount, shape_frame_count - def.StartFrame));
}

inline int Active_Frame_Rate(CursorDef const & def, bool is_small)
{
	return (is_small && Has_Small_Variant(def)) ? def.SmallFrameRate : def.FrameRate;
}

inline int Resolve_Frame(CursorDef const & def, bool want_small, int anim_step, int shape_frame_count)
{
	if (shape_frame_count <= 0) {
		return -1;
	}
	if (want_small && Has_Small_Variant(def) && def.SmallFrame < shape_frame_count) {
		int const usable = std::max(1, std::min(def.SmallFrameCount, shape_frame_count - def.SmallFrame));
		int const step = (anim_step >= 0) ? (anim_step % usable) : 0;
		return def.SmallFrame + step;
	}
	if (def.StartFrame < 0 || def.StartFrame >= shape_frame_count) {
		return 0;
	}
	int const usable = std::max(1, std::min(def.FrameCount, shape_frame_count - def.StartFrame));
	int const step = (anim_step >= 0) ? (anim_step % usable) : 0;
	return def.StartFrame + step;
}

inline int Resolve_Axis(HotspotSpec spec, int size)
{
	switch (spec.Mode) {
		case HotspotMode::Min:
			return 0;
		case HotspotMode::Center:
			return size / 2;
		case HotspotMode::Max:
			return size;
		case HotspotMode::Pixel:
			return std::clamp(spec.PixelOffset, -size, size);
	}
	return 0;
}

inline Point Resolve_Hotspot(CursorDef const & def, int width, int height)
{
	if (width <= 0 || height <= 0) {
		return Point{0, 0};
	}
	return Point{Resolve_Axis(def.HotspotX, width), Resolve_Axis(def.HotspotY, height)};
}

inline std::vector<CursorDef> Stock_Defaults(void)
{
	constexpr HotspotSpec MIN{HotspotMode::Min, 0};
	constexpr HotspotSpec CTR{HotspotMode::Center, 0};
	constexpr HotspotSpec MAX{HotspotMode::Max, 0};
	auto make = [](char const * name, int sf, int fc, int fr, int smf, HotspotSpec hx, HotspotSpec hy) {
		return CursorDef{
			name,
			sf, fc, fr,
			smf, (smf >= 0 ? fc : 0), (smf >= 0 ? fr : 0),
			hx, hy,
			false
		};
	};
	return std::vector<CursorDef>{
		make("Normal",         0,  1,  0,  1, MIN, MIN),
		make("ScrollN",        2,  1,  0, -1, CTR, MIN),
		make("ScrollNE",       3,  1,  0, -1, MAX, MIN),
		make("ScrollE",        4,  1,  0, -1, MAX, CTR),
		make("ScrollSE",       5,  1,  0, -1, MAX, MAX),
		make("ScrollS",        6,  1,  0, -1, CTR, MAX),
		make("ScrollSW",       7,  1,  0, -1, MIN, MAX),
		make("ScrollW",        8,  1,  0, -1, MIN, CTR),
		make("ScrollNW",       9,  1,  0, -1, MIN, MIN),
		make("NoScrollN",     10,  1,  0, -1, CTR, MIN),
		make("NoScrollNE",    11,  1,  0, -1, MAX, MIN),
		make("NoScrollE",     12,  1,  0, -1, MAX, CTR),
		make("NoScrollSE",    13,  1,  0, -1, MAX, MAX),
		make("NoScrollS",     14,  1,  0, -1, CTR, MAX),
		make("NoScrollSW",    15,  1,  0, -1, MIN, MAX),
		make("NoScrollW",     16,  1,  0, -1, MIN, CTR),
		make("NoScrollNW",    17,  1,  0, -1, MIN, MIN),
		make("CanSelect",     18, 13,  4, -1, CTR, CTR),
		make("CanMove",       31, 10,  4, 42, CTR, CTR),
		make("NoMove",        41,  1,  0, 52, CTR, CTR),
		make("StayAttack",    53,  5,  4, 63, CTR, CTR),
		make("CanAttack",     58,  5,  4, 63, CTR, CTR),
		make("AreaGuard",     68,  5,  4, 73, CTR, CTR),
		make("Tote",          78, 10,  4, -1, CTR, CTR),
		make("NoTote",        88,  1,  0, -1, CTR, CTR),
		make("Enter",         89, 10,  4,100, CTR, CTR),
		make("NoEnter",       99,  1,  0, 63, CTR, CTR),
		make("Deploy",       110,  9,  4, -1, CTR, CTR),
		make("NoDeploy",     119,  1,  0, -1, CTR, CTR),
		make("Undeploy",     120,  9,  4, -1, CTR, CTR),
		make("Sell",         129, 10,  4, -1, CTR, CTR),
		make("SellUnit",     139, 10,  4, -1, CTR, CTR),
		make("NoSell",       149,  1,  0, -1, CTR, CTR),
		make("GRepair",      150, 20,  4, -1, CTR, CTR),
		make("Repair",       170, 20,  4, -1, CTR, CTR),
		make("NoRepair",     190,  1,  0, -1, CTR, CTR),
		make("Waypoint",     191, 10,  4, -1, CTR, CTR),
		make("PlaceWaypoint",201, 10,  4, -1, CTR, CTR),
		make("NoPlaceWaypoint",211,1,  0, -1, CTR, CTR),
		make("SelectWaypoint",212, 7,  4, -1, CTR, CTR),
		make("EnterWaypointMode",219,10,4,-1, CTR, CTR),
		make("FollowWaypoint",229,10,  4, -1, CTR, CTR),
		make("ToteWaypoint", 239, 10,  4, -1, CTR, CTR),
		make("RepairWaypoint",249,10,  4, -1, CTR, CTR),
		make("AttackWaypoint",259,10,  4, -1, CTR, CTR),
		make("EnterWaypoint",269, 10,  4, -1, CTR, CTR),
		make("LoopWaypointPath",356,1, 0, -1, CTR, CTR),
		make("AirStrike",    279, 20,  4, -1, CTR, CTR),
		make("ChemBomb",     299, 10,  4, -1, CTR, CTR),
		make("Demolitions",  309, 10,  4, -1, CTR, CTR),
		make("NuclearBomb",  319, 10,  4, -1, CTR, CTR),
		make("TogglePower",  329, 16,  2, -1, CTR, CTR),
		make("NoTogglePower",345,  1,  0, -1, CTR, CTR),
		make("Heal",         346, 10,  4, 42, CTR, CTR),
		make("EMPulse",      357, 20,  3, -1, CTR, CTR),
		make("EMPulseRange", 377,  1,  0, -1, CTR, CTR),
		make("ScrollCoast",  378,  1,  0, -1, CTR, CTR),
		make("ScrollCoastN", 379,  1,  0, -1, CTR, CTR),
		make("ScrollCoastNE",380,  1,  0, -1, CTR, CTR),
		make("ScrollCoastE", 381,  1,  0, -1, CTR, CTR),
		make("ScrollCoastSE",382,  1,  0, -1, CTR, CTR),
		make("ScrollCoastS", 383,  1,  0, -1, CTR, CTR),
		make("ScrollCoastSW",384,  1,  0, -1, CTR, CTR),
		make("ScrollCoastW", 385,  1,  0, -1, CTR, CTR),
		make("ScrollCoastNW",386,  1,  0, -1, CTR, CTR),
		make("PatrolWaypoint",387,10,  4, -1, CTR, CTR)
	};
}

class Registry {
	public:
		Registry(void) : Cursors(Stock_Defaults()) {}

		void Reset_To_Defaults(void)
		{
			Cursors = Stock_Defaults();
		}

		bool Apply_Entry(char const * name, char const * value)
		{
			std::string const trimmed = (name != nullptr) ? Trim_Ascii(name) : std::string();
			if (trimmed.empty()) {
				return false;
			}
			CursorDef parsed;
			parsed.Name = trimmed;
			if (!Parse_Cursor_Line(value, parsed)) {
				return false;
			}
			int const existing = Find_By_Name(trimmed.c_str());
			if (existing >= 0) {
				parsed.Name = Cursors[static_cast<std::size_t>(existing)].Name;
				Cursors[static_cast<std::size_t>(existing)] = std::move(parsed);
				return true;
			}
			Cursors.push_back(std::move(parsed));
			return true;
		}

		int Find_By_Name(char const * name) const
		{
			if (name == nullptr || name[0] == '\0') {
				return -1;
			}
			for (std::size_t i = 0; i < Cursors.size(); ++i) {
				if (Ascii_Equal_Ignore_Case(Cursors[i].Name, name)) {
					return static_cast<int>(i);
				}
			}
			return -1;
		}

		int Count(void) const
		{
			return static_cast<int>(Cursors.size());
		}

		bool Is_Valid_Id(int id) const
		{
			return id >= 0 && static_cast<std::size_t>(id) < Cursors.size();
		}

		CursorDef const & Get(int id) const
		{
			if (Is_Valid_Id(id)) {
				return Cursors[static_cast<std::size_t>(id)];
			}
			return Cursors[0];
		}

		std::vector<CursorDef> Cursors;
};

}
