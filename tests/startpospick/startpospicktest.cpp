#include "startpospick.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

int Manhattan(StartPosPick::Point const & a, StartPosPick::Point const & b)
{
	return(std::abs(a.X - b.X) + std::abs(a.Y - b.Y));
}

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return(std::string());
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Test_Safe_Axis_Range(void)
{
	Check(StartPosPick::Safe_Axis_Range(5, 100, 10) == (StartPosPick::AxisRange{15, 95}), "normal map applies 10-cell margin");
	Check(StartPosPick::Safe_Axis_Range(0, 20, 10) == (StartPosPick::AxisRange{0, 19}), "20-cell map avoids inverted range");
	Check(StartPosPick::Safe_Axis_Range(3, 12, 10) == (StartPosPick::AxisRange{3, 14}), "small map clamps within extent");
	Check(StartPosPick::Safe_Axis_Range(4, 1, 10) == (StartPosPick::AxisRange{4, 4}), "1-cell map yields single valid cell");
	Check(StartPosPick::Safe_Axis_Range(4, 0, 10) == (StartPosPick::AxisRange{4, 4}), "0-cell map yields origin");
}

void Test_Farthest_And_Tie_Breaking(void)
{
	std::vector<StartPosPick::Point> waypts{{10, 10}};
	std::vector<StartPosPick::Point> const taken{{0, 0}};
	int usable = 1;
	int const wanted = 2;

	// 20 candidates: farthest is (90, 90) at index 7; candidate 15 ties distance but must NOT displace index 7.
	std::vector<StartPosPick::Point> samples;
	for (int i = 0; i < 20; ++i) {
		if (i == 7) {
			samples.push_back(StartPosPick::Point{90, 90});
		} else if (i == 15) {
			samples.push_back(StartPosPick::Point{80, 100}); // Same Manhattan distance from (10,10) = 160.
		} else {
			samples.push_back(StartPosPick::Point{15 + i, 15 + i});
		}
	}
	// Candidate 20 is even farther (200,200) and must NOT be sampled since cap is 20 candidates per start.
	samples.push_back(StartPosPick::Point{200, 200});

	std::size_t cursor = 0;
	int const added = StartPosPick::Select_Extra_Starts(
		waypts,
		usable,
		wanted,
		taken,
		[&](void) -> std::optional<StartPosPick::Point> {
			if (cursor >= samples.size()) {
				return(std::nullopt);
			}
			return(samples[cursor++]);
		},
		Manhattan);

	Check(added == 1 && usable == 2 && waypts.size() == 2, "adds exact missing start count without padding to 8");
	Check(cursor == 20, "tries exactly 20 candidates for one missing start");
	Check(waypts[1] == (StartPosPick::Point{90, 90}), "selects farthest candidate and keeps first-wins tie break");
}

void Test_Failure_Limit_And_No_Draws_When_Satisfied(void)
{
	std::vector<StartPosPick::Point> waypts{{10, 10}, {50, 50}};
	int usable = 2;
	int calls = 0;
	int const none_added = StartPosPick::Select_Extra_Starts(
		waypts,
		usable,
		2,
		{},
		[&](void) -> std::optional<StartPosPick::Point> {
			++calls;
			return(StartPosPick::Point{20, 20});
		},
		Manhattan);
	Check(none_added == 0 && calls == 0 && waypts.size() == 2, "numbered starts keep priority with zero draws");

	std::vector<StartPosPick::Point> empty_pts;
	usable = 0;
	calls = 0;
	int const failed = StartPosPick::Select_Extra_Starts(
		empty_pts,
		usable,
		4,
		{{0, 0}},
		[&](void) -> std::optional<StartPosPick::Point> {
			++calls;
			return(std::nullopt);
		},
		Manhattan);
	Check(failed == 0 && usable == 0 && empty_pts.empty(), "all-fail search adds nothing");
	Check(calls == 20, "20 failed attempts terminate search cleanly");

	// Resetting failure counter on valid candidate keeps searching until wanted is met.
	std::vector<StartPosPick::Point> partial;
	usable = 0;
	int seq = 0;
	int const got = StartPosPick::Select_Extra_Starts(
		partial,
		usable,
		2,
		{{0, 0}},
		[&](void) -> std::optional<StartPosPick::Point> {
			++seq;
			if (seq == 15 || seq == 35) {
				return(StartPosPick::Point{seq, seq});
			}
			return(std::nullopt);
		},
		Manhattan);
	Check(got == 2 && usable == 2, "valid candidates reset consecutive failure counter");
}

void Test_Source_Contracts(void)
{
	std::string const rules_h = Read_File("code/rules.h");
	std::string const rules_cpp = Read_File("code/rules.cpp");
	std::string const scen_cpp = Read_File("code/scenario.cpp");

	Check(rules_h.find("IsRankedRandomStartPositions") != std::string::npos, "RulesClass declares IsRankedRandomStartPositions");
	Check(rules_cpp.find("\"RankedRandomStartPositions\"") != std::string::npos, "RulesClass reads RankedRandomStartPositions");
	Check(scen_cpp.find("StartPosPick::Select_Extra_Starts") != std::string::npos, "scenario.cpp delegates opt-in picker to StartPosPick");
	Check(scen_cpp.find("CANDIDATES = 8") != std::string::npos, "scenario.cpp keeps legacy 8-candidate search when option is off");
}

}

int main(void)
{
	Test_Safe_Axis_Range();
	Test_Farthest_And_Tie_Breaking();
	Test_Failure_Limit_And_No_Draws_When_Satisfied();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "StartPosPickTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("StartPosPickTest PASSED\n");
	return(EXIT_SUCCESS);
}
