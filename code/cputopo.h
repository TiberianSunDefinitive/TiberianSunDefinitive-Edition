/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Processor topology discovery and core-tier worker sizing.
// Intersects Windows logical-processor, L3 cache, and CPU-set topology with the
// process affinity mask, clusters physical cores by (EfficiencyClass, L3), and
// derives frame-critical (Primary) vs background (Background) placement and
// concurrency limits without oversubscribing hybrid or dual-CCD processors.

#pragma once

#include <cstdint>
#include <vector>


namespace CpuTopo {

struct GroupMask {
	uint16_t Group = 0;
	uint64_t Mask = 0;
};

struct LogicalCpu {
	uint16_t Group = 0;
	uint8_t LogicalIndex = 0;
	uint32_t CpuSetId = 0;
};

struct CoreInfo {
	uint16_t Group = 0;
	uint8_t EfficiencyClass = 0;
	int32_t L3Id = -1;					// -1 when the core has no L3 cache (e.g. SoC LP-E).
	uint64_t L3Bytes = 0;
	std::vector<LogicalCpu> LogicalCpus;
};

struct RawTopology {
	std::vector<CoreInfo> Cores;
	int FallbackLogicalThreads = 0;		// Used only when Cores is empty.
};

struct PlanOptions {
	bool UseCacheCores = true;			// Cluster by L3 domain (dual-CCD X3D / Ryzen 9).
	bool UseHybridCores = true;			// Cluster by EfficiencyClass (Intel P+E / AMD Zen+Zenc).
};

struct Plan {
	int TotalPhysicalCores = 1;
	int TotalLogicalThreads = 1;
	int PrimaryPhysicalCores = 1;
	int PrimaryLogicalThreads = 1;
	int BackgroundPhysicalCores = 0;
	int BackgroundLogicalThreads = 0;

	bool HasBackgroundCluster = false;
	bool BackgroundIsLowerEfficiency = false;
	bool PinPrimaryToCluster = false;	// True when B exists and PrimaryPhysicalCores >= 4.
	bool PinBackgroundToCluster = false;
	bool AllowPlayEcoQos = false;		// Win11 EcoQoS during Active Play only on lower-EfficiencyClass B cores.

	std::vector<uint32_t> PrimaryCpuSets;
	std::vector<uint32_t> BackgroundCpuSets;

	int RenderJobsWorkers = 0;

	int FastBgPlay = 1;
	int HeavyCpuPlay = 1;
	int FastBgLoad = 2;
	int HeavyCpuLoad = 2;

	int ReadAheadWorkers = 1;
	int TcSpriteWorkers = 1;
	int SignSheetPlayWorkers = 1;
	int SignSheetLoadWorkers = 2;
	int PsoAheadWorkers = 1;
	int AsyncDecodeWorkers = 2;
};

// Pure helpers exposed for deterministic unit testing.
RawTopology Filter_By_Affinity(RawTopology const & system, std::vector<GroupMask> const & allowed_masks);
Plan Plan_Topology(RawTopology const & raw, PlanOptions const & options = PlanOptions());

// Queries live OS topology intersected with the current process affinity mask.
RawTopology Detect_Raw(void);

// Sets global options (called once during startup from RenderPrep::Configure) and returns the active plan.
void Set_Options(PlanOptions const & options);
Plan Current(void);

// Thread placement and OS metadata helpers (no-op off Windows or when cluster pinning is inactive).
bool Apply_Primary_Cpu_Sets(void);
bool Apply_Background_Cpu_Sets(void);
bool Clear_Cpu_Sets(void);
bool Set_Thread_Eco_Qos(bool enabled);
void Set_Thread_Name(wchar_t const * name);
void Set_Thread_Stack_Guarantee(uint32_t bytes = 64u * 1024u);

}	// namespace CpuTopo
