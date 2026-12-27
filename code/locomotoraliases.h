#pragma once

#include <string>
#include <string_view>

namespace LocomotorAliases {

enum class LocomotorKind {
	None,
	Drive,
	Wheeled,
	Hover,
	Tunnel,
	Walk,
	Ballistic,
	Flyer,
	Teleport,
	Mech,
	Jumpjet,
	Levitate,
	Leap,
	Knockback,
	Ship,
	Rocket,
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

inline std::string_view Trim_Ascii(std::string_view s)
{
	auto is_ws = [](unsigned char c) {
		return c == ' ' || c == '\t' || c == '\r' || c == '\n';
	};
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) {
		s.remove_prefix(1);
	}
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) {
		s.remove_suffix(1);
	}
	return s;
}

inline LocomotorKind Resolve_Alias(char const * raw)
{
	if (raw == nullptr) {
		return LocomotorKind::None;
	}
	std::string_view const name = Trim_Ascii(raw);
	if (name.empty()) {
		return LocomotorKind::None;
	}
	if (Equals_Ignore_Case(name, "Drive")) return LocomotorKind::Drive;
	if (Equals_Ignore_Case(name, "Wheeled")) return LocomotorKind::Wheeled;
	if (Equals_Ignore_Case(name, "Hover")) return LocomotorKind::Hover;
	if (Equals_Ignore_Case(name, "Tunnel")) return LocomotorKind::Tunnel;
	if (Equals_Ignore_Case(name, "Walk")) return LocomotorKind::Walk;
	if (Equals_Ignore_Case(name, "DropPod") || Equals_Ignore_Case(name, "Ballistic")) return LocomotorKind::Ballistic;
	if (Equals_Ignore_Case(name, "Fly") || Equals_Ignore_Case(name, "Flyer")) return LocomotorKind::Flyer;
	if (Equals_Ignore_Case(name, "Teleport")) return LocomotorKind::Teleport;
	if (Equals_Ignore_Case(name, "Mech")) return LocomotorKind::Mech;
	if (Equals_Ignore_Case(name, "Jumpjet")) return LocomotorKind::Jumpjet;
	if (Equals_Ignore_Case(name, "Levitate")) return LocomotorKind::Levitate;
	if (Equals_Ignore_Case(name, "Leap")) return LocomotorKind::Leap;
	if (Equals_Ignore_Case(name, "Knockback")) return LocomotorKind::Knockback;
	if (Equals_Ignore_Case(name, "Ship")) return LocomotorKind::Ship;
	if (Equals_Ignore_Case(name, "Rocket")) return LocomotorKind::Rocket;
	return LocomotorKind::None;
}

}
