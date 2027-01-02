/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Zero-pixel voxel metadata lookup parsed from VOXMETA.INI (pure header, no engine deps).

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>

namespace VoxMeta
{
	struct Entry
	{
		int XSize = 0;
		int YSize = 0;
		int ZSize = 0;
		int LayerCount = 0;
		int HvaFrames = 0;
		float CenterX = 0.0f;
		float CenterY = 0.0f;
		int MaxSize = 0;
		float Scale = 1.0f;
		float BoxMin[3] = {};
		float BoxMax[3] = {};
		bool HasCenterX = false;
		bool HasCenterY = false;
		bool HasMaxSize = false;
		bool HasBoxMin = false;
		bool HasBoxMax = false;
	};

	inline std::string_view Trim(std::string_view s)
	{
		while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
			s.remove_prefix(1);
		}
		while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
			s.remove_suffix(1);
		}
		return s;
	}

	inline std::string Normalize_Stem(std::string_view raw)
	{
		raw = Trim(raw);
		std::size_t const slash = raw.find_last_of("\\/");
		if (slash != std::string_view::npos) {
			raw.remove_prefix(slash + 1);
		}
		std::size_t const dot = raw.rfind('.');
		if (dot != std::string_view::npos) {
			raw = raw.substr(0, dot);
		}
		std::string out;
		out.reserve(raw.size());
		for (char const c : raw) {
			out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
		}
		return out;
	}

	inline bool Parse_Vec3(std::string_view value, float (&out)[3])
	{
		std::string buf(Trim(value));
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		if (std::sscanf(buf.c_str(), "%f , %f , %f", &x, &y, &z) != 3) {
			return false;
		}
		out[0] = x;
		out[1] = y;
		out[2] = z;
		return true;
	}

	inline bool Apply_Key_Value(Entry & e, std::string_view raw_key, std::string_view raw_val)
	{
		std::string_view const key = Trim(raw_key);
		std::string_view const val = Trim(raw_val);
		if (key.empty() || val.empty()) {
			return false;
		}
		auto const eq_icase = [key](char const * lit) {
			std::size_t i = 0;
			for (; i < key.size() && lit[i] != '\0'; ++i) {
				if (std::toupper(static_cast<unsigned char>(key[i])) != std::toupper(static_cast<unsigned char>(lit[i]))) {
					return false;
				}
			}
			return i == key.size() && lit[i] == '\0';
		};
		auto const parse_int = [val]() {
			std::string buf(val);
			return std::atoi(buf.c_str());
		};
		auto const parse_float = [val]() {
			std::string buf(val);
			return static_cast<float>(std::atof(buf.c_str()));
		};

		if (eq_icase("XSize")) {
			e.XSize = parse_int();
			return true;
		}
		if (eq_icase("YSize")) {
			e.YSize = parse_int();
			return true;
		}
		if (eq_icase("ZSize")) {
			e.ZSize = parse_int();
			return true;
		}
		if (eq_icase("LayerCount")) {
			e.LayerCount = parse_int();
			return true;
		}
		if (eq_icase("HvaFrames")) {
			e.HvaFrames = std::max(0, parse_int());
			return true;
		}
		if (eq_icase("CenterX")) {
			e.CenterX = parse_float();
			e.HasCenterX = true;
			return true;
		}
		if (eq_icase("CenterY")) {
			e.CenterY = parse_float();
			e.HasCenterY = true;
			return true;
		}
		if (eq_icase("MaxSize")) {
			e.MaxSize = parse_int();
			e.HasMaxSize = true;
			return true;
		}
		if (eq_icase("Scale")) {
			e.Scale = parse_float();
			return true;
		}
		if (eq_icase("BoxMin")) {
			e.HasBoxMin = Parse_Vec3(val, e.BoxMin);
			return e.HasBoxMin;
		}
		if (eq_icase("BoxMax")) {
			e.HasBoxMax = Parse_Vec3(val, e.BoxMax);
			return e.HasBoxMax;
		}
		return false;
	}

	inline void Finalize_Entry(Entry & e)
	{
		if (!e.HasCenterX && e.XSize > 0) {
			e.CenterX = static_cast<float>(e.XSize) * 0.5f;
			e.HasCenterX = true;
		}
		if (!e.HasCenterY && e.YSize > 0) {
			e.CenterY = static_cast<float>(static_cast<double>(e.YSize) * 0.5 + 0.5);
			e.HasCenterY = true;
		}
		if (!e.HasMaxSize && (e.XSize > 0 || e.YSize > 0 || e.ZSize > 0)) {
			e.MaxSize = std::max({ e.XSize, e.YSize, e.ZSize, 8 });
			e.HasMaxSize = true;
		}
		if (e.HasMaxSize && e.MaxSize > 0) {
			e.MaxSize = std::max(e.MaxSize, 8);
		}
	}

	inline bool Compute_Box_Corners(Entry const & e, float (&corners)[8][3])
	{
		if (!e.HasBoxMin || !e.HasBoxMax) {
			return false;
		}
		for (int i = 0; i < 8; ++i) {
			corners[i][0] = (i & 1) ? e.BoxMax[0] : e.BoxMin[0];
			corners[i][1] = (i & 2) ? e.BoxMax[1] : e.BoxMin[1];
			corners[i][2] = (i & 4) ? e.BoxMax[2] : e.BoxMin[2];
		}
		return true;
	}

	inline bool Resolve_Center(bool has_live_vox, float live_cx, float live_cy, Entry const * meta, float & out_cx, float & out_cy)
	{
		if (has_live_vox) {
			out_cx = live_cx;
			out_cy = live_cy;
			return true;
		}
		if (meta == nullptr || (!meta->HasCenterX && !meta->HasCenterY)) {
			return false;
		}
		out_cx = meta->CenterX;
		out_cy = meta->CenterY;
		return true;
	}

	inline bool Resolve_Max_Size(bool has_live_vox, int live_max, Entry const * meta, int & out_max)
	{
		if (has_live_vox) {
			out_max = std::max(live_max, 8);
			return true;
		}
		if (meta == nullptr || meta->MaxSize <= 0) {
			return false;
		}
		out_max = std::max(meta->MaxSize, 8);
		return true;
	}

	inline int Resolve_Hva_Frames(int live_hva_frames, Entry const * meta)
	{
		if (live_hva_frames > 0) {
			return live_hva_frames;
		}
		return (meta != nullptr && meta->HvaFrames > 0) ? meta->HvaFrames : 0;
	}

	inline std::unordered_map<std::string, Entry> Parse_Text(std::string_view text)
	{
		std::unordered_map<std::string, Entry> entries;
		std::string current_section;
		std::size_t pos = 0;
		while (pos < text.size()) {
			std::size_t eol = text.find('\n', pos);
			std::string_view line = (eol == std::string_view::npos) ? text.substr(pos) : text.substr(pos, eol - pos);
			pos = (eol == std::string_view::npos) ? text.size() : (eol + 1);
			if (!line.empty() && line.back() == '\r') {
				line.remove_suffix(1);
			}
			line = Trim(line);
			if (line.empty() || line.front() == ';' || line.front() == '#') {
				continue;
			}
			if (line.front() == '[') {
				std::size_t const close = line.find(']');
				if (close != std::string_view::npos) {
					current_section = Normalize_Stem(line.substr(1, close - 1));
					if (!current_section.empty()) {
						entries.try_emplace(current_section);
					}
				}
				continue;
			}
			if (current_section.empty()) {
				continue;
			}
			std::size_t const eq = line.find('=');
			if (eq == std::string_view::npos) {
				continue;
			}
			std::string_view val = line.substr(eq + 1);
			std::size_t const semi = val.find(';');
			if (semi != std::string_view::npos) {
				val = val.substr(0, semi);
			}
			Apply_Key_Value(entries[current_section], line.substr(0, eq), val);
		}
		for (auto & kv : entries) {
			Finalize_Entry(kv.second);
		}
		return entries;
	}

	class Table
	{
	public:
		void Clear(void)
		{
			Entries.clear();
			IsLoaded = false;
		}

		void Set(std::string_view stem, Entry entry)
		{
			std::string key = Normalize_Stem(stem);
			if (key.empty()) {
				return;
			}
			Finalize_Entry(entry);
			Entries[std::move(key)] = entry;
			IsLoaded = true;
		}

		std::size_t Load_Text(std::string_view text)
		{
			Entries = Parse_Text(text);
			IsLoaded = !Entries.empty();
			return Entries.size();
		}

		Entry const * Find(char const * stem) const
		{
			if (stem == nullptr || stem[0] == '\0' || Entries.empty()) {
				return nullptr;
			}
			return Find(std::string_view(stem));
		}

		Entry const * Find(std::string_view stem) const
		{
			if (stem.empty() || Entries.empty()) {
				return nullptr;
			}
			std::string const key = Normalize_Stem(stem);
			auto const it = Entries.find(key);
			return (it != Entries.end()) ? &it->second : nullptr;
		}

		std::size_t Size(void) const { return Entries.size(); }
		bool Loaded(void) const { return IsLoaded; }

	private:
		std::unordered_map<std::string, Entry> Entries;
		bool IsLoaded = false;
	};

	inline Table & Global(void)
	{
		static Table s_table;
		return s_table;
	}
}
