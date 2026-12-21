#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

// Pure parser and selector for [LoadingScreens] layouts with zero simulation state.
namespace LoadScreen {

struct Coord2 {
	int X = 0;
	int Y = 0;

	bool operator==(Coord2 const &) const = default;
};

struct Entry {
	bool HasHouseIndex = false;
	int HouseIndex = -1;
	std::string HouseName;
	std::string ImageFile;
	int Width = 0;
	int Height = 0;
	bool HasSpPos = false;
	Coord2 SpPos;
	bool HasMpPos = false;
	Coord2 MpPos;
};

struct Selection {
	std::string ImageFile;
	Coord2 TextPos;
	bool FromCustomList = false;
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

inline bool Is_Safe_Image_Name(std::string_view name)
{
	if (name.empty() || name.size() > 240) {
		return false;
	}
	if (name.find('/') != std::string_view::npos ||
		name.find('\\') != std::string_view::npos ||
		name.find(':') != std::string_view::npos ||
		name.find("..") != std::string_view::npos) {
		return false;
	}
	return true;
}

inline bool Ends_With_Pcx(std::string_view name)
{
	return name.size() >= 4 && Ascii_Equal_Ignore_Case(name.substr(name.size() - 4), ".PCX");
}

inline bool Parse_Entry(char const * value, Entry & out)
{
	out = Entry{};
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

	if (fields.size() != 4 && fields.size() != 8) {
		return false;
	}

	if (fields[0].empty()) {
		return false;
	}
	int parsed_house = 0;
	if (Parse_Strict_Int(fields[0], parsed_house)) {
		if (parsed_house < 0) {
			return false;
		}
		out.HasHouseIndex = true;
		out.HouseIndex = parsed_house;
	} else {
		out.HouseName = fields[0];
	}

	if (!Is_Safe_Image_Name(fields[1])) {
		return false;
	}
	out.ImageFile = Ends_With_Pcx(fields[1]) ? fields[1] : (fields[1] + ".PCX");

	if (!Parse_Strict_Int(fields[2], out.Width) || !Parse_Strict_Int(fields[3], out.Height)) {
		return false;
	}
	if (out.Width <= 0 || out.Height <= 0) {
		return false;
	}

	if (fields.size() == 8) {
		int sp_x = 0;
		int sp_y = 0;
		int mp_x = 0;
		int mp_y = 0;
		if (!Parse_Strict_Int(fields[4], sp_x) ||
			!Parse_Strict_Int(fields[5], sp_y) ||
			!Parse_Strict_Int(fields[6], mp_x) ||
			!Parse_Strict_Int(fields[7], mp_y)) {
			return false;
		}
		if (sp_x > 0 && sp_y > 0) {
			out.HasSpPos = true;
			out.SpPos = Coord2{sp_x, sp_y};
		}
		if (mp_x > 0 && mp_y > 0) {
			out.HasMpPos = true;
			out.MpPos = Coord2{mp_x, mp_y};
		}
	}

	return true;
}

inline bool Entry_Matches_House(Entry const & entry, int house_index, char const * house_name)
{
	if (entry.HasHouseIndex) {
		return house_index >= 0 && entry.HouseIndex == house_index;
	}
	return house_name != nullptr && house_name[0] != '\0' && Ascii_Equal_Ignore_Case(entry.HouseName, house_name);
}

inline Coord2 Builtin_Text_Pos(
	int layout_w,
	int layout_h,
	int screen_w,
	int screen_h,
	int house_index,
	bool is_multiplayer)
{
	int const side_dx = -4;
	int const side_dy = (house_index == 1) ? 10 : 3;
	int const x_adjust = (screen_w - layout_w) / 2;
	int const y_adjust = (screen_h - layout_h) / 2;

	if (layout_w == 640 && layout_h == 480) {
		Coord2 base = is_multiplayer ? Coord2{570, 180} : Coord2{440, 189};
		return Coord2{base.X + x_adjust + side_dx, base.Y + y_adjust + side_dy};
	}
	if (layout_w == 800 && layout_h == 600) {
		Coord2 base = is_multiplayer ? Coord2{715, 230} : Coord2{550, 236};
		return Coord2{base.X + x_adjust + side_dx, base.Y + y_adjust + side_dy};
	}
	if (layout_w == 640 && layout_h == 400) {
		Coord2 base = is_multiplayer ? Coord2{570, 155} : Coord2{440, 158};
		return Coord2{base.X + x_adjust + side_dx, base.Y + y_adjust + side_dy};
	}

	int const rel_x = (layout_w * (is_multiplayer ? 715 : 550)) / 800;
	int const rel_y = (layout_h * (is_multiplayer ? 230 : 236)) / 600;
	int const max_x = std::max(0, screen_w - 1);
	int const max_y = std::max(0, screen_h - 1);
	return Coord2{
		std::clamp(rel_x + x_adjust + side_dx, 0, max_x),
		std::clamp(rel_y + y_adjust + side_dy, 0, max_y)
	};
}

inline Coord2 Resolve_Entry_Pos(
	Entry const & entry,
	int screen_w,
	int screen_h,
	int house_index,
	bool is_multiplayer)
{
	int const x_adjust = (screen_w - entry.Width) / 2;
	int const y_adjust = (screen_h - entry.Height) / 2;
	if (is_multiplayer && entry.HasMpPos) {
		return Coord2{entry.MpPos.X + x_adjust, entry.MpPos.Y + y_adjust};
	}
	if (!is_multiplayer && entry.HasSpPos) {
		return Coord2{entry.SpPos.X + x_adjust, entry.SpPos.Y + y_adjust};
	}
	return Builtin_Text_Pos(entry.Width, entry.Height, screen_w, screen_h, house_index, is_multiplayer);
}

inline std::string Format_Builtin_Name(int layout_tag, char letter)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "LOAD%d%c.PCX", layout_tag, letter);
	return std::string(buf);
}

