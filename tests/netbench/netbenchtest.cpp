/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "devsuite.h"
#include "mpload.h"
#include "netbench.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>


namespace
{
	int Failures = 0;


	void Check(bool cond, char const * msg)
	{
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++Failures;
		}
	}


	double Test_Now_Ms(void * user)
	{
		(void)user;
		return(static_cast<double>(Monotonic_Milliseconds()));
	}


	NetBench::ScenarioMetrics const * Find_Sim(
		std::vector<NetBench::ScenarioMetrics> const & sims,
		NetBench::ProfileId id)
	{
		for (auto const & sim : sims) {
			if (sim.Id == id) {
				return(&sim);
			}
		}
		return(nullptr);
	}


	void Test_Determinism(void)
	{
		NetBench::LinkProfile profile = NetBench::Default_Profile(NetBench::ProfileId::LOSSY_WAN);
		NetBench::ScenarioMetrics const a = NetBench::Run_Scenario(profile);
		NetBench::ScenarioMetrics const b = NetBench::Run_Scenario(profile);

		Check(a.Passed && b.Passed, "determinism baseline passed");
		Check(a.FramesSimulated == b.FramesSimulated, "determinism FramesSimulated");
		Check(a.MinRttMs == b.MinRttMs && a.AvgRttMs == b.AvgRttMs && a.P95RttMs == b.P95RttMs && a.MaxRttMs == b.MaxRttMs,
			"determinism RTT metrics");
		Check(a.DatagramsSent == b.DatagramsSent && a.DatagramsDropped == b.DatagramsDropped && a.DatagramsResent == b.DatagramsResent,
			"determinism datagram counters");
		Check(a.BundlesSent == b.BundlesSent && a.BundlePartsSent == b.BundlePartsSent && a.PlainDatagrams == b.PlainDatagrams,
			"determinism bundle counters");
		Check(a.MaxAheadPeak == b.MaxAheadPeak && a.MaxAheadEnd == b.MaxAheadEnd && a.StallCount == b.StallCount && a.StallMs == b.StallMs,
			"determinism adaptive delay and stalls");
	}


	// Three or four peers; the master, peer 0, hears everybody.
	NetBench::LinkProfile Cut_Line(char const * name, int peers, std::uint64_t duration_ms)
	{
		NetBench::LinkProfile profile = NetBench::Default_Profile(NetBench::ProfileId::METRO_JITTER);
		profile.Id = NetBench::ProfileId::COUNT;
		profile.Name = name;
		profile.PeerCount = peers;
		profile.DurationMs = duration_ms;
		profile.CutPeerA = 1;
		profile.CutPeerB = 2;
		profile.CutAtMs = 3000;
		return(profile);
	}


	void Test_Cut_Line(void)
	{
		NetBench::ScenarioMetrics const cut = NetBench::Run_Scenario(Cut_Line("CUT_1_2", 3, 20000));
		Check(cut.Passed && cut.PeersAgree && cut.VictimDropped == -1 && cut.ActivePeersEnd == 3, "a cut line between two guests removes nobody");
		Check(cut.PacketsPassed > 100 && cut.DetoursEnd == 2, "the master passes their packets on while the line stays cut");
		Check(cut.FramesSimulated > 600, "and the match goes on");

		// The other direction fails later: nothing that is sent on it is acknowledged, until the line is full.
		NetBench::LinkProfile one_way = Cut_Line("CUT_1_TO_2", 4, 60000);
		one_way.CutOneWay = true;
		NetBench::ScenarioMetrics const half = NetBench::Run_Scenario(one_way);
		Check(half.Passed && half.PeersAgree && half.VictimDropped == -1 && half.ActivePeersEnd == 4 && half.DetoursEnd == 2, "a line cut in one direction removes nobody either");

		NetBench::LinkProfile healed = Cut_Line("CUT_AND_HEALED", 3, 70000);
		healed.CutEndMs = 15000;
		NetBench::ScenarioMetrics const back = NetBench::Run_Scenario(healed);
		Check(back.Passed && back.PeersAgree && back.VictimDropped == -1 && back.PacketsPassed > 100, "a line that heals removes nobody");
		Check(back.DetoursEnd == 0, "and carries the two players' packets itself again");

		NetBench::LinkProfile rough = Cut_Line("CUT_WITH_LOSS", 4, 30000);
		rough.LossPermille = 80;
		rough.ReorderPermille = 50;
		rough.InitialCommandCount = 65500;
		NetBench::ScenarioMetrics const lossy = NetBench::Run_Scenario(rough);
		Check(lossy.Passed && lossy.PeersAgree && lossy.VictimDropped == -1 && lossy.ActivePeersEnd == 4, "nor does it with loss and counts that wrap");

		// Eighteen orders in every send period while the line breaks; what is missing comes in packets of many.
		NetBench::LinkProfile busy = Cut_Line("CUT_WITH_ORDERS", 3, 30000);
		busy.CutAtMs = 1500;
		busy.BurstPerSendCycle = 18;
		NetBench::ScenarioMetrics const orders = NetBench::Run_Scenario(busy);
		Check(orders.Passed && orders.PeersAgree && orders.VictimDropped == -1 && orders.ActivePeersEnd == 3 && orders.CommandsTotal > 1400,
			"a line cut in the middle of many commands removes nobody and loses none of them");
		Check(orders.FramesSimulated > 1200, "and the match goes on from there");

		NetBench::LinkProfile wrong = Cut_Line("WRONG_COUNT", 3, 20000);
		wrong.CutAtMs = 0;
		wrong.MiscountAtMs = 3000;
		NetBench::ScenarioMetrics const counted = NetBench::Run_Scenario(wrong);
		Check(counted.Passed && counted.PeersAgree && counted.VictimDropped == -1 && counted.FramesSimulated > 600, "commands that were never sent are waited for only until the master's copy comes");
	}


	void Test_Cli_Parser(void)
	{
		int profile = -1;
		bool ctest = true;

		Check(DevSuite::Parse_Profile_Token("ALL", profile, ctest) && profile == 0 && !ctest, "parse ALL");
		Check(DevSuite::Parse_Profile_Token("3", profile, ctest) && profile == 3 && !ctest, "parse 3");
		Check(DevSuite::Parse_Profile_Token("lossy_wan", profile, ctest) && profile == 3 && !ctest, "parse lossy_wan");
		Check(DevSuite::Parse_Profile_Token("BLACKOUT_AND_CUT", profile, ctest) && profile == 5 && !ctest, "parse BLACKOUT_AND_CUT");
		Check(DevSuite::Parse_Profile_Token("CMD_WRAP_BURST", profile, ctest) && profile == 6 && !ctest, "parse CMD_WRAP_BURST");
		Check(DevSuite::Parse_Profile_Token("ctest", profile, ctest) && profile == 0 && ctest, "parse ctest");
		Check(!DevSuite::Parse_Profile_Token("not_a_profile", profile, ctest), "reject invalid profile token");
	}
}


