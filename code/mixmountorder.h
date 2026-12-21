#pragma once

#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MixMountOrder {

struct ArchiveSpec {
	std::string Name;
	bool LooseOnly = false;
	bool Cache = false;
};

inline bool Equals_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) {
			return false;
		}
	}
	return true;
}

inline bool Already_Mounted(std::span<std::string const> mounted, char const * candidate)
{
	if (candidate == nullptr || candidate[0] == '\0') {
		return false;
	}
	std::string_view const view(candidate);
	for (std::string const & existing : mounted) {
		if (Equals_Ignore_Case(existing, view)) {
			return true;
		}
	}
	return false;
}

template <typename AvailableFn>
inline std::vector<ArchiveSpec> Expand_Archive_Order(AvailableFn && available_fn)
{
	struct Family {
		char const * Format;
		bool LooseOnly;
		bool Cache;
	};
	constexpr Family families[] = {
		{ "EXPAND%02d.MIX", true, false },
		{ "ECACHE%02d.MIX", false, true },
		{ "ELOCAL%02d.MIX", false, false },
	};

	std::vector<ArchiveSpec> specs;
	std::vector<std::string> seen;
	char name[64];
	for (Family const & family : families) {
		for (int index = 99; index >= 0; --index) {
			std::snprintf(name, sizeof(name), family.Format, index);
			if (Already_Mounted(seen, name)) {
				continue;
			}
			if (available_fn(name, family.LooseOnly)) {
				specs.push_back({ name, family.LooseOnly, family.Cache });
				seen.emplace_back(name);
			}
		}
	}
	return specs;
}

template <typename AvailableFn>
inline std::vector<ArchiveSpec> Expand_Family_Order(char const * format, bool loose_only, bool cache, AvailableFn && available_fn)
{
	std::vector<ArchiveSpec> specs;
	std::vector<std::string> seen;
	char name[64];
	for (int index = 99; index >= 0; --index) {
		std::snprintf(name, sizeof(name), format, index);
		if (Already_Mounted(seen, name)) {
			continue;
		}
		if (available_fn(name, loose_only)) {
			specs.push_back({ name, loose_only, cache });
			seen.emplace_back(name);
		}
	}
	return specs;
}

inline std::vector<std::string> Optional_Secondary_Archives(void)
{
	return { "GENERIC.MIX", "ISOGEN.MIX" };
}

}
