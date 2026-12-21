#pragma once

#include <cctype>
#include <climits>
#include <string>
#include <string_view>

namespace SidebarSideLogic {

inline std::string_view Trim_Ascii(std::string_view text)
{
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
		text.remove_prefix(1);
	}
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
		text.remove_suffix(1);
	}
	return(text);
}

inline bool Equals_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return(false);
		}
	}
	return(true);
}

template<typename LookupFn>
inline int Parse_Token(char const * raw, int side_count, LookupFn && lookup_name)
{
	if (raw == nullptr || side_count <= 0) {
		return(-1);
	}
	std::string_view const trimmed = Trim_Ascii(raw);
	if (trimmed.empty() || Equals_Ignore_Case(trimmed, "none") || Equals_Ignore_Case(trimmed, "<none>")) {
		return(-1);
	}

	std::string token(trimmed);
	int const named = lookup_name(token.c_str());
	if (named >= 0 && named < side_count) {
		return(named);
	}

	size_t idx = 0;
	if (trimmed[idx] == '+') {
		++idx;
	}
	if (idx >= trimmed.size()) {
		return(-1);
	}
	long long value = 0;
	for (; idx < trimmed.size(); ++idx) {
		unsigned char const ch = static_cast<unsigned char>(trimmed[idx]);
		if (ch < '0' || ch > '9') {
			return(-1);
		}
		value = value * 10 + (ch - '0');
		if (value > INT_MAX) {
			return(-1);
		}
	}
	if (value >= 0 && value < side_count) {
		return(static_cast<int>(value));
	}
	return(-1);
}

inline int Resolve_Effective_Side(int configured_sidebar_side, int country_side, int side_count)
{
	if (configured_sidebar_side >= 0 && configured_sidebar_side < side_count) {
		return(configured_sidebar_side);
	}
	if (country_side >= 0 && country_side < side_count) {
		return(country_side);
	}
	return(0);
}

inline int Fallback_On_Stage_Failure(int attempted_side, int country_side, int side_count)
{
	if (attempted_side != country_side && country_side >= 0 && country_side < side_count) {
		return(country_side);
	}
	return(-1);
}

}
