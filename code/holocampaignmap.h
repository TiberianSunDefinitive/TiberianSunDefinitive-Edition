/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Shared read-only parser for Shell\CAMPAIGNMAP.TXT (used by the holotable globe).

#pragma once

#include "dbgprint.h"
#include "shelldraw.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace HoloCampaignMap {

struct RingType {
	char Layer = 0;				// 'G', 'N', or 'T'
	int Key = -1;				// For 'T', target key
	std::vector<float> Points;	// lat, lon pairs
};

struct TargetType {
	int Key = -1;
	double Lat = 0.0;
	double Lon = 0.0;
	std::string Leads;
};

struct StageType {
	std::string Label;
	std::string Movie;
	int FitKm = 0;
	std::vector<RingType> Rings;
	std::vector<TargetType> Targets;

	TargetType const * Target_Leading_To(std::string const & label) const
	{
		for (TargetType const & target : Targets) {
			if (_stricmp(target.Leads.c_str(), label.c_str()) == 0) return(&target);
		}
		return(nullptr);
	}

	TargetType const * Target_Key(int key) const
	{
		for (TargetType const & target : Targets) {
			if (target.Key == key) return(&target);
		}
		return(nullptr);
	}
};

inline std::once_flag _LoadOnce;
inline std::vector<StageType> _Stages;

inline std::vector<StageType> const & Load_Cached(void)
{
	std::call_once(_LoadOnce, [&] {
		wchar_t path[MAX_PATH * 2];
		if (!Shell_Resolve_File(L"Shell\\CAMPAIGNMAP.TXT", path, MAX_PATH * 2)) {
			DebugString("HoloCampaignMap: Shell\\CAMPAIGNMAP.TXT is missing\n");
			return;
		}
		FILE * file = _wfopen(path, L"rb");
		if (file == nullptr) {
			DebugString("HoloCampaignMap: Shell\\CAMPAIGNMAP.TXT is missing\n");
			return;
		}
		std::string text;
		char buffer[65536];
		size_t got = 0;
		while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) text.append(buffer, got);
		fclose(file);

		size_t at = 0;
		while (at < text.size()) {
			size_t end = text.find('\n', at);
			if (end == std::string::npos) end = text.size();
			std::string line = text.substr(at, end - at);
			at = end + 1;
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line.empty() || line[0] == '#') continue;

			char const * cursor = line.c_str();
			char word[64] = "";
			int used = 0;
			if (sscanf(cursor, "%63s%n", word, &used) != 1) continue;
			cursor += used;

			if (strcmp(word, "stage") == 0) {
				char label[64] = "";
				char movie[64] = "";
				sscanf(cursor, "%63s %63s", label, movie);
				_Stages.emplace_back();
				_Stages.back().Label = label;
				_Stages.back().Movie = movie;
			} else if (_Stages.empty()) {
				continue;
			} else if (strcmp(word, "fit") == 0) {
				sscanf(cursor, "%d", &_Stages.back().FitKm);
			} else if (strcmp(word, "target") == 0) {
				TargetType target;
				char leads[64] = "";
				if (sscanf(cursor, "%d %lf %lf %63s", &target.Key, &target.Lat, &target.Lon, leads) >= 3) {
					target.Leads = leads;
					_Stages.back().Targets.push_back(std::move(target));
				}
			} else if (strcmp(word, "ring") == 0) {
				char layer[16] = "";
				if (sscanf(cursor, "%15s%n", layer, &used) != 1) continue;
				cursor += used;
				RingType ring;
				ring.Layer = layer[0];
				if (ring.Layer == 'T') ring.Key = atoi(layer + 1);
				while (*cursor != '\0') {
					char * next = nullptr;
					float value = strtof(cursor, &next);
					if (next == cursor) break;
					ring.Points.push_back(value);
					cursor = next;
				}
				if (ring.Points.size() >= 6 && (ring.Points.size() & 1) == 0) {
					_Stages.back().Rings.push_back(std::move(ring));
				}
			}
		}
	});
	return _Stages;
}

inline StageType const * Find_Stage(std::string const & label)
{
	if (label.empty()) return nullptr;
	auto const & stages = Load_Cached();
	for (StageType const & s : stages) {
		if (_stricmp(s.Label.c_str(), label.c_str()) == 0) return &s;
	}
	return nullptr;
}

} // namespace HoloCampaignMap
