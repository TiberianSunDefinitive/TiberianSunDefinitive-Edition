#include "cputopo.h"

#include <cstdio>

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Add_Cores(
	CpuTopo::RawTopology & raw,
	int & next_logical,
	int phys_cores,
	int threads_per_core,
	uint8_t efficiency_class,
	int32_t l3_id,
	uint64_t l3_bytes,
	uint16_t group = 0)
{
	for (int c = 0; c < phys_cores; ++c) {
		CpuTopo::CoreInfo core;
		core.Group = group;
		core.EfficiencyClass = efficiency_class;
		core.L3Id = l3_id;
		core.L3Bytes = l3_bytes;
		for (int t = 0; t < threads_per_core; ++t) {
			CpuTopo::LogicalCpu lcpu;
			lcpu.Group = group;
			lcpu.LogicalIndex = static_cast<uint8_t>(next_logical);
			lcpu.CpuSetId = static_cast<uint32_t>(0x100u + static_cast<unsigned>(group) * 0x100u + static_cast<unsigned>(next_logical));
			core.LogicalCpus.push_back(lcpu);
			next_logical++;
		}
		raw.Cores.push_back(std::move(core));
	}
}


static CpuTopo::RawTopology Make_Uniform(int phys_cores, int threads_per_core, uint64_t l3_bytes = 32ull * 1024ull * 1024ull)
{
	CpuTopo::RawTopology raw;
	int next_logical = 0;
	Add_Cores(raw, next_logical, phys_cores, threads_per_core, 0, 0, l3_bytes);
	return(raw);
}


static void Test_Uniform_Tiers(void)
{
	// 2c/4t: serial (0 workers), small BgQuota.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(2, 2));
		CHECK(p.TotalPhysicalCores == 2);
		CHECK(p.TotalLogicalThreads == 4);
		CHECK(!p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(!p.PinBackgroundToCluster);
		CHECK(!p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 0);
		CHECK(p.FastBgPlay == 1);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 2);
	}

	// 4c/4t no-SMT: reserves 1 core for OS/audio -> 1 worker.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(4, 1));
		CHECK(p.RenderJobsWorkers == 1);
		CHECK(p.FastBgPlay == 1);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 3);
	}

	// 4c/8t SMT -> 2 workers.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(4, 2));
		CHECK(p.RenderJobsWorkers == 2);
		CHECK(p.FastBgPlay == 1);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 3);
	}

	// 6c/6t no-SMT -> 3 workers.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(6, 1));
		CHECK(p.RenderJobsWorkers == 3);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 4);
	}

	// 6c/12t SMT -> 4 workers.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(6, 2));
		CHECK(p.RenderJobsWorkers == 4);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 4);
	}

	// 8c/8t no-SMT -> 5 workers.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(8, 1));
		CHECK(p.RenderJobsWorkers == 5);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 6);
	}

	// 8c/16t uniform (e.g. 7800X3D / 9800X3D single CCD) -> 6 workers, unpinned.
	{
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(Make_Uniform(8, 2, 96ull * 1024ull * 1024ull));
		CHECK(!p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(!p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 6);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 6);
	}

	// 12c/24t and 16c/32t uniform single-L3 -> 8 workers.
	{
		CpuTopo::Plan const p12 = CpuTopo::Plan_Topology(Make_Uniform(12, 2));
		CHECK(p12.RenderJobsWorkers == 8);
		CHECK(p12.FastBgPlay == 3);
		CHECK(p12.HeavyCpuPlay == 2);
		CHECK(p12.FastBgLoad == 8);

		CpuTopo::Plan const p16 = CpuTopo::Plan_Topology(Make_Uniform(16, 2));
		CHECK(p16.RenderJobsWorkers == 8);
	}
}


