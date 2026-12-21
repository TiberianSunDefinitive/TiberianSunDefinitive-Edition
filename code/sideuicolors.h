#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

// Pure per-side native UI color resolution with zero stale references across side transitions.
namespace SideUIColors {

struct Rgb {
	unsigned char R = 0;
	unsigned char G = 0;
	unsigned char B = 0;

	bool operator==(Rgb const &) const = default;
};

constexpr char const * DEFAULT_TOOLTIP_SCHEME = "Green";
constexpr Rgb DEFAULT_TOOLTIP_BORDER{0, 255, 0};
constexpr Rgb DEFAULT_TOOLTIP_BACKGROUND{5, 6, 7};
constexpr int NONZERO_BACKGROUND_FALLBACK_PIXEL = 0x0020;

struct ColorSet {
	std::string UIScheme;
	std::string ToolTipScheme = DEFAULT_TOOLTIP_SCHEME;
	Rgb ToolTipBorder = DEFAULT_TOOLTIP_BORDER;
	Rgb ToolTipBackground = DEFAULT_TOOLTIP_BACKGROUND;
	bool HasHoverHighlight = false;
	Rgb HoverHighlight{255, 255, 255};
};

struct SideOverride {
	std::string SideName;
	bool HasUIScheme = false;
	std::string UIScheme;
	bool HasToolTipScheme = false;
	std::string ToolTipScheme;
	bool HasToolTipBorder = false;
	Rgb ToolTipBorder;
	bool HasToolTipBackground = false;
	Rgb ToolTipBackground;
	bool HasHoverHighlight = false;
	Rgb HoverHighlight;
};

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

inline std::string Trim_Scheme_Name(char const * raw)
{
	if (raw == nullptr) {
		return std::string();
	}
	std::string_view const view(raw);
	std::size_t start = 0;
	while (start < view.size() && std::isspace(static_cast<unsigned char>(view[start]))) {
		++start;
	}
	std::size_t end = view.size();
	while (end > start && std::isspace(static_cast<unsigned char>(view[end - 1]))) {
		--end;
	}
	return std::string(view.substr(start, end - start));
}

inline bool Is_Reserved_UI_Section(char const * section_name)
{
	if (section_name == nullptr || section_name[0] == '\0') {
		return true;
	}
	return Ascii_Equal_Ignore_Case(section_name, "Ingame") ||
		Ascii_Equal_Ignore_Case(section_name, "Pips") ||
		Ascii_Equal_Ignore_Case(section_name, "LoadingScreens");
}

inline ColorSet Resolve(ColorSet const & base, std::vector<SideOverride> const & overrides, char const * side_name)
{
	ColorSet out = base;
	if (side_name == nullptr || side_name[0] == '\0') {
		return out;
	}
	for (SideOverride const & ov : overrides) {
		if (!Ascii_Equal_Ignore_Case(ov.SideName, side_name)) {
			continue;
		}
		if (ov.HasUIScheme && !ov.UIScheme.empty()) {
			out.UIScheme = ov.UIScheme;
		}
		if (ov.HasToolTipScheme && !ov.ToolTipScheme.empty()) {
			out.ToolTipScheme = ov.ToolTipScheme;
		}
		if (ov.HasToolTipBorder) {
			out.ToolTipBorder = ov.ToolTipBorder;
		}
		if (ov.HasToolTipBackground) {
			out.ToolTipBackground = ov.ToolTipBackground;
		}
		if (ov.HasHoverHighlight) {
			out.HasHoverHighlight = true;
			out.HoverHighlight = ov.HoverHighlight;
		}
		break;
	}
	return out;
}

template<class LookupFn>
inline void * Resolve_Scheme_With_Fallback(
	char const * active_name,
	char const * base_name,
	char const * default_name,
	LookupFn && lookup)
{
	if (active_name != nullptr && active_name[0] != '\0') {
		if (void * found = lookup(active_name)) {
			return found;
		}
	}
	if (base_name != nullptr && base_name[0] != '\0' &&
		(active_name == nullptr || !Ascii_Equal_Ignore_Case(active_name, base_name))) {
		if (void * found = lookup(base_name)) {
			return found;
		}
	}
	if (default_name != nullptr && default_name[0] != '\0') {
		if (void * found = lookup(default_name)) {
			return found;
		}
	}
	return nullptr;
}

inline int Safe_Tooltip_Background_Pixel(int converted_pixel)
{
	return converted_pixel != 0 ? converted_pixel : NONZERO_BACKGROUND_FALLBACK_PIXEL;
}

}
