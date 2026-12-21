#pragma once

#include <cctype>
#include <charconv>
#include <string>
#include <string_view>
#include <unordered_map>

namespace LangOverride {

inline bool Equals_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) {
			return(false);
		}
	}
	return(true);
}

inline std::string_view Trim_Ascii(std::string_view s)
{
	auto is_ws = [](unsigned char c) {
		return(c == ' ' || c == '\t' || c == '\r' || c == '\n');
	};
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) {
		s.remove_prefix(1);
	}
	while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) {
		s.remove_suffix(1);
	}
	return(s);
}

inline std::string To_Upper_Ascii(std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	for (char ch : s) {
		unsigned char c = static_cast<unsigned char>(ch);
		if (c >= 'a' && c <= 'z') {
			c = static_cast<unsigned char>(c - ('a' - 'A'));
		}
		out.push_back(static_cast<char>(c));
	}
	return(out);
}

struct StringTable {
	std::unordered_map<int, std::string> ById;
	std::unordered_map<std::string, std::string> BySectionKey;

	void Clear(void)
	{
		ById.clear();
		BySectionKey.clear();
	}

	bool Empty(void) const
	{
		return(ById.empty() && BySectionKey.empty());
	}

	int Id_Count(void) const
	{
		return(static_cast<int>(ById.size()));
	}

	int Ini_Count(void) const
	{
		return(static_cast<int>(BySectionKey.size()));
	}

	static std::string Decode_Text(std::string_view raw)
	{
		std::string out;
		out.reserve(raw.size());
		for (std::size_t i = 0; i < raw.size(); ++i) {
			if (raw[i] == '@' && i + 1 < raw.size() && raw[i + 1] == '@') {
				out.push_back('\n');
				++i;
			} else {
				out.push_back(raw[i]);
			}
		}
		return(out);
	}

	static std::string Make_Section_Key(std::string_view section, std::string_view key)
	{
		std::string out;
		out.reserve(section.size() + 1 + key.size());
		out += To_Upper_Ascii(section);
		out.push_back('\x1F');
		out += To_Upper_Ascii(key);
		return(out);
	}

	void Parse_Ini_Text(std::string_view text)
	{
		if (text.size() >= 3
			&& static_cast<unsigned char>(text[0]) == 0xEF
			&& static_cast<unsigned char>(text[1]) == 0xBB
			&& static_cast<unsigned char>(text[2]) == 0xBF) {
			text.remove_prefix(3);
		}

		std::string section;
		std::size_t pos = 0;
		while (pos <= text.size()) {
			std::size_t nl = text.find('\n', pos);
			std::string_view line = (nl == std::string_view::npos)
				? text.substr(pos)
				: text.substr(pos, nl - pos);
			if (!line.empty() && line.back() == '\r') {
				line.remove_suffix(1);
			}

			std::string_view const trimmed = Trim_Ascii(line);
			if (!trimmed.empty() && trimmed.front() != ';' && trimmed.front() != '#') {
				if (trimmed.front() == '[' && trimmed.back() == ']' && trimmed.size() >= 2) {
					section = std::string(Trim_Ascii(trimmed.substr(1, trimmed.size() - 2)));
				} else {
					std::size_t const eq = line.find('=');
					if (eq != std::string_view::npos) {
						std::string_view const key = Trim_Ascii(line.substr(0, eq));
						std::string_view const val_raw = line.substr(eq + 1);
						if (!key.empty()) {
							std::string decoded = Decode_Text(val_raw);
							if (Equals_Ignore_Case(section, "GLOBAL") || Equals_Ignore_Case(section, "STRINGS")) {
								int id = 0;
								char const * begin = key.data();
								char const * end = begin + key.size();
								std::from_chars_result const parsed = std::from_chars(begin, end, id);
								if (parsed.ec == std::errc{} && parsed.ptr == end && id > 0) {
									ById[id] = decoded;
								}
							}
							if (!section.empty()) {
								BySectionKey[Make_Section_Key(section, key)] = std::move(decoded);
							}
						}
					}
				}
			}

			if (nl == std::string_view::npos) {
				break;
			}
			pos = nl + 1;
		}
	}

	char const * Lookup_Id(int id) const
	{
		auto it = ById.find(id);
		return(it != ById.end() ? it->second.c_str() : nullptr);
	}

	char const * Lookup_Ini(char const * section, char const * key) const
	{
		if (section == nullptr || key == nullptr || section[0] == '\0' || key[0] == '\0') {
			return(nullptr);
		}
		auto it = BySectionKey.find(Make_Section_Key(section, key));
		return(it != BySectionKey.end() ? it->second.c_str() : nullptr);
	}
};

}
