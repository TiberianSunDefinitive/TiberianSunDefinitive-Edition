#pragma once

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ArmorRegistry {

inline constexpr int BUILTIN_COUNT = 5;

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

inline double Parse_Modifier_Token(char const * raw, double fallback)
{
	if (raw == nullptr) {
		return(fallback);
	}
	std::string_view text = Trim_Ascii(raw);
	if (text.empty()) {
		return(fallback);
	}
	bool is_percent = false;
	if (text.back() == '%') {
		is_percent = true;
		text.remove_suffix(1);
		text = Trim_Ascii(text);
		if (text.empty()) {
			return(fallback);
		}
	}
	std::string copy(text);
	char * end = nullptr;
	double value = std::strtod(copy.c_str(), &end);
	if (end == copy.c_str() || *end != '\0' || !std::isfinite(value)) {
		return(fallback);
	}
	if (is_percent) {
		value *= 0.01;
	}
	return(value);
}

inline bool Parse_Bool_Token(char const * raw, bool fallback)
{
	if (raw == nullptr) {
		return(fallback);
	}
	std::string_view const text = Trim_Ascii(raw);
	if (Equals_Ignore_Case(text, "yes") || Equals_Ignore_Case(text, "true") || text == "1" || Equals_Ignore_Case(text, "on")) {
		return(true);
	}
	if (Equals_Ignore_Case(text, "no") || Equals_Ignore_Case(text, "false") || text == "0" || Equals_Ignore_Case(text, "off")) {
		return(false);
	}
	return(fallback);
}

struct ArmorEntry {
	std::string Name;
	double DefaultModifier = 1.0;
	bool DefaultForceFire = true;
	bool DefaultRetaliate = true;
	bool DefaultPassiveAcquire = true;
	int BaseArmor = -1;
};

struct Registry {
	std::vector<ArmorEntry> Entries;

	Registry(void)
	{
		Reset();
	}

	void Reset(void)
	{
		Entries.clear();
		Entries.reserve(BUILTIN_COUNT);
		static char const * const Builtins[BUILTIN_COUNT] = {"none", "wood", "light", "heavy", "concrete"};
		for (int i = 0; i < BUILTIN_COUNT; ++i) {
			ArmorEntry entry;
			entry.Name = Builtins[i];
			Entries.push_back(entry);
		}
	}

	int Count(void) const
	{
		return(static_cast<int>(Entries.size()));
	}

	bool Has_Custom(void) const
	{
		return(Count() > BUILTIN_COUNT);
	}

	int Find(char const * name) const
	{
		if (name == nullptr) {
			return(-1);
		}
		std::string_view const trimmed = Trim_Ascii(name);
		if (trimmed.empty()) {
			return(-1);
		}
		for (size_t i = 0; i < Entries.size(); ++i) {
			if (Equals_Ignore_Case(Entries[i].Name, trimmed)) {
				return(static_cast<int>(i));
			}
		}
		return(-1);
	}

	int Register(std::string_view name)
	{
		std::string_view const trimmed = Trim_Ascii(name);
		if (trimmed.empty()) {
			return(-1);
		}
		for (size_t i = 0; i < Entries.size(); ++i) {
			if (Equals_Ignore_Case(Entries[i].Name, trimmed)) {
				return(static_cast<int>(i));
			}
		}
		ArmorEntry entry;
		entry.Name.assign(trimmed);
		Entries.push_back(entry);
		return(static_cast<int>(Entries.size() - 1));
	}

	char const * Name_Of(int armor) const
	{
		if (armor >= 0 && armor < Count()) {
			return(Entries[static_cast<size_t>(armor)].Name.c_str());
		}
		return("none");
	}

	bool Set_Base_Armor(int armor, int base_armor)
	{
		int const count = Count();
		if (armor < 0 || armor >= count || base_armor < -1 || base_armor >= count) {
			return(false);
		}
		if (base_armor == -1) {
			Entries[static_cast<size_t>(armor)].BaseArmor = -1;
			return(true);
		}
		int cursor = base_armor;
		for (int steps = 0; steps < count; ++steps) {
			if (cursor == armor) {
				return(false);
			}
			if (cursor < 0 || cursor >= count) {
				break;
			}
			cursor = Entries[static_cast<size_t>(cursor)].BaseArmor;
		}
		if (cursor != -1) {
			return(false);
		}
		Entries[static_cast<size_t>(armor)].BaseArmor = base_armor;
		return(true);
	}

	int Resolve_Fallback_Builtin(int armor) const
	{
		int const count = Count();
		int cursor = armor;
		for (int steps = 0; steps < count; ++steps) {
			if (cursor < 0 || cursor >= count) {
				return(0);
			}
			if (cursor < BUILTIN_COUNT) {
				return(cursor);
			}
			cursor = Entries[static_cast<size_t>(cursor)].BaseArmor;
		}
		return(0);
	}
};

struct WarheadArmorEntry {
	double Modifier = 1.0;
	bool ForceFire = true;
	bool Retaliate = true;
	bool PassiveAcquire = true;
	bool HasModifier = false;
	bool HasForceFire = false;
	bool HasRetaliate = false;
	bool HasPassiveAcquire = false;
};

struct WarheadArmorData {
	std::vector<WarheadArmorEntry> Entries;

	void Reset_Builtins(double const modifiers[BUILTIN_COUNT])
	{
		Entries.clear();
		Entries.resize(BUILTIN_COUNT);
		for (int i = 0; i < BUILTIN_COUNT; ++i) {
			Entries[static_cast<size_t>(i)].Modifier = modifiers[i];
		}
	}

	void Ensure_Size(int count)
	{
		if (count > 0 && static_cast<int>(Entries.size()) < count) {
			Entries.resize(static_cast<size_t>(count));
		}
	}

	bool Has_NonDefault_Permissions(void) const
	{
		for (WarheadArmorEntry const & entry : Entries) {
			if (!entry.ForceFire || !entry.Retaliate || !entry.PassiveAcquire) {
				return(true);
			}
		}
		return(false);
	}
};

inline void Resolve_Inheritance(Registry const & reg, WarheadArmorData & wh)
{
	int const count = reg.Count();
	wh.Ensure_Size(count);
	for (int i = 0; i < count; ++i) {
		size_t const idx = static_cast<size_t>(i);
		if (!wh.Entries[idx].HasModifier) {
			bool found = false;
			int cursor = reg.Entries[idx].BaseArmor;
			for (int steps = 0; steps < count && cursor >= 0 && cursor < count; ++steps) {
				if (wh.Entries[static_cast<size_t>(cursor)].HasModifier) {
					wh.Entries[idx].Modifier = wh.Entries[static_cast<size_t>(cursor)].Modifier;
					found = true;
					break;
				}
				cursor = reg.Entries[static_cast<size_t>(cursor)].BaseArmor;
			}
			if (!found) {
				wh.Entries[idx].Modifier = reg.Entries[idx].DefaultModifier;
			}
		}
		if (!wh.Entries[idx].HasForceFire) {
			bool found = false;
			int cursor = reg.Entries[idx].BaseArmor;
			for (int steps = 0; steps < count && cursor >= 0 && cursor < count; ++steps) {
				if (wh.Entries[static_cast<size_t>(cursor)].HasForceFire) {
					wh.Entries[idx].ForceFire = wh.Entries[static_cast<size_t>(cursor)].ForceFire;
					found = true;
					break;
				}
				cursor = reg.Entries[static_cast<size_t>(cursor)].BaseArmor;
			}
			if (!found) {
				wh.Entries[idx].ForceFire = reg.Entries[idx].DefaultForceFire;
			}
		}
		if (!wh.Entries[idx].HasRetaliate) {
			bool found = false;
			int cursor = reg.Entries[idx].BaseArmor;
			for (int steps = 0; steps < count && cursor >= 0 && cursor < count; ++steps) {
				if (wh.Entries[static_cast<size_t>(cursor)].HasRetaliate) {
					wh.Entries[idx].Retaliate = wh.Entries[static_cast<size_t>(cursor)].Retaliate;
					found = true;
					break;
				}
				cursor = reg.Entries[static_cast<size_t>(cursor)].BaseArmor;
			}
			if (!found) {
				wh.Entries[idx].Retaliate = reg.Entries[idx].DefaultRetaliate;
			}
		}
		if (!wh.Entries[idx].HasPassiveAcquire) {
			bool found = false;
			int cursor = reg.Entries[idx].BaseArmor;
			for (int steps = 0; steps < count && cursor >= 0 && cursor < count; ++steps) {
				if (wh.Entries[static_cast<size_t>(cursor)].HasPassiveAcquire) {
					wh.Entries[idx].PassiveAcquire = wh.Entries[static_cast<size_t>(cursor)].PassiveAcquire;
					found = true;
					break;
				}
				cursor = reg.Entries[static_cast<size_t>(cursor)].BaseArmor;
			}
			if (!found) {
				wh.Entries[idx].PassiveAcquire = reg.Entries[idx].DefaultPassiveAcquire;
			}
		}
	}
}

inline double Modifier_For(WarheadArmorData const & wh, double const builtin[BUILTIN_COUNT], int armor)
{
	if (armor >= 0 && armor < BUILTIN_COUNT) {
		return(builtin[armor]);
	}
	if (armor >= BUILTIN_COUNT && armor < static_cast<int>(wh.Entries.size())) {
		return(wh.Entries[static_cast<size_t>(armor)].Modifier);
	}
	return(1.0);
}

inline bool Allows_Force_Fire(WarheadArmorData const & wh, int armor)
{
	if (armor >= 0 && armor < static_cast<int>(wh.Entries.size())) {
		return(wh.Entries[static_cast<size_t>(armor)].ForceFire);
	}
	return(true);
}

inline bool Allows_Retaliate(WarheadArmorData const & wh, int armor)
{
	if (armor >= 0 && armor < static_cast<int>(wh.Entries.size())) {
		return(wh.Entries[static_cast<size_t>(armor)].Retaliate);
	}
	return(true);
}

inline bool Allows_Passive_Acquire(WarheadArmorData const & wh, int armor)
{
	if (armor >= 0 && armor < static_cast<int>(wh.Entries.size())) {
		return(wh.Entries[static_cast<size_t>(armor)].PassiveAcquire);
	}
	return(true);
}

inline bool Effective_Organic(std::optional<bool> explicit_organic, double steel_modifier)
{
	return(explicit_organic.has_value() ? *explicit_organic : (steel_modifier == 0.0));
}

}
