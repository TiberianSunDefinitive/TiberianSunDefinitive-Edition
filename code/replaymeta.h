/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Decision 14b: Magic-tagged, versioned skirmish replay metadata codec (REC2).
// Pure-logic, engine-free header so tests/replaymeta can verify serialization,
// legacy fallback, and build-ID mismatch checks directly.

#pragma once

#include "aiblock.h"
#include "aiprofile.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>


namespace ReplayMeta
{
	inline constexpr char MAGIC[4] = { 'R', 'E', 'C', '2' };
	inline constexpr uint32_t VERSION = 1;
	inline constexpr size_t HEADER_BYTES = 16;
	inline constexpr uint32_t MAX_PAYLOAD_BYTES = 4u * 1024u * 1024u;

	enum class DecodeStatus : int
	{
		OK = 0,
		NO_MAGIC = 1,
		UNSUPPORTED_VERSION = 2,
		BUILD_MISMATCH = 3,
		CORRUPT = 4
	};

	struct OptionsData
	{
		int32_t ScenarioIndex = 0;
		int32_t Credits = 0;
		int32_t GameSpeed = 0;
		int32_t UnitCount = 0;
		int32_t AIPlayers = 0;
		int32_t AIDifficulty = 0;
		int32_t AIStyle = 0;
		int32_t Ruleset = 0;
		int32_t GameMode = 0;
		int32_t TimeLimit = 0;
		int32_t HordeSetup = -1;
		int32_t IonStorms = -1;
		uint32_t Flags = 0;
		std::string ScenarioDescription;

		bool operator==(OptionsData const & other) const = default;
	};

	struct SeatData
	{
		std::string Name;
		int32_t House = 0;
		int32_t Color = 0;
		int32_t ID = 0;
		int32_t SpawnChoice = -1;
		int32_t Handicap = -1;
		int32_t Personality = -1;
		int32_t SquadID = 0;
		uint32_t AlliesMask = 0;
		uint8_t IsObserver = 0;

		bool operator==(SeatData const & other) const = default;
	};

	struct ProfileSeatData
	{
		int32_t HouseID = -1;
		int32_t Active = 0;
		uint32_t MatchIdLo = 0;
		uint32_t MatchIdHi = 0;
		int32_t CommanderSide = 0;
		int32_t CommanderIndex = -1;
		int32_t PlayerHouse = -1;
		int32_t PlayerSide = -1;
		int32_t HomeX = -1;
		int32_t HomeY = -1;
		AIProfile::Expectations Expect;

		bool operator==(ProfileSeatData const & other) const
		{
			return(HouseID == other.HouseID
				&& Active == other.Active
				&& MatchIdLo == other.MatchIdLo
				&& MatchIdHi == other.MatchIdHi
				&& CommanderSide == other.CommanderSide
				&& CommanderIndex == other.CommanderIndex
				&& PlayerHouse == other.PlayerHouse
				&& PlayerSide == other.PlayerSide
				&& HomeX == other.HomeX
				&& HomeY == other.HomeY
				&& Expect.RemembersMatches == other.Expect.RemembersMatches
				&& Expect.InfluencePct == other.Expect.InfluencePct
				&& Expect.ExpectedApproach == other.Expect.ExpectedApproach
				&& Expect.EarlyAttackMin == other.Expect.EarlyAttackMin
				&& Expect.UnitBias == other.Expect.UnitBias
				&& Expect.ExpectsRaid == other.Expect.ExpectsRaid
				&& Expect.ExpectsAir == other.Expect.ExpectsAir
				&& Expect.ExpectsStealth == other.Expect.ExpectsStealth
				&& Expect.ExpectsArtillery == other.Expect.ExpectsArtillery
				&& Expect.ExpectsEngineers == other.Expect.ExpectsEngineers
				&& Expect.ExpectsSuperweapon == other.Expect.ExpectsSuperweapon);
		}
	};

