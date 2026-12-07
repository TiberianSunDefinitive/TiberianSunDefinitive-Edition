/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "netbench.h"

#include <string>
#include <vector>


namespace DevSuite
{
	struct ContractCheckResult
	{
		std::string Category;
		std::string Name;
		int Assertions = 0;
		int Failures = 0;
		double ElapsedMs = 0.0;
		std::string Detail;

		bool Passed(void) const noexcept { return(Failures == 0); }
	};

	struct ExternalCTestResult
	{
		bool BuildTreeFound = false;
		bool Executed = false;
		bool Passed = true;
		int Total = 0;
		int PassedCount = 0;
		int FailedCount = 0;
		double ElapsedMs = 0.0;
		std::string BuildDir;
		std::string StatusLine;
		std::string OutputTail;
	};

	struct Report
	{
		bool AllPassed = false;
		int ProfileFilter = 0;
		int ContractPassed = 0;
		int ContractTotal = 0;
		int SimPassed = 0;
		int SimTotal = 0;
		double ElapsedMs = 0.0;
		std::vector<ContractCheckResult> Contracts;
		std::vector<NetBench::ScenarioMetrics> Simulations;
		ExternalCTestResult CTest;
		std::string ReportFilePath;
		std::string FormattedText;
	};

	using NowMsFn = double (*)(void * user);

	struct RunConfig
	{
		int ProfileFilter = 0;
		bool RunContracts = true;
		bool RunSimulations = true;
		bool RunExternalCTest = false;
		bool AllowExternalCTest = true;
		bool WriteReportFile = true;
		bool LogToDebug = true;
		char const * ExeDirOverride = nullptr;
		char const * ReportDirOverride = nullptr;
		char const * BuildConfigName = nullptr;
		NowMsFn NowMs = nullptr;
		void * NowMsUser = nullptr;
	};

	void Set_Cli_Request(int profile_filter, bool run_ctest);
	bool Has_Cli_Request(void);
	int Cli_Profile_Filter(void);
	bool Cli_Run_CTest(void);
	bool Parse_Profile_Token(char const * token, int & out_profile_filter, bool & out_ctest);

	std::string Find_CTest_Build_Dir(char const * exe_dir = nullptr);
	char const * Profile_Label(int profile_filter);
	std::string Format_Report(Report const & report);
	Report Run(RunConfig const & config);
}
