#pragma once

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

namespace CampaignLoadSide {

struct Resolution {
	int HouseIndex = 0;
	std::string HouseName;
};

inline std::string Trim_Ascii(char const * raw)
{
	if (raw == nullptr) {
		return {};
	}
	std::string_view s(raw);
	auto is_ws = [](unsigned char c) {
		return c == ' ' || c == '\t' || c == '\r' || c == '\n';
	};
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) {
		s.remove_prefix(1);
	}
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) {
		s.remove_suffix(1);
	}
	return std::string(s);
}

inline bool Try_Parse_NonNegative_Int(std::string const & text, int & out)
{
	if (text.empty()) {
		return false;
	}
	for (unsigned char c : text) {
		if (!std::isdigit(c)) {
			return false;
		}
	}
	char * end = nullptr;
	long const value = std::strtol(text.c_str(), &end, 10);
	if (end == text.c_str() || *end != '\0' || value < 0) {
		return false;
	}
	out = static_cast<int>(value);
	return true;
}

template <typename LookupHouseByNameFn, typename LookupHouseNameByIndexFn, typename LookupSideByNameFn>
inline Resolution Resolve(
	char const * campaign_side,
	char const * map_player,
	int cd_number,
	char const * scenario_name,
	LookupHouseByNameFn && lookup_house_by_name,
	LookupHouseNameByIndexFn && lookup_house_name_by_index,
	LookupSideByNameFn && lookup_side_by_name)
{
	std::string const explicit_side = Trim_Ascii(campaign_side);
	if (!explicit_side.empty()) {
		int const house_idx = lookup_house_by_name(explicit_side.c_str());
		if (house_idx >= 0) {
			std::string const name = lookup_house_name_by_index(house_idx);
			return { house_idx, name.empty() ? explicit_side : name };
		}
		int const side_idx = lookup_side_by_name(explicit_side.c_str());
		if (side_idx >= 0) {
			return { side_idx, explicit_side };
		}
		int numeric_idx = -1;
		if (Try_Parse_NonNegative_Int(explicit_side, numeric_idx)) {
			std::string const name = lookup_house_name_by_index(numeric_idx);
			return { numeric_idx, name.empty() ? std::string(numeric_idx == 1 ? "Nod" : "GDI") : name };
		}
		return { 0, explicit_side };
	}

	std::string const player = Trim_Ascii(map_player);
	if (!player.empty()) {
		int const from_map = lookup_house_by_name(player.c_str());
		if (from_map >= 0) {
			std::string const name = lookup_house_name_by_index(from_map);
			return { from_map, name.empty() ? player : name };
		}
	}

	int idx = (cd_number >= 0) ? cd_number : 0;
	if (idx > 1) {
		bool const is_gdi = (scenario_name != nullptr) && (std::strstr(scenario_name, "GDI") != nullptr);
		idx = is_gdi ? 0 : 1;
	}
	std::string name = lookup_house_name_by_index(idx);
	if (name.empty()) {
		name = (idx == 1) ? "Nod" : "GDI";
	}
	return { idx, name };
}

}
