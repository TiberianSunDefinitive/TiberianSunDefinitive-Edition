/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "commanderrecord.h"
#include "stockmissions.h"

#include <algorithm>
#include <locale>
#include <sstream>

namespace Commander {

namespace {

// The local catalog can be modded. Only IDs registered for this product may leave the machine.
constexpr std::string_view MEDALS[] = {
	"ACH_EGG_CRATE_HUNTER", "ACH_EGG_GHOST_TRAIN", "ACH_EGG_JOYRIDE", "ACH_EGG_SHELL_VOICE", "ACH_EGG_SUBTERRANEAN",
	"ACH_EGG_TIB_CHAIN", "ACH_EGG_VEINHOLE_SLAYER", "ACH_EGG_VISCEROID_MERGE", "ACH_EGG_WEED_HARVEST",
	"ACH_FEAT_BRIDGE_DROP", "ACH_FEAT_CARRYALL_DROP", "ACH_FEAT_CHEM_MISSILE", "ACH_FEAT_CLUSTER_SWEEP",
	"ACH_FEAT_CONYARD_THEFT", "ACH_FEAT_DAVID_GOLIATH", "ACH_FEAT_DROP_POD", "ACH_FEAT_EMP_SURGE",
	"ACH_FEAT_FIRESTORM_WALL", "ACH_FEAT_GARRISON_BREACH", "ACH_FEAT_GARRISON_KILL", "ACH_FEAT_HARVEST_100K",
	"ACH_FEAT_HARVEST_1M", "ACH_FEAT_HIJACKED", "ACH_FEAT_ION_HIJACK", "ACH_FEAT_ION_OVERKILL",
	"ACH_FEAT_ION_STORM_WIN", "ACH_FEAT_LIMPET_TAG", "ACH_FEAT_NO_TECH_WIN", "ACH_FEAT_SPY_INFILTRATE",
	"ACH_FEAT_TD_MAMMOTH_WIN", "ACH_FEAT_THIN_ICE", "ACH_FEAT_WEEDGUY_KILL", "ACH_FS_BOUDREAU_RESCUE",
	"ACH_FS_CABAL_BETRAYAL", "ACH_FS_CABAL_CAPTURE", "ACH_FS_CORE_DEFENDER", "ACH_FS_GDI_CORE", "ACH_FS_GDI_FIRST",
	"ACH_FS_GDI_HARD", "ACH_FS_HARVEST_STATION", "ACH_FS_NOD_CORE", "ACH_FS_NOD_FIRST", "ACH_FS_NOD_HARD",
	"ACH_FS_SUBJUGATED_AI", "ACH_FS_TRATOS_ASSASSIN", "ACH_FS_VIRAL_STATION", "ACH_GDI_ALL_BRANCHES",
	"ACH_GDI_CAMPAIGN_EASY", "ACH_GDI_CAMPAIGN_HARD", "ACH_GDI_CAMPAIGN_NORMAL", "ACH_GDI_FIRST_BLOOD",
	"ACH_GDI_HAMMERFEST", "ACH_GDI_RESCUE_UMAGON", "ACH_GDI_VEGA_DOWN", "ACH_MAST_1000_STRUCTS",
	"ACH_MAST_100_KILLS", "ACH_MAST_2500_KILLS", "ACH_MAST_FIFTY_PERCENT", "ACH_MAST_HARD_QUAD",
	"ACH_MAST_TACITUS_COMPLETE", "ACH_MODE_DISC_ARENA", "ACH_MODE_DUEL_WIN", "ACH_MODE_FFA_WIN",
	"ACH_MODE_HORDE_WAVE10", "ACH_MODE_HORDE_WIN", "ACH_MODE_KOTH_CONTEST", "ACH_MODE_KOTH_UNBROKEN",
	"ACH_MODE_LAND_RUSH", "ACH_MODE_MEAT_GRINDER", "ACH_MODE_MEGAWEALTH_SPIKES", "ACH_MODE_ORBITAL_WIN",
	"ACH_MODE_ORBITAL_ZONES", "ACH_MODE_SIEGE_BREAK", "ACH_MODE_SOLE_DM_VICTOR", "ACH_MODE_SOLE_STARTER",
	"ACH_MODE_SUDDEN_DEATH", "ACH_MODE_TEAM_ALLIANCE", "ACH_MODE_TOUR_OF_DUTY", "ACH_MODE_UNHOLY_BOTH_TECH",
	"ACH_MP_ALLIED_VICTORY", "ACH_MP_FIFTY_WINS", "ACH_MP_FIRST_STRIKE", "ACH_MP_LINK_ESTABLISHED",
	"ACH_MP_NO_QUIT", "ACH_MP_TEN_WINS", "ACH_NOD_ALL_BRANCHES", "ACH_NOD_CAMPAIGN_EASY", "ACH_NOD_CAMPAIGN_HARD",
	"ACH_NOD_CAMPAIGN_NORMAL", "ACH_NOD_INITIATE", "ACH_NOD_KANE_LIVES", "ACH_NOD_KILL_MCNEIL", "ACH_NOD_TACITUS",
	"ACH_SKIRM_10_WINS", "ACH_SKIRM_1V7_FFA", "ACH_SKIRM_50_WINS", "ACH_SKIRM_FIRST_WIN", "ACH_SKIRM_HARD_AI",
	"ACH_SKIRM_OUTNUMBERED", "ACH_SKIRM_SPEEDRUN", "ACH_WDT_CAPITAL", "ACH_WDT_CYCLE_GDI", "ACH_WDT_CYCLE_NOD",
	"ACH_WDT_EUROPE", "ACH_WDT_FIRST_DROP", "ACH_WDT_HEGEMONY", "ACH_WDT_NORTH_AMERICA", "ACH_WDT_STRIKE_FORCE",
	"ACH_WDT_TOUR_VICTORY", "ACH_WDT_VETERAN_COMMAND",
};
static_assert(std::ranges::is_sorted(MEDALS));

constexpr std::string_view HEX = "0123456789abcdef";


bool Valid_Token(std::string_view token)
{
	return(token.size() == 32 && token.find_first_not_of(HEX) == token.npos && token.find_first_not_of('0') != token.npos);
}

}


bool Stock_Medal(std::string_view id)
{
	return(std::ranges::binary_search(MEDALS, id));
}


int Mission_Campaign(std::string_view map)
{
	for (int campaign = 0; campaign < 4; campaign++) {
		auto const & list = StockMissions::Maps[campaign];
		if (std::ranges::find(list, map) != list.end()) return(campaign);
	}
	return(-1);
}


bool Record::Valid(void) const
{
	if (Totals[1] > Totals[0] || Totals[3] > Totals[1] || Totals[4] > Totals[1]) return(false);
	for (int value : Totals) {
		if (value < 0) return(false);
	}
	for (auto const & [map, rank] : Ranks) {
		if (rank < 0 || rank > 2 || Mission_Campaign(map) < 0) return(false);
	}
	return(std::ranges::all_of(Medals, Stock_Medal));
}


Summary Record::Describe(void) const
{
	return {static_cast<int>(Ranks.size()), static_cast<int>(Medals.size()),
		Totals[0], Totals[1], Totals[2], Totals[3], Totals[4]};
}


void Record::Merge(Record const & other)
{
	for (auto const & [map, rank] : other.Ranks) {
		int & best = Ranks[map];
		best = std::max(best, rank);
	}
	Medals.insert(other.Medals.begin(), other.Medals.end());
	for (std::size_t i = 0; i < Totals.size(); ++i) Totals[i] = std::max(Totals[i], other.Totals[i]);
}


std::string Encode(Record const & record, std::string_view token)
{
	if (!Valid_Token(token) || !record.Valid()) return(std::string());
	std::string text = "OpenTSCommander1 ";
	text += token;
	for (int value : record.Totals) text += " " + std::to_string(value);
	text += '\n';
	for (auto const & [map, rank] : record.Ranks) text += "M " + map + " " + std::to_string(rank) + "\n";
	for (auto const & id : record.Medals) text += "A " + id + "\n";
	if (text.size() > 16384) return(std::string());

	std::string wire;
	wire.reserve(2 * text.size());
	for (unsigned char ch : text) {
		wire.push_back(HEX[ch >> 4]);
		wire.push_back(HEX[ch & 15]);
	}
	return(wire);
}


std::string Record_Token(std::string_view wire)
{
	constexpr std::size_t START = sizeof("OpenTSCommander1 ") - 1;
	std::string token;
	for (std::size_t i = START * 2; i + 1 < wire.size() && token.size() < 32; i += 2) {
		auto const high = HEX.find(wire[i]);
		auto const low = HEX.find(wire[i + 1]);
		if (high == HEX.npos || low == HEX.npos) return(std::string());
		token.push_back(static_cast<char>(high * 16 + low));
	}
	return(Valid_Token(token) ? token : std::string());
}


std::optional<Record> Decode(std::string_view wire, std::string_view token)
{
	if (!Valid_Token(token) || wire.empty() || wire.size() % 2 || wire.size() > 32768) return(std::nullopt);
	std::string text;
	text.reserve(wire.size() / 2);
	for (std::size_t i = 0; i < wire.size(); i += 2) {
		auto const high = HEX.find(wire[i]);
		auto const low = HEX.find(wire[i + 1]);
		if (high == HEX.npos || low == HEX.npos) return(std::nullopt);
		text.push_back(static_cast<char>(high * 16 + low));
	}

	Record record;
	std::istringstream input(text);
	input.imbue(std::locale::classic());
	std::string version, key, type, id;
	if (!(input >> version >> key) || version != "OpenTSCommander1" || key != token) return(std::nullopt);
	for (int & value : record.Totals) {
		if (!(input >> value)) return(std::nullopt);
	}
	while (input >> type) {
		if (!(input >> id)) return(std::nullopt);
		if (type == "M") {
			int rank;
			if (!(input >> rank) || !record.Ranks.emplace(id, rank).second) return(std::nullopt);
		} else if (type == "A") {
			if (!record.Medals.emplace(id).second) return(std::nullopt);
		} else {
			return(std::nullopt);
		}
	}
	// Re-encoding also rejects unknown catalog entries, trailing bytes and noncanonical numbers.
	if (Encode(record, token) != wire) return(std::nullopt);
	return(record);
}

}
