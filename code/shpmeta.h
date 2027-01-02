/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

/*
 * Zero-pixel ShapeSet metadata loaded lazily from SHPMETA.INI (EXPAND99.MIX).
 * Pure header: no Westwood/engine dependencies so unit tests compile standalone.
 * Live .SHP files always take precedence whenever loaded on disk.
 */
namespace ShpMeta
{
	struct Rect4
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;

		constexpr bool Is_Valid(void) const
		{
			return Width > 0 && Height > 0;
		}
	};

	struct Size2
	{
		int W = 0;
		int H = 0;
	};

	struct Rgb3
	{
		unsigned char R = 0;
		unsigned char G = 0;
		unsigned char B = 0;
	};

	// Exact Westwood rect.h:Union() preserving the +1 right/bottom growth quirk.
	constexpr Rect4 ww_union(Rect4 const & rect1, Rect4 const & rect2)
	{
		if (rect1.Is_Valid()) {
			if (rect2.Is_Valid()) {
				Rect4 result = rect1;
				if (result.X > rect2.X) {
					result.Width += result.X - rect2.X;
					result.X = rect2.X;
				}
				if (result.Y > rect2.Y) {
					result.Height += result.Y - rect2.Y;
					result.Y = rect2.Y;
				}
				if (result.X + result.Width < rect2.X + rect2.Width) {
					result.Width = (rect2.X + rect2.Width) - result.X + 1;
				}
				if (result.Y + result.Height < rect2.Y + rect2.Height) {
					result.Height = (rect2.Y + rect2.Height) - result.Y + 1;
				}
				return result;
			}
			return rect1;
		}
		return rect2;
	}

	constexpr int Usable_Frame_Count(int count, bool is_shadow)
	{
		if (count <= 0) {
			return 0;
		}
		return is_shadow ? (count >= 2 ? count / 2 : count) : count;
	}

	struct Entry
	{
		int W = 0;
		int H = 0;
		int Count = 0;
		Rect4 UnionRect;
		Rect4 Rect0;
		int HalfTopY = -1;
		Rgb3 Color0;
		int Biggest = 0;
		Size2 BiggestWH;
		int BiggestNS = 0;
		Size2 BiggestNSWH;
		std::vector<Rgb3> Colors;
		std::vector<Size2> FrameWH;

		Rgb3 Color_At(int frame) const
		{
			if (!Colors.empty() && frame >= 0 && static_cast<size_t>(frame) < Colors.size()) {
				return Colors[static_cast<size_t>(frame)];
			}
			return Color0;
		}

		Size2 Frame_Size_At(int frame, bool is_shadow = false) const
		{
			if (!FrameWH.empty() && frame >= 0 && static_cast<size_t>(frame) < FrameWH.size()) {
				return FrameWH[static_cast<size_t>(frame)];
			}
			return is_shadow ? BiggestNSWH : BiggestWH;
		}
	};

	namespace Detail
	{
		inline std::string_view Trim(std::string_view s)
		{
			while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
				s.remove_prefix(1);
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
				s.remove_suffix(1);
			}
			return s;
		}

		inline std::string Upper_Ascii(std::string_view s)
		{
			std::string out;
			out.reserve(s.size());
			for (char ch : s) {
				out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
			}
			return out;
		}

		inline bool Parse_Int(std::string_view s, int & out)
		{
			s = Trim(s);
			if (s.empty()) {
				return false;
			}
			std::string tmp(s);
			char * end = nullptr;
			long const val = std::strtol(tmp.c_str(), &end, 10);
			if (end == tmp.c_str() || *end != '\0') {
				return false;
			}
			out = static_cast<int>(val);
			return true;
		}

		inline bool Parse_Ints(std::string_view s, int * dst, int n)
		{
			int idx = 0;
			size_t pos = 0;
			while (idx < n && pos <= s.size()) {
				size_t const comma = s.find(',', pos);
				std::string_view const tok = (comma == std::string_view::npos) ? s.substr(pos) : s.substr(pos, comma - pos);
				if (!Parse_Int(tok, dst[idx])) {
					return false;
				}
				++idx;
				if (comma == std::string_view::npos) {
					break;
				}
				pos = comma + 1;
			}
			return idx == n;
		}

		inline bool Parse_Rect4(std::string_view s, Rect4 & out)
		{
			int v[4] = {};
			if (!Parse_Ints(s, v, 4)) {
				return false;
			}
			out = Rect4{ v[0], v[1], v[2], v[3] };
			return true;
		}

		inline bool Parse_Size2(std::string_view s, Size2 & out)
		{
			int v[2] = {};
			if (!Parse_Ints(s, v, 2)) {
				return false;
			}
			out = Size2{ v[0], v[1] };
			return true;
		}

		inline bool Parse_Rgb3(std::string_view s, Rgb3 & out)
		{
			int v[3] = {};
			if (!Parse_Ints(s, v, 3)) {
				return false;
			}
			out = Rgb3{
				static_cast<unsigned char>(std::clamp(v[0], 0, 255)),
				static_cast<unsigned char>(std::clamp(v[1], 0, 255)),
				static_cast<unsigned char>(std::clamp(v[2], 0, 255))
			};
			return true;
		}

		inline void Parse_Colors(std::string_view s, std::vector<Rgb3> & out)
		{
			out.clear();
			size_t pos = 0;
			while (pos <= s.size()) {
				size_t const semi = s.find(';', pos);
				std::string_view const tok = Trim((semi == std::string_view::npos) ? s.substr(pos) : s.substr(pos, semi - pos));
				if (!tok.empty()) {
					Rgb3 c;
					if (Parse_Rgb3(tok, c)) {
						out.push_back(c);
					}
				}
				if (semi == std::string_view::npos) {
					break;
				}
				pos = semi + 1;
			}
		}

		inline void Parse_FrameWH(std::string_view s, std::vector<Size2> & out)
		{
			out.clear();
			size_t pos = 0;
			while (pos <= s.size()) {
				size_t const semi = s.find(';', pos);
				std::string_view const tok = Trim((semi == std::string_view::npos) ? s.substr(pos) : s.substr(pos, semi - pos));
				if (!tok.empty()) {
					Size2 sz;
					if (Parse_Size2(tok, sz)) {
						out.push_back(sz);
					}
				}
				if (semi == std::string_view::npos) {
					break;
				}
				pos = semi + 1;
			}
		}
	}

	class Table
	{
	public:
		static std::string Normalize_Key(std::string_view name)
		{
			size_t const slash = name.find_last_of("\\/");
			if (slash != std::string_view::npos) {
				name.remove_prefix(slash + 1);
			}
			return Detail::Upper_Ascii(Detail::Trim(name));
		}

		static std::string Normalize_Theater_Suffix(std::string_view suffix)
		{
			suffix = Detail::Trim(suffix);
			while (!suffix.empty() && suffix.front() == '.') {
				suffix.remove_prefix(1);
			}
			return Detail::Upper_Ascii(suffix);
		}

		void Clear(void)
		{
			Entries_.clear();
			BldgOverrides_.clear();
		}

		bool Empty(void) const
		{
			return Entries_.empty() && BldgOverrides_.empty();
		}

		size_t Entry_Count(void) const
		{
			return Entries_.size();
		}

		size_t Bldg_Override_Count(void) const
		{
			return BldgOverrides_.size();
		}

		bool Load_Text(std::string_view text)
		{
			Clear();
			Entry * cur_entry = nullptr;
			Rect4 * cur_bldg = nullptr;

			size_t pos = 0;
			while (pos <= text.size()) {
				size_t const nl = text.find('\n', pos);
				std::string_view line = Detail::Trim((nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos));
				if (nl == std::string_view::npos) {
					pos = text.size() + 1;
				} else {
					pos = nl + 1;
				}

				if (line.empty() || line.front() == ';') {
					continue;
				}

				if (line.front() == '[' && line.back() == ']') {
					cur_entry = nullptr;
					cur_bldg = nullptr;
					std::string const sec = Detail::Upper_Ascii(Detail::Trim(line.substr(1, line.size() - 2)));
					if (sec.empty()) {
						continue;
					}
					if (sec.rfind("BLDG:", 0) == 0) {
						cur_bldg = &BldgOverrides_[sec.substr(5)];
					} else {
						cur_entry = &Entries_[sec];
					}
					continue;
				}

				size_t const eq = line.find('=');
				if (eq == std::string_view::npos) {
					continue;
				}
				std::string_view const key = Detail::Trim(line.substr(0, eq));
				std::string_view const val = Detail::Trim(line.substr(eq + 1));

				if (cur_bldg != nullptr) {
					if (key == "DrawRect") {
						Detail::Parse_Rect4(val, *cur_bldg);
					}
					continue;
				}
				if (cur_entry == nullptr) {
					continue;
				}

				if (key == "W") {
					Detail::Parse_Int(val, cur_entry->W);
				} else if (key == "H") {
					Detail::Parse_Int(val, cur_entry->H);
				} else if (key == "Count") {
					Detail::Parse_Int(val, cur_entry->Count);
				} else if (key == "UnionRect") {
					Detail::Parse_Rect4(val, cur_entry->UnionRect);
				} else if (key == "Rect0") {
					Detail::Parse_Rect4(val, cur_entry->Rect0);
				} else if (key == "HalfTopY") {
					Detail::Parse_Int(val, cur_entry->HalfTopY);
				} else if (key == "Color0") {
					Detail::Parse_Rgb3(val, cur_entry->Color0);
				} else if (key == "Biggest") {
					Detail::Parse_Int(val, cur_entry->Biggest);
				} else if (key == "BiggestWH") {
					Detail::Parse_Size2(val, cur_entry->BiggestWH);
				} else if (key == "BiggestNS") {
					Detail::Parse_Int(val, cur_entry->BiggestNS);
				} else if (key == "BiggestNSWH") {
					Detail::Parse_Size2(val, cur_entry->BiggestNSWH);
				} else if (key == "Colors") {
					Detail::Parse_Colors(val, cur_entry->Colors);
				} else if (key == "FrameWH") {
					Detail::Parse_FrameWH(val, cur_entry->FrameWH);
				}
			}
			return !Empty();
		}

		Entry const * Find(std::string_view art_filename) const
		{
			if (art_filename.empty() || Entries_.empty()) {
				return nullptr;
			}
			auto const it = Entries_.find(Normalize_Key(art_filename));
			return (it != Entries_.end()) ? &it->second : nullptr;
		}

		Rect4 const * Find_Bldg_Draw_Rect(std::string_view ini_name, std::string_view theater_suffix) const
		{
			if (ini_name.empty() || theater_suffix.empty() || BldgOverrides_.empty()) {
				return nullptr;
			}
			std::string key = Detail::Upper_Ascii(Detail::Trim(ini_name));
			key.push_back('.');
			key += Normalize_Theater_Suffix(theater_suffix);
			auto const it = BldgOverrides_.find(key);
			return (it != BldgOverrides_.end()) ? &it->second : nullptr;
		}

		bool Compute_Bldg_Draw_Rect(std::string_view ini_name, std::string_view theater_suffix,
			std::string_view body_file, std::string_view body_fallback,
			std::string_view buildup_file, std::string_view buildup_fallback,
			std::string_view bib_file, std::string_view bib_fallback,
			Rect4 & out) const
		{
			if (Rect4 const * const ov = Find_Bldg_Draw_Rect(ini_name, theater_suffix)) {
				out = *ov;
				return true;
			}
			Entry const * body = Find(body_file);
			if (body == nullptr && !body_fallback.empty()) {
				body = Find(body_fallback);
			}
			if (body == nullptr) {
				return false;
			}
			Rect4 r = body->UnionRect;
			if (!buildup_file.empty()) {
				Entry const * buildup = Find(buildup_file);
				if (buildup == nullptr && !buildup_fallback.empty()) {
					buildup = Find(buildup_fallback);
				}
				if (buildup != nullptr) {
					r = ww_union(r, buildup->UnionRect);
				}
			}
			if (!bib_file.empty()) {
				Entry const * bib = Find(bib_file);
				if (bib == nullptr && !bib_fallback.empty()) {
					bib = Find(bib_fallback);
				}
				if (bib != nullptr) {
					r = ww_union(r, bib->Rect0);
				}
			}
			out = Rect4{ r.X - body->W / 2, r.Y - body->H / 2, r.Width, r.Height };
			return true;
		}

	private:
		std::unordered_map<std::string, Entry> Entries_;
		std::unordered_map<std::string, Rect4> BldgOverrides_;
	};

	// Engine-provided lazy loader (implemented in tc_engine_glue.cpp via CCFileClass("SHPMETA.INI")).
	// Pure header tests do not call these functions and require no engine link.
	Table const & Global(void);
	Entry const * Find_Loaded(char const * fullname, char const * fallback_fullname = nullptr);
}