	struct Block
	{
		uint32_t BuildId = 0;
		int32_t SessionType = 0;
		int32_t NumPlayers = 0;
		uint8_t IsWDT = 0;
		int32_t WDTTerritory = 0;
		uint8_t AIOnly = 0;
		uint8_t Observe = 0;
		uint8_t PlayerIsGDI = 0;
		OptionsData Options;
		std::vector<SeatData> Players;
		std::vector<SeatData> Computers;
		std::vector<ProfileSeatData> ProfileSeats;

		bool operator==(Block const & other) const = default;
	};

	inline void Put_U32(std::vector<uint8_t> & out, uint32_t value)
	{
		out.push_back((uint8_t)(value & 0xFFu));
		out.push_back((uint8_t)((value >> 8) & 0xFFu));
		out.push_back((uint8_t)((value >> 16) & 0xFFu));
		out.push_back((uint8_t)((value >> 24) & 0xFFu));
	}

	inline uint32_t Get_U32(uint8_t const * p)
	{
		return((uint32_t)p[0]
			| ((uint32_t)p[1] << 8)
			| ((uint32_t)p[2] << 16)
			| ((uint32_t)p[3] << 24));
	}

	inline bool Has_Magic(uint8_t const * data, size_t size)
	{
		return(data != nullptr && size >= 4 && std::memcmp(data, MAGIC, 4) == 0);
	}

	inline void Put_I32(AIBlock::Writer & out, int32_t v)
	{
		out.Put((uint32_t)v);
	}

	inline bool Get_I32(AIBlock::Reader & in, int32_t & v)
	{
		uint32_t w = 0;
		if (!in.Get(w)) {
			return(false);
		}
		v = (int32_t)w;
		return(true);
	}

	inline void Put_U8(AIBlock::Writer & out, uint8_t v)
	{
		out.Put((uint32_t)v);
	}

	inline bool Get_U8(AIBlock::Reader & in, uint8_t & v)
	{
		uint32_t w = 0;
		if (!in.Get(w)) {
			return(false);
		}
		v = (uint8_t)(w & 0xFFu);
		return(true);
	}

	inline void Write_String(AIBlock::Writer & out, std::string const & text)
	{
		uint32_t const len = (uint32_t)text.size();
		out.Put(len);
		for (char c : text) {
			out.Put((uint32_t)(uint8_t)c);
		}
	}

	inline bool Read_String(AIBlock::Reader & in, std::string & text, uint32_t max_len = 4096)
	{
		uint32_t len = 0;
		if (!in.Get(len) || len > max_len) {
			return(false);
		}
		text.clear();
		text.reserve(len);
		for (uint32_t i = 0; i < len; i++) {
			uint32_t ch = 0;
			if (!in.Get(ch)) {
				return(false);
			}
			text.push_back((char)(ch & 0xFFu));
		}
		return(true);
	}

	inline void Write_Seat(AIBlock::Writer & out, SeatData const & s)
	{
		Write_String(out, s.Name);
		Put_I32(out, s.House);
		Put_I32(out, s.Color);
		Put_I32(out, s.ID);
		Put_I32(out, s.SpawnChoice);
		Put_I32(out, s.Handicap);
		Put_I32(out, s.Personality);
		Put_I32(out, s.SquadID);
		out.Put(s.AlliesMask);
		Put_U8(out, s.IsObserver);
	}

	inline bool Read_Seat(AIBlock::Reader & in, SeatData & s)
	{
		if (!Read_String(in, s.Name, 256)) {
			return(false);
		}
		return(Get_I32(in, s.House)
			&& Get_I32(in, s.Color)
			&& Get_I32(in, s.ID)
			&& Get_I32(in, s.SpawnChoice)
			&& Get_I32(in, s.Handicap)
			&& Get_I32(in, s.Personality)
			&& Get_I32(in, s.SquadID)
			&& in.Get(s.AlliesMask)
			&& Get_U8(in, s.IsObserver));
	}

