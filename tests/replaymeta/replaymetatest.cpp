/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "replaymeta.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
	int Failures = 0;

	void Check(bool ok, char const * msg)
	{
		if (!ok) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			Failures++;
		}
	}

	void Test_RoundTrip(void)
	{
		ReplayMeta::Block in;
		in.BuildId = 0x1234ABCDu;
		in.SessionType = 3; // GAME_SKIRMISH
		in.NumPlayers = 1;
		in.IsWDT = 0;
		in.WDTTerritory = 0;
		in.AIOnly = 0;
		in.Observe = 0;
		in.PlayerIsGDI = 1;

		in.Options.ScenarioIndex = 4;
		in.Options.Credits = 10000;
		in.Options.GameSpeed = 2;
		in.Options.UnitCount = 10;
		in.Options.AIPlayers = 2;
		in.Options.AIDifficulty = 2;
		in.Options.AIStyle = 1;
		in.Options.Ruleset = 1;
		in.Options.GameMode = 0;
		in.Options.TimeLimit = 0;
		in.Options.HordeSetup = -1;
		in.Options.IonStorms = 1;
		in.Options.Flags = (1u << 0) | (1u << 11) | (1u << 19) | (1u << 20);
		in.Options.ScenarioDescription = "Test Skirmish Map";

		ReplayMeta::SeatData human;
		human.Name = "Commander";
		human.House = 0;
		human.Color = 2;
		human.ID = 0;
		human.SpawnChoice = 1;
		human.Handicap = 1;
		human.Personality = -1;
		human.SquadID = 0;
		human.AlliesMask = 0;
		human.IsObserver = 0;
		in.Players.push_back(human);

		ReplayMeta::SeatData bot;
		bot.Name = "Confessor Drakov";
		bot.House = 1;
		bot.Color = 1;
		bot.ID = 1;
		bot.SpawnChoice = 3;
		bot.Handicap = 2;
		bot.Personality = 1;
		bot.SquadID = 1;
		bot.AlliesMask = 0;
		bot.IsObserver = 0;
		in.Computers.push_back(bot);

		ReplayMeta::ProfileSeatData prof;
		prof.HouseID = 1;
		prof.Active = 1;
		prof.MatchIdLo = 0xAAAA1111u;
		prof.MatchIdHi = 0xBBBB2222u;
		prof.CommanderSide = AIProfile::SIDE_NOD_IDX;
		prof.CommanderIndex = 2;
		prof.PlayerHouse = 0;
		prof.PlayerSide = AIProfile::SIDE_GDI_IDX;
		prof.HomeX = 80;
		prof.HomeY = 90;
		prof.Expect.RemembersMatches = 3;
		prof.Expect.InfluencePct = 30;
		prof.Expect.ExpectedApproach = AIProfile::APPROACH_AIR;
		prof.Expect.EarlyAttackMin = 5;
		prof.Expect.UnitBias = AIProfile::BIAS_AIRCRAFT;
		prof.Expect.ExpectsAir = true;
		prof.Expect.ExpectsRaid = true;
		prof.Expect.ExpectsSuperweapon = true;
		in.ProfileSeats.push_back(prof);

		std::vector<uint8_t> const encoded = ReplayMeta::Encode(in);
		Check(encoded.size() > ReplayMeta::HEADER_BYTES, "encoded size > header");
		Check(ReplayMeta::Has_Magic(encoded.data(), encoded.size()), "has REC2 magic");

		uint32_t ver = 0, bid = 0, plen = 0;
		ReplayMeta::DecodeStatus const st = ReplayMeta::Decode_Header(
			encoded.data(), encoded.size(), 0x1234ABCDu, ver, bid, plen);
		Check(st == ReplayMeta::DecodeStatus::OK, "header decodes OK on matching build");
		Check(ver == ReplayMeta::VERSION, "version matches");
		Check(bid == 0x1234ABCDu, "build id matches");
		Check(ReplayMeta::HEADER_BYTES + plen == encoded.size(), "payload length matches");

		ReplayMeta::Block out;
		Check(ReplayMeta::Decode_Payload(encoded.data() + ReplayMeta::HEADER_BYTES, plen, bid, out),
			"payload decodes");
		Check(out == in, "decoded block equals original block");
	}

	void Test_BuildMismatchAndLegacyFallback(void)
	{
		ReplayMeta::Block in;
		in.BuildId = 0xDEAD0001u;
		std::vector<uint8_t> const encoded = ReplayMeta::Encode(in);

		uint32_t ver = 0, bid = 0, plen = 0;
		ReplayMeta::DecodeStatus const mismatch = ReplayMeta::Decode_Header(
			encoded.data(), encoded.size(), 0xDEAD0002u, ver, bid, plen);
		Check(mismatch == ReplayMeta::DecodeStatus::BUILD_MISMATCH, "build mismatch detected");

		uint8_t legacy_bytes[8] = { 0x01, 0x00, 0x00, 0x00, 0x22, 0x33, 0x44, 0x55 };
		Check(!ReplayMeta::Has_Magic(legacy_bytes, sizeof(legacy_bytes)), "legacy bytes have no REC2 magic");
		Check(ReplayMeta::Decode_Header(legacy_bytes, sizeof(legacy_bytes), 0xDEAD0001u, ver, bid, plen)
			== ReplayMeta::DecodeStatus::NO_MAGIC, "NO_MAGIC returned for legacy recording");
	}
}

int main(void)
{
	Test_RoundTrip();
	Test_BuildMismatchAndLegacyFallback();
	if (Failures > 0) {
		std::fprintf(stderr, "replaymetatest: %d failure(s)\n", Failures);
		return(1);
	}
	std::printf("replaymetatest: all checks passed\n");
	return(0);
}
