#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace SaveDirConfig {

inline constexpr char const * DEFAULT_FOLDER = "Saved Games";

inline bool Is_Reserved_Device_Segment(std::string_view segment)
{
	std::size_t const dot = segment.find('.');
	std::string_view const stem = (dot == std::string_view::npos) ? segment : segment.substr(0, dot);
	auto eq = [stem](char const * name) {
		std::string_view const target(name);
		if (stem.size() != target.size()) {
			return false;
		}
		for (std::size_t i = 0; i < stem.size(); ++i) {
			unsigned char a = static_cast<unsigned char>(stem[i]);
			unsigned char b = static_cast<unsigned char>(target[i]);
			if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a + ('a' - 'A'));
			if (b >= 'A' && b <= 'Z') b = static_cast<unsigned char>(b + ('a' - 'A'));
			if (a != b) {
				return false;
			}
		}
		return true;
	};
	if (eq("con") || eq("prn") || eq("aux") || eq("nul")) {
		return true;
	}
	if (stem.size() == 4) {
		char const d = stem[3];
		if (d >= '1' && d <= '9') {
			std::string_view const p = stem.substr(0, 3);
			auto eq3 = [p](char const * name) {
				for (int i = 0; i < 3; ++i) {
					unsigned char a = static_cast<unsigned char>(p[i]);
					unsigned char b = static_cast<unsigned char>(name[i]);
					if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a + ('a' - 'A'));
					if (a != b) return false;
				}
				return true;
			};
			if (eq3("com") || eq3("lpt")) {
				return true;
			}
		}
	}
	return false;
}

inline std::string Sanitize_Relative_Folder(char const * raw)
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
	if (s.empty()) {
		return {};
	}
	if (s.front() == '\\' || s.front() == '/') {
		return {};
	}

	std::string normalized;
	normalized.reserve(s.size());
	for (char ch : s) {
		unsigned char const u = static_cast<unsigned char>(ch);
		if (u < 0x20u || u == 0x7Fu) {
			return {};
		}
		if (ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '|' || ch == '?' || ch == '*') {
			return {};
		}
		normalized.push_back(ch == '/' ? '\\' : ch);
	}

	std::vector<std::string> segments;
	std::size_t pos = 0;
	while (pos < normalized.size()) {
		while (pos < normalized.size() && normalized[pos] == '\\') {
			++pos;
		}
		if (pos >= normalized.size()) {
			break;
		}
		std::size_t end = normalized.find('\\', pos);
		if (end == std::string::npos) {
			end = normalized.size();
		}
		std::string seg = normalized.substr(pos, end - pos);
		pos = end;
		if (seg.empty() || seg == "." || seg == "..") {
			return {};
		}
		if (seg.back() == ' ' || seg.back() == '.') {
			return {};
		}
		if (Is_Reserved_Device_Segment(seg)) {
			return {};
		}
		segments.push_back(std::move(seg));
	}
	if (segments.empty()) {
		return {};
	}

	std::string result;
	for (std::size_t i = 0; i < segments.size(); ++i) {
		if (i > 0) {
			result.push_back('\\');
		}
		result += segments[i];
	}
	return result;
}

inline std::string Effective_Folder_Name(std::string const & configured)
{
	return configured.empty() ? std::string(DEFAULT_FOLDER) : configured;
}

inline std::string Build_Save_Directory(
	std::string const & user_dir,
	std::string const & profile_saves_dir,
	bool has_active_profile,
	std::string const & configured_folder)
{
	if (!configured_folder.empty()) {
		return user_dir + configured_folder;
	}
	if (has_active_profile && !profile_saves_dir.empty()) {
		return profile_saves_dir;
	}
	return user_dir + DEFAULT_FOLDER;
}

}