	inline std::vector<uint8_t> Encode(Block const & block)
	{
		AIBlock::Writer w;
		Put_I32(w, block.SessionType);
		Put_I32(w, block.NumPlayers);
		Put_U8(w, block.IsWDT);
		Put_I32(w, block.WDTTerritory);
		Put_U8(w, block.AIOnly);
		Put_U8(w, block.Observe);
		Put_U8(w, block.PlayerIsGDI);

		Put_I32(w, block.Options.ScenarioIndex);
		Put_I32(w, block.Options.Credits);
		Put_I32(w, block.Options.GameSpeed);
		Put_I32(w, block.Options.UnitCount);
		Put_I32(w, block.Options.AIPlayers);
		Put_I32(w, block.Options.AIDifficulty);
		Put_I32(w, block.Options.AIStyle);
		Put_I32(w, block.Options.Ruleset);
		Put_I32(w, block.Options.GameMode);
		Put_I32(w, block.Options.TimeLimit);
		Put_I32(w, block.Options.HordeSetup);
		Put_I32(w, block.Options.IonStorms);
		w.Put(block.Options.Flags);
		Write_String(w, block.Options.ScenarioDescription);

		w.Put((uint32_t)block.Players.size());
		for (SeatData const & s : block.Players) {
			Write_Seat(w, s);
		}

		w.Put((uint32_t)block.Computers.size());
		for (SeatData const & s : block.Computers) {
			Write_Seat(w, s);
		}

		w.Put((uint32_t)block.ProfileSeats.size());
		for (ProfileSeatData const & p : block.ProfileSeats) {
			Put_I32(w, p.HouseID);
			Put_I32(w, p.Active);
			w.Put(p.MatchIdLo);
			w.Put(p.MatchIdHi);
			Put_I32(w, p.CommanderSide);
			Put_I32(w, p.CommanderIndex);
			Put_I32(w, p.PlayerHouse);
			Put_I32(w, p.PlayerSide);
			Put_I32(w, p.HomeX);
			Put_I32(w, p.HomeY);
			Put_I32(w, (int32_t)p.Expect.RemembersMatches);
			Put_I32(w, (int32_t)p.Expect.InfluencePct);
			Put_I32(w, (int32_t)p.Expect.ExpectedApproach);
			Put_I32(w, (int32_t)p.Expect.EarlyAttackMin);
			Put_I32(w, (int32_t)p.Expect.UnitBias);
			uint32_t expect_flags = 0;
			if (p.Expect.ExpectsRaid) expect_flags |= (1u << 0);
			if (p.Expect.ExpectsAir) expect_flags |= (1u << 1);
			if (p.Expect.ExpectsStealth) expect_flags |= (1u << 2);
			if (p.Expect.ExpectsArtillery) expect_flags |= (1u << 3);
			if (p.Expect.ExpectsEngineers) expect_flags |= (1u << 4);
			if (p.Expect.ExpectsSuperweapon) expect_flags |= (1u << 5);
			w.Put(expect_flags);
		}

		std::vector<uint8_t> out;
		out.reserve(HEADER_BYTES + w.Bytes.size());
		out.insert(out.end(), MAGIC, MAGIC + 4);
		Put_U32(out, VERSION);
		Put_U32(out, block.BuildId);
		Put_U32(out, (uint32_t)w.Bytes.size());
		out.insert(out.end(), w.Bytes.begin(), w.Bytes.end());
		return(out);
	}

	inline DecodeStatus Decode_Header(
		uint8_t const * header,
		size_t size,
		uint32_t expected_build_id,
		uint32_t & out_version,
		uint32_t & out_build_id,
		uint32_t & out_payload_len)
	{
		if (!Has_Magic(header, size)) {
			return(DecodeStatus::NO_MAGIC);
		}
		if (size < HEADER_BYTES) {
			return(DecodeStatus::CORRUPT);
		}
		out_version = Get_U32(header + 4);
		out_build_id = Get_U32(header + 8);
		out_payload_len = Get_U32(header + 12);
		if (out_version != VERSION) {
			return(DecodeStatus::UNSUPPORTED_VERSION);
		}
		if (out_build_id != expected_build_id) {
			return(DecodeStatus::BUILD_MISMATCH);
		}
		if (out_payload_len > MAX_PAYLOAD_BYTES) {
			return(DecodeStatus::CORRUPT);
		}
		return(DecodeStatus::OK);
	}

