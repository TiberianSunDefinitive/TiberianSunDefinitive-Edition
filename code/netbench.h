/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <string>
#include <vector>


namespace NetBench
{
	enum class ProfileId
	{
		CLEAN_LAN = 0,
		METRO_JITTER = 1,
		LOSSY_WAN = 2,
		PING_SPIKE = 3,
		BLACKOUT_AND_CUT = 4,
		CMD_WRAP_BURST = 5,
		COUNT = 6,
	};

	inline constexpr int PROFILE_COUNT = static_cast<int>(ProfileId::COUNT);

	/// Deterministic SplitMix64 PRNG using no global or C-library state.
	class SplitMix64
	{
	public:
		explicit SplitMix64(std::uint64_t seed = 0x9E3779B97F4A7C15ULL) noexcept
			: State(seed)
		{
		}

		void Seed(std::uint64_t seed) noexcept
		{
			State = seed;
		}

		std::uint64_t Next_U64(void) noexcept
		{
			State += 0x9E3779B97F4A7C15ULL;
			std::uint64_t z = State;
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
			return(z ^ (z >> 31));
		}

		std::int64_t Range(std::int64_t lo, std::int64_t hi) noexcept
		{
			if (hi <= lo) {
				return(lo);
			}
			std::uint64_t const span = static_cast<std::uint64_t>(hi - lo) + 1ULL;
			return(lo + static_cast<std::int64_t>(Next_U64() % span));
		}

		bool Chance_Permille(int permille) noexcept
		{
			if (permille <= 0) {
				return(false);
			}
			if (permille >= 1000) {
				return(true);
			}
			return(static_cast<int>(Next_U64() % 1000ULL) < permille);
		}

	private:
		std::uint64_t State;
	};

	struct LinkProfile
	{
		ProfileId Id = ProfileId::CLEAN_LAN;
		char const * Name = "";
		char const * TargetSummary = "";
		int PeerCount = 4;
		std::uint64_t DurationMs = 10000;
		int TargetFps = 60;
		bool IsInternet = false;
		int FrameSendRate = 3;
		int LatencyFudge = 0;
		int BaseOneWayMs = 5;
		int JitterMs = 2;
		int LossPermille = 0;
		int ReorderPermille = 0;
		int ReorderExtraMs = 0;
		std::uint64_t SpikeStartMs = 0;
		std::uint64_t SpikeEndMs = 0;
		int SpikeOneWayMs = 0;
		std::uint64_t BlackoutStartMs = 0;
		std::uint64_t BlackoutEndMs = 0;
		int CutPeerA = -1;
		int CutPeerB = -1;
		std::uint64_t CutAtMs = 0;
		std::uint64_t CutEndMs = 0;		// 0: the line stays cut
		bool CutOneWay = false;			// only what A sends to B is lost
		std::uint64_t MiscountAtMs = 0;	// B then expects commands of A that were never sent
		std::uint32_t InitialCommandCount = 0;
		int BurstPerSendCycle = 0;
		std::uint64_t Seed = 1;
	};

	struct ScenarioMetrics
	{
		ProfileId Id = ProfileId::CLEAN_LAN;
		std::string Name;
		std::string TargetSummary;
		bool Passed = false;
		std::uint64_t SimDurationMs = 0;
		int FramesSimulated = 0;
		int PeersTotal = 0;
		int ActivePeersEnd = 0;
		bool PeersAgree = false;
		int MinRttMs = 0;
		int AvgRttMs = 0;
		int P95RttMs = 0;
		int MaxRttMs = 0;
		std::uint64_t DatagramsSent = 0;
		std::uint64_t DatagramsDropped = 0;
		std::uint64_t DatagramsResent = 0;
		std::uint64_t BundlesSent = 0;
		std::uint64_t BundlePartsSent = 0;
		std::uint64_t PlainDatagrams = 0;
		int MaxAheadStart = 0;
		int MaxAheadPeak = 0;
		int MaxAheadEnd = 0;
		int FrameSendRate = 0;
		int StallCount = 0;
		std::uint64_t StallMs = 0;
		int VictimDropped = -1;
		std::uint64_t PacketsPassed = 0;	// by the master, for two peers whose own line is cut
		int DetoursEnd = 0;					// peers served that way when the run ends
		std::uint32_t CommandsTotal = 0;
		std::string FailureDetail;
	};

	LinkProfile Default_Profile(ProfileId id);
	char const * Profile_Name(ProfileId id);
	ScenarioMetrics Run_Scenario(LinkProfile const & profile);
	std::vector<ScenarioMetrics> Run_Matrix(int profile_filter = 0);
}