template<class AvailableFn, class PickIndexFn>
inline Selection Select(
	std::vector<Entry> const & ui_entries,
	std::vector<Entry> const & map_entries,
	bool is_campaign,
	int house_index,
	char const * house_name,
	int screen_w,
	int screen_h,
	bool is_multiplayer,
	AvailableFn && is_available,
	PickIndexFn && pick_index)
{
	auto try_pool = [&](std::vector<Entry> const & pool, Selection & result) -> bool {
		std::int64_t best_area = -1;
		int best_w = -1;
		int best_h = -1;
		std::vector<Entry const *> tied;

		for (Entry const & entry : pool) {
			if (!Entry_Matches_House(entry, house_index, house_name)) {
				continue;
			}
			if (entry.Width > screen_w || entry.Height > screen_h) {
				continue;
			}
			if (!is_available(entry.ImageFile.c_str())) {
				continue;
			}
			std::int64_t const area = static_cast<std::int64_t>(entry.Width) * static_cast<std::int64_t>(entry.Height);
			if (area > best_area || (area == best_area && (entry.Width > best_w || (entry.Width == best_w && entry.Height > best_h)))) {
				best_area = area;
				best_w = entry.Width;
				best_h = entry.Height;
				tied.clear();
				tied.push_back(&entry);
			} else if (area == best_area && entry.Width == best_w && entry.Height == best_h) {
				tied.push_back(&entry);
			}
		}

		if (tied.empty()) {
			return false;
		}
		std::size_t const chosen_idx = (tied.size() == 1) ? 0u : (pick_index(tied.size()) % tied.size());
		Entry const & chosen = *tied[chosen_idx];
		result.ImageFile = chosen.ImageFile;
		result.TextPos = Resolve_Entry_Pos(chosen, screen_w, screen_h, house_index, is_multiplayer);
		result.FromCustomList = true;
		return true;
	};

	Selection out;
	if (is_campaign && !map_entries.empty() && try_pool(map_entries, out)) {
		return out;
	}
	if (!ui_entries.empty() && try_pool(ui_entries, out)) {
		return out;
	}

	int layout_w = 640;
	int layout_h = 400;
	int layout_tag = 400;
	if (screen_w == 640 && screen_h == 480) {
		layout_w = 640;
		layout_h = 480;
		layout_tag = 480;
	} else if (screen_w >= 800 && screen_h >= 600) {
		layout_w = 800;
		layout_h = 600;
		layout_tag = 600;
	}

	std::size_t const pair_pick = pick_index(2u) % 2u;
	int const fallback_house = (house_index == 1) ? 1 : 0;
	char const fallback_letter = static_cast<char>((fallback_house == 1 ? 'A' : 'C') + pair_pick);

	std::string name;
	if (house_index >= 2) {
		char const custom_letter = static_cast<char>('A' + ((house_index * 2 + static_cast<int>(pair_pick)) % 26));
		std::string const candidate = Format_Builtin_Name(layout_tag, custom_letter);
		if (is_available(candidate.c_str())) {
			name = candidate;
		}
	}
	if (name.empty()) {
		name = Format_Builtin_Name(layout_tag, fallback_letter);
	}

	out.ImageFile = name;
	out.TextPos = Builtin_Text_Pos(layout_w, layout_h, screen_w, screen_h, fallback_house, is_multiplayer);
	out.FromCustomList = false;
	return out;
}

}