	inline bool Decode_Payload(uint8_t const * payload, size_t size, uint32_t build_id, Block & out)
	{
		out = Block{};
		out.BuildId = build_id;
		AIBlock::Reader r(payload, size);

		if (!Get_I32(r, out.SessionType)
			|| !Get_I32(r, out.NumPlayers)
			|| !Get_U8(r, out.IsWDT)
			|| !Get_I32(r, out.WDTTerritory)
			|| !Get_U8(r, out.AIOnly)
			|| !Get_U8(r, out.Observe)
			|| !Get_U8(r, out.PlayerIsGDI)) {
			return(false);
		}

		if (!Get_I32(r, out.Options.ScenarioIndex)
			|| !Get_I32(r, out.Options.Credits)
			|| !Get_I32(r, out.Options.GameSpeed)
			|| !Get_I32(r, out.Options.UnitCount)
			|| !Get_I32(r, out.Options.AIPlayers)
			|| !Get_I32(r, out.Options.AIDifficulty)
			|| !Get_I32(r, out.Options.AIStyle)
			|| !Get_I32(r, out.Options.Ruleset)
			|| !Get_I32(r, out.Options.GameMode)
			|| !Get_I32(r, out.Options.TimeLimit)
			|| !Get_I32(r, out.Options.HordeSetup)
			|| !Get_I32(r, out.Options.IonStorms)
			|| !r.Get(out.Options.Flags)
			|| !Read_String(r, out.Options.ScenarioDescription, 512)) {
			return(false);
		}

		uint32_t player_count = 0;
		if (!r.Get(player_count) || player_count > 64) {
			return(false);
		}
		out.Players.resize(player_count);
		for (uint32_t i = 0; i < player_count; i++) {
			if (!Read_Seat(r, out.Players[i])) {
				return(false);
			}
		}

		uint32_t comp_count = 0;
		if (!r.Get(comp_count) || comp_count > 64) {
			return(false);
		}
		out.Computers.resize(comp_count);
		for (uint32_t i = 0; i < comp_count; i++) {
			if (!Read_Seat(r, out.Computers[i])) {
				return(false);
			}
		}

		uint32_t prof_count = 0;
		if (!r.Get(prof_count) || prof_count > 64) {
			return(false);
		}
		out.ProfileSeats.resize(prof_count);
		for (uint32_t i = 0; i < prof_count; i++) {
			ProfileSeatData & p = out.ProfileSeats[i];
			int32_t rem = 0, inf = 0, app = 0, early = 0, bias = 0;
			uint32_t expect_flags = 0;
			if (!Get_I32(r, p.HouseID)
				|| !Get_I32(r, p.Active)
				|| !r.Get(p.MatchIdLo)
				|| !r.Get(p.MatchIdHi)
				|| !Get_I32(r, p.CommanderSide)
				|| !Get_I32(r, p.CommanderIndex)
				|| !Get_I32(r, p.PlayerHouse)
				|| !Get_I32(r, p.PlayerSide)
				|| !Get_I32(r, p.HomeX)
				|| !Get_I32(r, p.HomeY)
				|| !Get_I32(r, rem)
				|| !Get_I32(r, inf)
				|| !Get_I32(r, app)
				|| !Get_I32(r, early)
				|| !Get_I32(r, bias)
				|| !r.Get(expect_flags)) {
				return(false);
			}
			p.Expect.RemembersMatches = rem;
			p.Expect.InfluencePct = inf;
			p.Expect.ExpectedApproach = app;
			p.Expect.EarlyAttackMin = early;
			p.Expect.UnitBias = bias;
			p.Expect.ExpectsRaid = (expect_flags & (1u << 0)) != 0;
			p.Expect.ExpectsAir = (expect_flags & (1u << 1)) != 0;
			p.Expect.ExpectsStealth = (expect_flags & (1u << 2)) != 0;
			p.Expect.ExpectsArtillery = (expect_flags & (1u << 3)) != 0;
			p.Expect.ExpectsEngineers = (expect_flags & (1u << 4)) != 0;
			p.Expect.ExpectsSuperweapon = (expect_flags & (1u << 5)) != 0;
		}

		return(r.At_End());
	}
}