static void Test_Intel_Hybrids(void)
{
	constexpr uint64_t L3_24M = 24ull * 1024ull * 1024ull;

	// Intel Alder/Raptor Lake 6P+8E with HT (6P/12t + 8E/8t, shared L3).
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 6, 2, 1, 0, L3_24M);
		Add_Cores(raw, next_logical, 8, 1, 0, 0, L3_24M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.TotalPhysicalCores == 14);
		CHECK(p.TotalLogicalThreads == 20);
		CHECK(p.PrimaryPhysicalCores == 6);
		CHECK(p.PrimaryLogicalThreads == 12);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.HasBackgroundCluster);
		CHECK(p.BackgroundIsLowerEfficiency);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.PrimaryCpuSets.size() == 12u);
		CHECK(p.BackgroundCpuSets.size() == 8u);
		CHECK(p.RenderJobsWorkers == 4);
		CHECK(p.FastBgPlay == 4);
		CHECK(p.HeavyCpuPlay == 2);
		CHECK(p.FastBgLoad == 8);
	}

	// Intel Arrow Lake 6P+8E no-HT (Core Ultra 5 245K: 6P/6t + 8E/8t).
	// Must size to 4 workers (Main + RT + 4 = 6 on 6P/6t), never 5-6.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 6, 1, 1, 0, L3_24M);
		Add_Cores(raw, next_logical, 8, 1, 0, 0, L3_24M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 6);
		CHECK(p.PrimaryLogicalThreads == 6);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.PrimaryCpuSets.size() == 6u);
		CHECK(p.RenderJobsWorkers == 4);
	}

	// Intel 8P+16E HT & Arrow Lake 8P+12E no-HT -> 6 workers on 8P.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 8, 1, 1, 0, 30ull * 1024ull * 1024ull);
		Add_Cores(raw, next_logical, 12, 1, 0, 0, 30ull * 1024ull * 1024ull);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 8);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 6);
	}

	// Mobile Intel 2P+8E guardrail: P_phys < 4 -> unpinned primary, capped to min(P_phys, 2) = 2 (NOT 8!).
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 2, 2, 1, 0, 12ull * 1024ull * 1024ull);
		Add_Cores(raw, next_logical, 8, 1, 0, 0, 12ull * 1024ull * 1024ull);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 2);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 2);
	}

	// Mobile 4P+8E & Lunar Lake 4P+4LPE: P_phys == 4 -> pinned to 4P, 2 workers.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 4, 1, 1, 0, 12ull * 1024ull * 1024ull);
		Add_Cores(raw, next_logical, 4, 1, 0, -1, 0ull);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 4);
		CHECK(p.BackgroundPhysicalCores == 4);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 2);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
	}

	// 3-tier Meteor Lake (6P + 8E L3-backed + 2 LP-E L3-less): background prefers the 8 L3-backed E-cores.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 6, 2, 2, 0, L3_24M);
		Add_Cores(raw, next_logical, 8, 1, 1, 0, L3_24M);
		Add_Cores(raw, next_logical, 2, 1, 0, -1, 0ull);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 6);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.BackgroundCpuSets.size() == 8u);
		CHECK(p.RenderJobsWorkers == 4);
	}
}