int main(void)
{
	std::filesystem::path const temp_dir =
		std::filesystem::temp_directory_path() /
		("opents_netbench_" + std::to_string(GetCurrentProcessId()));
	std::error_code ec;
	std::filesystem::remove_all(temp_dir, ec);
	std::filesystem::create_directories(temp_dir, ec);
	std::string const temp_dir_str = temp_dir.string();

	struct ProgressTracker {
		int Calls = 0;
		int FinishedItems = 0;
		int LastCompleted = 0;
		int LastTotal = 0;
		bool SawContracts = false;
		bool SawSims = false;
		bool SawFinalizing = false;
	} tracker;

	DevSuite::RunConfig cfg;
	cfg.ProfileFilter = 0;
	cfg.RunContracts = true;
	cfg.RunSimulations = true;
	cfg.RunExternalCTest = false;
	cfg.AllowExternalCTest = false;
	cfg.WriteReportFile = true;
	cfg.LogToDebug = false;
	cfg.ReportDirOverride = temp_dir_str.c_str();
	cfg.NowMs = Test_Now_Ms;
	cfg.NowMsUser = nullptr;
	cfg.OnProgress = [](DevSuite::ProgressInfo const & info, void * user) {
		auto * t = static_cast<ProgressTracker *>(user);
		t->Calls++;
		if (info.ItemFinished) t->FinishedItems++;
		t->LastCompleted = info.CompletedSteps;
		t->LastTotal = info.TotalSteps;
		if (info.Stage != nullptr) {
			if (std::string(info.Stage) == "CONTRACTS") t->SawContracts = true;
			else if (std::string(info.Stage) == "NET/PING SIM") t->SawSims = true;
			else if (std::string(info.Stage) == "FINALIZING") t->SawFinalizing = true;
		}
	};
	cfg.ProgressUser = &tracker;

	DevSuite::Report const report = DevSuite::Run(cfg);
	std::fwrite(report.FormattedText.data(), 1, report.FormattedText.size(), stdout);

	Check(report.AllPassed, "DevSuite::Run overall pass");
	Check(tracker.SawContracts && tracker.SawSims && tracker.SawFinalizing, "DevSuite progress stages reported");
	Check(tracker.FinishedItems == 32 + NetBench::PROFILE_COUNT && tracker.LastCompleted == tracker.LastTotal && tracker.LastTotal == 32 + NetBench::PROFILE_COUNT,
		"DevSuite progress step counts match completed contracts + sims");
	Check(report.ContractTotal == 32 && report.ContractPassed == report.ContractTotal, "all 32 contract checks passed");
	{
		int vfx = 0, wx = 0, dens = 0, mov = 0, net = 0;
		for (auto const & c : report.Contracts) {
			if (!c.Passed()) continue;
			if (c.Category == "LIGHT/VFX") vfx++;
			else if (c.Category == "WEATHER") wx++;
			else if (c.Category == "DENSITY") dens++;
			else if (c.Category == "MOVEMENT") mov++;
			else if (c.Category == "NET/SYNC") net++;
		}
		Check(vfx == 7 && wx == 5 && dens == 3 && mov == 2 && net == 15, "all 5 suite categories covered");
	}
	Check(report.SimTotal == NetBench::PROFILE_COUNT && report.SimPassed == NetBench::PROFILE_COUNT, "all 6 NetBench scenarios passed");
	Check(!report.CTest.Executed, "CTest must not run inside NetBenchTest");

	auto const * lan = Find_Sim(report.Simulations, NetBench::ProfileId::CLEAN_LAN);
	auto const * metro = Find_Sim(report.Simulations, NetBench::ProfileId::METRO_JITTER);
	auto const * wan = Find_Sim(report.Simulations, NetBench::ProfileId::LOSSY_WAN);
	auto const * spike = Find_Sim(report.Simulations, NetBench::ProfileId::PING_SPIKE);
	auto const * cut = Find_Sim(report.Simulations, NetBench::ProfileId::BLACKOUT_AND_CUT);
	auto const * wrap = Find_Sim(report.Simulations, NetBench::ProfileId::CMD_WRAP_BURST);

	Check(lan != nullptr && lan->Passed && lan->PeersAgree && lan->DatagramsDropped == 0 && lan->StallCount == 0,
		"CLEAN_LAN invariants");
	Check(metro != nullptr && metro->Passed && metro->PeersAgree && metro->AvgRttMs >= 30,
		"METRO_JITTER invariants");
	Check(wan != nullptr && wan->Passed && wan->PeersAgree && wan->DatagramsDropped > 0 && wan->DatagramsResent > 0 && wan->AvgRttMs >= 80,
		"LOSSY_WAN invariants");
	Check(spike != nullptr && spike->Passed && spike->PeersAgree && spike->MaxAheadPeak > spike->MaxAheadStart && spike->MaxAheadEnd < spike->MaxAheadPeak,
		"PING_SPIKE escalation and decay invariants");
	Check(cut != nullptr && cut->Passed && cut->PeersAgree && cut->VictimDropped == 1 && cut->ActivePeersEnd == 2 && cut->StallMs >= 800,
		"BLACKOUT_AND_CUT consensus drop invariants");
	Check(wrap != nullptr && wrap->Passed && wrap->PeersAgree && wrap->CommandsTotal >= 65600 && wrap->BundlesSent > 0 && wrap->BundlePartsSent > wrap->BundlesSent,
		"CMD_WRAP_BURST 16-bit wrap and multi-part bundle invariants");

	Check(!report.ReportFilePath.empty() && std::filesystem::exists(report.ReportFilePath, ec),
		"DEVBENCH_REPORT.TXT file written");
	{
		std::ifstream in(report.ReportFilePath, std::ios::binary);
		std::ostringstream oss;
		oss << in.rdbuf();
		std::string const disk_text = oss.str();
		Check(disk_text.find("Contract Checks") != std::string::npos, "report contains Contract Checks");
		Check(disk_text.find("Net/Ping Simulation Metrics") != std::string::npos, "report contains Net/Ping Simulation Metrics");
		Check(disk_text.find("CMD_WRAP_BURST") != std::string::npos, "report contains CMD_WRAP_BURST");
	}

	DevSuite::RunConfig single_cfg;
	single_cfg.ProfileFilter = static_cast<int>(NetBench::ProfileId::LOSSY_WAN) + 1;
	single_cfg.RunContracts = false;
	single_cfg.RunSimulations = true;
	single_cfg.AllowExternalCTest = false;
	single_cfg.WriteReportFile = false;
	single_cfg.LogToDebug = false;
	DevSuite::Report const single = DevSuite::Run(single_cfg);
	Check(single.AllPassed && single.SimTotal == 1 && single.Simulations.size() == 1 &&
		single.Simulations[0].Id == NetBench::ProfileId::LOSSY_WAN,
		"single profile filter selects LOSSY_WAN only");

	Test_Determinism();
	Test_Cut_Line();
	Test_Cli_Parser();

	std::filesystem::remove_all(temp_dir, ec);

	if (Failures > 0) {
		std::fprintf(stderr, "NetBenchTest: %d check(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("NetBenchTest: all checks passed\n");
	return(0);
}
