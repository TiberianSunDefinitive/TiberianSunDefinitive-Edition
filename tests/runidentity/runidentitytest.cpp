#include "always.h"

#include "runidentity.h"
#include "savever.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <comdef.h>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}


// Writes a save's information block into a storage in memory and reads it back.
bool Travels(char const * run_id, SaveVersionInfo & back)
{
	SaveVersionInfo info;
	info.Set_Scenario_Description("Description");
	info.Set_Player_House("GDI");
	info.Set_Internal_Version(0x265);
	info.Set_Campaign_Number(3);
	info.Set_Run_ID(run_id);

	ILockBytesPtr bytes;
	IStoragePtr storage;
	return(SUCCEEDED(CreateILockBytesOnHGlobal(NULL, TRUE, &bytes))
		&& SUCCEEDED(StgCreateDocfileOnILockBytes(bytes, STGM_CREATE|STGM_READWRITE|STGM_SHARE_EXCLUSIVE, 0, &storage))
		&& SUCCEEDED(info.Save(storage)) && SUCCEEDED(back.Load(storage)));
}

}

int main()
{
	RunIdentity::Id zero{};
	Check(!zero.Is_Valid(), "default id is invalid");
	Check(RunIdentity::Format(zero).empty(), "invalid id formats empty");

	RunIdentity::Id const sample{0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};
	std::string const hex = RunIdentity::Format(sample);
	Check(hex == "0123456789ABCDEFFEDCBA9876543210", "format outputs uppercase 32-hex");

	RunIdentity::Id parsed{};
	Check(RunIdentity::Parse(hex.c_str(), parsed) && parsed == sample, "uppercase hex round-trips");
	Check(RunIdentity::Parse("0123456789abcdeffedcba9876543210", parsed) && parsed == sample, "lowercase hex parses identically");
	Check(!RunIdentity::Parse("00000000000000000000000000000000", parsed), "all-zero hex rejected");
	Check(!RunIdentity::Parse("0123456789ABCDEFFEDCBA987654321", parsed), "31-char hex rejected");
	Check(!RunIdentity::Parse("0123456789ABCDEFFEDCBA98765432100", parsed), "33-char hex rejected");
	Check(!RunIdentity::Parse("0123456789ABCDEFGEDCBA9876543210", parsed), "non-hex character rejected");
	Check(!RunIdentity::Parse(" 0123456789ABCDEFFEDCBA9876543210", parsed), "leading space rejected");
	Check(!RunIdentity::Parse("0123456789ABCDEFFEDCBA9876543210 ", parsed), "trailing space rejected");
	Check(!RunIdentity::Parse(nullptr, parsed), "null rejected");

	Check(RunIdentity::Classify(false, "anything", parsed) == RunIdentity::ParseState::Missing, "absent flag classifies Missing");
	Check(RunIdentity::Classify(true, "", parsed) == RunIdentity::ParseState::Missing, "empty string classifies Missing");
	Check(RunIdentity::Classify(true, "bad", parsed) == RunIdentity::ParseState::Malformed, "invalid string classifies Malformed");
	Check(RunIdentity::Classify(true, hex.c_str(), parsed) == RunIdentity::ParseState::Valid && parsed == sample, "valid string classifies Valid");

	RunIdentity::Id const other{0xAAAAAAAAAAAAAAA1ULL, 0xBBBBBBBBBBBBBBB2ULL};
	RunIdentity::Id const fresh{0xCCCCCCCCCCCCCCC3ULL, 0xDDDDDDDDDDDDDDD4ULL};

	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::InGame, sample, RunIdentity::ParseState::Valid, sample) == RunIdentity::Decision::AllowRestoreSaveId, "in-game matching id allowed");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::InGame, sample, RunIdentity::ParseState::Valid, other) == RunIdentity::Decision::RejectMismatch, "in-game mismatched id rejected");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::InGame, sample, RunIdentity::ParseState::Missing, zero) == RunIdentity::Decision::RejectMissingInGame, "in-game missing id rejected");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::InGame, zero, RunIdentity::ParseState::Missing, zero) == RunIdentity::Decision::RejectMissingInGame, "in-game missing id never matches missing active");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::InGame, sample, RunIdentity::ParseState::Malformed, zero) == RunIdentity::Decision::RejectMalformed, "in-game malformed id rejected");

	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::MainMenu, zero, RunIdentity::ParseState::Valid, sample) == RunIdentity::Decision::AllowRestoreSaveId, "menu valid id restores save id");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::MainMenu, zero, RunIdentity::ParseState::Missing, zero) == RunIdentity::Decision::AllowStartFreshId, "menu missing id starts fresh run");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::MainMenu, zero, RunIdentity::ParseState::Malformed, zero) == RunIdentity::Decision::RejectMalformed, "menu malformed id rejected");

	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::Multiplayer, zero, RunIdentity::ParseState::Valid, sample) == RunIdentity::Decision::AllowRestoreSaveId, "multiplayer valid id allowed");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::Multiplayer, zero, RunIdentity::ParseState::Missing, zero) == RunIdentity::Decision::AllowStartFreshId, "multiplayer missing id allowed");
	Check(RunIdentity::Evaluate_Load(RunIdentity::LoadContext::Multiplayer, zero, RunIdentity::ParseState::Malformed, zero) == RunIdentity::Decision::RejectMalformed, "multiplayer malformed id rejected");

	Check(RunIdentity::Next_Run_Id(sample, RunIdentity::Decision::RejectMismatch, other, fresh) == sample, "rejected load preserves active run id");
	Check(RunIdentity::Next_Run_Id(zero, RunIdentity::Decision::AllowStartFreshId, zero, fresh) == fresh, "fresh legacy load installs new id");
	Check(RunIdentity::Next_Run_Id(sample, RunIdentity::Decision::AllowRestoreSaveId, other, fresh) == other, "restore installs save id");

	std::set<std::string> seen;
	bool all_valid = true;
	for (uint64_t i = 1; i <= 1000; ++i) {
		RunIdentity::Id const gen = RunIdentity::Generate_Id(i * 17ULL, i * 1000003ULL);
		if (!gen.Is_Valid()) {
			all_valid = false;
		}
		seen.insert(RunIdentity::Format(gen));
	}
	Check(all_valid && seen.size() == 1000, "1000 generated ids are valid and unique");

	SaveVersionInfo with;
	Check(Travels(hex.c_str(), with) && with.Has_Run_ID() && hex == with.Get_Run_ID(), "a saved game keeps its run id");
	Check(with.Get_Internal_Version() == 0x265 && with.Get_Campaign_Number() == 3 && std::strcmp(with.Get_Player_House(), "GDI") == 0, "and the rest of its information");
	SaveVersionInfo without;
	Check(Travels("", without) && RunIdentity::Classify(without.Has_Run_ID(), without.Get_Run_ID(), parsed) == RunIdentity::ParseState::Missing, "a save without a run id reads back without one");

	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