static void Test_Amd_MultiCcd_And_Hybrid(void)
{
	constexpr uint64_t L3_96M = 96ull * 1024ull * 1024ull;
	constexpr uint64_t L3_32M = 32ull * 1024ull * 1024ull;
	constexpr uint64_t L3_16M = 16ull * 1024ull * 1024ull;
	constexpr uint64_t L3_8M = 8ull * 1024ull * 1024ull;

	// AMD 7900X3D (6c/12t 96MB V-Cache + 6c/12t 32MB): 4 workers on 6c CCD0, no EcoQoS.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 6, 2, 0, 0, L3_96M);
		Add_Cores(raw, next_logical, 6, 2, 0, 1, L3_32M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 6);
		CHECK(p.BackgroundPhysicalCores == 6);
		CHECK(p.HasBackgroundCluster);
		CHECK(!p.BackgroundIsLowerEfficiency);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(!p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 4);
		CHECK(p.FastBgPlay == 3);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.FastBgLoad == 8);
	}

	// AMD 7950X3D / 9950X3D (8c/16t 96MB + 8c/16t 32MB), including reversed enumeration order!
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 8, 2, 0, 0, L3_32M);	// CCD0 standard
		Add_Cores(raw, next_logical, 8, 2, 0, 1, L3_96M);	// CCD1 V-Cache (must be selected as Primary!)

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 8);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(!p.AllowPlayEcoQos);
		CHECK(p.PrimaryCpuSets.size() == 16u);
		CHECK(p.PrimaryCpuSets[0] == 0x110u);	// Logical index 16..31 (the 96MB CCD)
		CHECK(p.RenderJobsWorkers == 6);
		CHECK(p.FastBgPlay == 4);
		CHECK(p.HeavyCpuPlay == 2);
		CHECK(p.FastBgLoad == 8);
	}

	// AMD 7950X3D with SMT OFF (8c/8t + 8c/8t): old found.size() >= 12 bug must NOT disable pinning!
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 8, 1, 0, 0, L3_96M);
		Add_Cores(raw, next_logical, 8, 1, 0, 1, L3_32M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 8);
		CHECK(p.PrimaryCpuSets.size() == 8u);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.RenderJobsWorkers == 6);
	}

	// Dual-CCD non-X3D Ryzen 9 (7950X / 9950X: two equal 32MB L3 domains): pins frame threads to CCD0, bg to CCD1.
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 8, 2, 0, 0, L3_32M);
		Add_Cores(raw, next_logical, 8, 2, 0, 1, L3_32M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 8);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.PinBackgroundToCluster);
		CHECK(!p.AllowPlayEcoQos);
		CHECK(p.PrimaryCpuSets[0] == 0x100u);
		CHECK(p.BackgroundCpuSets[0] == 0x110u);
		CHECK(p.RenderJobsWorkers == 6);
	}

	// AMD Strix Point (4c/8t Zen5 16MB Eff=1 + 8c/16t Zen5c 8MB Eff=0).
	{
		CpuTopo::RawTopology raw;
		int next_logical = 0;
		Add_Cores(raw, next_logical, 4, 2, 1, 0, L3_16M);
		Add_Cores(raw, next_logical, 8, 2, 0, 1, L3_8M);

		CpuTopo::Plan const p = CpuTopo::Plan_Topology(raw);
		CHECK(p.PrimaryPhysicalCores == 4);
		CHECK(p.BackgroundPhysicalCores == 8);
		CHECK(p.PinPrimaryToCluster);
		CHECK(p.AllowPlayEcoQos);
		CHECK(p.RenderJobsWorkers == 2);
	}
}


