// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace HdTerrain
{
	// A cut replaces one slot only when all four neighbouring cuts match.
	// Unlisted art and the edge of the map both count as open ground.
	class Joins
	{
	public:
		using Cut = std::pair<int, int>;
		using Sides = std::array<Cut, 4>;
		static constexpr Cut OPEN = {-1, 0};

		template<typename Fits>
		bool Load(std::string const & text, std::unordered_map<std::string, int> const & names, Fits fits)
		{
			Joins next;
			std::istringstream lines(text);
			for (std::string line; std::getline(lines, line);) {
				std::istringstream row(line);
				std::string name;
				if (!(row >> name)) {
					continue;
				}
				if (name == "+") {
					if (!(row >> name) || !names.contains(name)) {
						return false;
					}
					next.Members.insert(names.at(name));
				} else {
					auto const read = [&](Cut & cut) {
						std::string file;
						if (!(row >> file >> cut.second) || cut.second < 0 || cut.second > 65535) {
							return false;
						}
						if (file == "-") {
							cut.first = -1;
							return cut.second == 0;
						}
						auto const art = names.find(file);
						if (art == names.end() || !next.Members.contains(art->second)) {
							return false;
						}
						cut.first = art->second;
						return true;
					};
					Cut center;
					Sides sides;
					if (!names.contains(name) || !read(center) || !fits(center, names.at(name))) {
						return false;
					}
					for (Cut & side : sides) {
						if (!read(side)) {
							return false;
						}
					}
					// Index zero is the OPEN center, which can itself have flat joins.
					if (center.first < -1) {
						return false;
					}
					size_t const index = size_t(int64_t(center.first) + 1);
					if (index >= next.Centers.size()) {
						next.Centers.resize(index + 1);
					}
					next.Centers[index] = 1;
					if (!next.Rules[center].emplace(sides, names.at(name)).second) {
						return false;
					}
				}
				if (row >> name) {
					return false;
				}
			}
			*this = std::move(next);
			return true;
		}


		bool Has_Art(int art) const
		{
			size_t const index = size_t(int64_t(art) + 1);
			return index < Centers.size() && Centers[index] != 0;
		}

		template<typename Neighbour>
		int Pick(Cut center, Neighbour neighbour) const
		{
			if (!Has_Art(center.first)) {
				return center.first;
			}
			auto const rules = Rules.find(center);
			if (rules == Rules.end()) {
				return center.first;
			}
			Sides sides;
			for (int i = 0; i < 4; ++i) {
				Cut const side = neighbour(i);
				sides[i] = Members.contains(side.first) ? side : OPEN;
			}
			auto const fit = rules->second.find(sides);
			return fit != rules->second.end() ? fit->second : center.first;
		}


		template<typename Use>
		void For_Each(Use use) const
		{
			for (auto const & [center, rows] : Rules) {
				for (auto const & row : rows) {
					use(center.first, row.second);
				}
			}
		}

	private:
		std::vector<uint8_t> Centers;
		std::unordered_set<int> Members;
		std::map<Cut, std::map<Sides, int>> Rules;
	};
}