static void Test_Affinity_Subsetting_And_Options(void)
{
	// Full 7950X3D: logical 0..15 on CCD0 (96MB), logical 16..31 on CCD1 (32MB).
	CpuTopo::RawTopology full;
	int next_logical = 0;
	Add_Cores(full, next_logical, 8, 2, 0, 0, 96ull * 1024ull * 1024ull);
	Add_Cores(full, next_logical, 8, 2, 0, 1, 32ull * 1024ull * 1024ull);

	// Pin process to 6 physical cores on CCD1 (logical 16..27 -> 12 bits).
	{
		uint64_t const mask_6c_ccd1 = ((uint64_t(1) << 12) - 1u) << 16;
		CpuTopo::RawTopology const sub = CpuTopo::Filter_By_Affinity(full, { CpuTopo::GroupMask{ 0, mask_6c_ccd1 } });
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(sub);
		CHECK(p.TotalPhysicalCores == 6);
		CHECK(p.TotalLogicalThreads == 12);
		CHECK(!p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(p.RenderJobsWorkers == 4);
		CHECK(p.FastBgPlay == 2);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.PsoAheadWorkers == 3);
	}

	// Pin process to 4 physical cores on CCD1 (logical 16..23 -> 8 bits).
	{
		uint64_t const mask_4c_ccd1 = ((uint64_t(1) << 8) - 1u) << 16;
		CpuTopo::RawTopology const sub = CpuTopo::Filter_By_Affinity(full, { CpuTopo::GroupMask{ 0, mask_4c_ccd1 } });
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(sub);
		CHECK(p.TotalPhysicalCores == 4);
		CHECK(p.TotalLogicalThreads == 8);
		CHECK(!p.HasBackgroundCluster);
		CHECK(p.RenderJobsWorkers == 2);
		CHECK(p.FastBgPlay == 1);
		CHECK(p.HeavyCpuPlay == 1);
		CHECK(p.PsoAheadWorkers == 2);
	}

	// Pin to 1 logical thread per core across 4 CCD1 cores (even bits 16,18,20,22 -> 4c/4t no-SMT).
	{
		uint64_t const mask_4c_nosmt = (uint64_t(1) << 16) | (uint64_t(1) << 18) | (uint64_t(1) << 20) | (uint64_t(1) << 22);
		CpuTopo::RawTopology const sub = CpuTopo::Filter_By_Affinity(full, { CpuTopo::GroupMask{ 0, mask_4c_nosmt } });
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(sub);
		CHECK(p.TotalPhysicalCores == 4);
		CHECK(p.TotalLogicalThreads == 4);
		CHECK(p.RenderJobsWorkers == 1);
	}

	// Escape hatches: CacheCores=no merges dual-CCD; HybridCores=no merges Intel P+E and disables EcoQoS.
	{
		CpuTopo::PlanOptions opts;
		opts.UseCacheCores = false;
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(full, opts);
		CHECK(!p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(p.RenderJobsWorkers == 8);
	}

	{
		CpuTopo::RawTopology intel;
		int idx = 0;
		Add_Cores(intel, idx, 6, 2, 1, 0, 24ull * 1024ull * 1024ull);
		Add_Cores(intel, idx, 8, 1, 0, 0, 24ull * 1024ull * 1024ull);

		CpuTopo::PlanOptions opts;
		opts.UseHybridCores = false;
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(intel, opts);
		CHECK(!p.HasBackgroundCluster);
		CHECK(!p.PinPrimaryToCluster);
		CHECK(!p.AllowPlayEcoQos);
	}

	// Multi-group affinity filtering (>64t systems).
	{
		CpuTopo::RawTopology multi;
		int idx0 = 0;
		int idx1 = 0;
		Add_Cores(multi, idx0, 8, 2, 0, 0, 32ull * 1024ull * 1024ull, 0);
		Add_Cores(multi, idx1, 8, 2, 0, 1, 32ull * 1024ull * 1024ull, 1);

		CpuTopo::RawTopology const sub = CpuTopo::Filter_By_Affinity(multi, { CpuTopo::GroupMask{ 1, 0xFFu } });
		CpuTopo::Plan const p = CpuTopo::Plan_Topology(sub);
		CHECK(p.TotalPhysicalCores == 4);
		CHECK(p.TotalLogicalThreads == 8);
		CHECK(p.RenderJobsWorkers == 2);
	}
}


static void Test_Fallback_And_Live_Detect(void)
{
	CpuTopo::RawTopology empty;
	empty.FallbackLogicalThreads = 12;
	CpuTopo::Plan const fallback = CpuTopo::Plan_Topology(empty);
	CHECK(fallback.TotalPhysicalCores == 6);
	CHECK(fallback.TotalLogicalThreads == 12);
	CHECK(fallback.RenderJobsWorkers == 4);

	CpuTopo::RawTopology const live_raw = CpuTopo::Detect_Raw();
	CpuTopo::Plan const live_plan = CpuTopo::Current();
	CHECK(live_plan.TotalPhysicalCores >= 1);
	CHECK(live_plan.TotalLogicalThreads >= live_plan.TotalPhysicalCores);
	CHECK(live_plan.RenderJobsWorkers >= 0 && live_plan.RenderJobsWorkers <= 8);
	CHECK(live_plan.FastBgPlay >= 1);
	CHECK(live_plan.HeavyCpuPlay >= 1);
	CHECK(live_plan.AsyncDecodeWorkers >= 2);
	(void)live_raw;
}


int main(void)
{
	Test_Uniform_Tiers();
	Test_Intel_Hybrids();
	Test_Amd_MultiCcd_And_Hybrid();
	Test_Affinity_Subsetting_And_Options();
	Test_Fallback_And_Live_Detect();
	if (_Failures == 0) {
		std::printf("cputopo: all checks passed\n");
	}
	return(_Failures == 0 ? 0 : 1);
}
