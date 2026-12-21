#include "beaconpolicy.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

void Test_Defaults_And_Campaign_Block(void)
{
	BeaconPolicy::Config def;
	Check(!BeaconPolicy::Is_Enabled(def, BeaconPolicy::MatchKind::Campaign), "defaults keep campaign disabled");
	Check(!BeaconPolicy::Is_Enabled(def, BeaconPolicy::MatchKind::Skirmish), "defaults keep skirmish disabled");
	Check(!BeaconPolicy::Is_Enabled(def, BeaconPolicy::MatchKind::Network), "defaults keep network disabled");

	BeaconPolicy::Config all_on = def;
	all_on.EnableNetwork = true;
	all_on.EnableSkirmish = true;
	Check(!BeaconPolicy::Is_Enabled(all_on, BeaconPolicy::MatchKind::Campaign), "campaign stays blocked even when opted in");
	Check(BeaconPolicy::Is_Enabled(all_on, BeaconPolicy::MatchKind::Skirmish), "skirmish opt-in enables beacons");
	Check(BeaconPolicy::Is_Enabled(all_on, BeaconPolicy::MatchKind::Network), "network opt-in enables beacons");

	BeaconPolicy::MissionBeaconStore store(def, BeaconPolicy::MatchKind::Network, 64, 64);
	store.Set_Owner_Active(0, true);
	BeaconPolicy::BeaconOp op{store.Mission_Epoch(), BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 10, 10, 0, "hi"};
	Check(store.Apply(op) == BeaconPolicy::OpResult::RejectedDisabled, "disabled store rejects placement");
}

void Test_Validation_And_Utf8(void)
{
	BeaconPolicy::Config cfg;
	cfg.EnableNetwork = true;
	BeaconPolicy::MissionBeaconStore store(cfg, BeaconPolicy::MatchKind::Network, 32, 32);
	store.Set_Owner_Active(0, true);
	store.Set_Owner_Active(1, true);
	uint64_t const ep = store.Mission_Epoch();

	// Forged owner, observer, coach.
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 1, 1, 1, 5, 5, 0, "x"}) == BeaconPolicy::OpResult::RejectedUnauthorized, "forged owner rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Observer, 0, 1, 1, 5, 5, 0, "x"}) == BeaconPolicy::OpResult::RejectedUnauthorized, "observer mutation rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Coach, 0, 1, 1, 5, 5, 0, "x"}) == BeaconPolicy::OpResult::RejectedUnauthorized, "coach mutation rejected");

	// Invalid cell bounds.
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, -1, 5, 0, "x"}) == BeaconPolicy::OpResult::RejectedInvalidCell, "negative X cell rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 32, 5, 0, "x"}) == BeaconPolicy::OpResult::RejectedInvalidCell, "out-of-range X cell rejected");

	// Invalid UTF-8 sequences & byte cap.
	std::string const overlong("\xC0\xAF", 2);
	std::string const surrogate("\xED\xA0\x80", 3);
	std::string const truncated("\xE2\x82", 2);
	std::string const ctrl("a\nb", 3);
	std::string const too_long(128, 'A');
	std::string const exact_127(127, 'B');
	std::string const multibyte("\xC3\xA9\xE2\x9C\x93", 5);

	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 5, 5, 0, overlong}) == BeaconPolicy::OpResult::RejectedInvalidLabel, "overlong UTF-8 rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 5, 5, 0, surrogate}) == BeaconPolicy::OpResult::RejectedInvalidLabel, "UTF-16 surrogate rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 5, 5, 0, truncated}) == BeaconPolicy::OpResult::RejectedInvalidLabel, "truncated UTF-8 rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 5, 5, 0, ctrl}) == BeaconPolicy::OpResult::RejectedInvalidLabel, "control byte rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 5, 5, 0, too_long}) == BeaconPolicy::OpResult::RejectedInvalidLabel, "128-byte label rejected");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 2, 1, 5, 5, 0, exact_127}) == BeaconPolicy::OpResult::Applied, "127-byte label accepted");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 3, 1, 6, 6, 0, multibyte}) == BeaconPolicy::OpResult::Applied, "valid multibyte UTF-8 accepted");
}

void Test_Rate_Limit_And_Caps(void)
{
	BeaconPolicy::TokenBucket bucket(4, 8);
	int accepted = 0;
	for (int i = 0; i < 10; ++i) {
		if (bucket.Consume(1000)) {
			++accepted;
		}
	}
	Check(accepted == 8, "burst capacity allows exactly 8 immediate operations");
	Check(!bucket.Consume(1249), "sub-250ms refill stays blocked");
	Check(bucket.Consume(1250), "250ms refills 1 token at 4/s");
	Check(!bucket.Consume(1000), "clock regression never grants free tokens");

	// Owner cap replaces oldest ONLY for that owner; match cap refuses without evicting other owners.
	BeaconPolicy::Config cfg;
	cfg.EnableNetwork = true;
	cfg.MaxPerOwner = 2;
	cfg.MaxPerMatch = 3;
	cfg.RatePerSecond = 100;
	cfg.BurstCapacity = 100;

	BeaconPolicy::MissionBeaconStore store(cfg, BeaconPolicy::MatchKind::Network, 64, 64);
	store.Set_Owner_Active(0, true);
	store.Set_Owner_Active(1, true);
	uint64_t const ep = store.Mission_Epoch();

	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 10, 1, 1, 1, 0, "o0-a"}) == BeaconPolicy::OpResult::Applied, "owner0 marker 10");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 11, 1, 2, 2, 0, "o0-b"}) == BeaconPolicy::OpResult::Applied, "owner0 marker 11");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 12, 1, 3, 3, 0, "o0-c"}) == BeaconPolicy::OpResult::Applied, "owner0 marker 12 evicts oldest 10");
	Check(store.Live_Count_For_Owner(0) == 2, "owner0 stays at owner cap");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 1, BeaconPolicy::ViewerRole::Player, 1, 20, 1, 4, 4, 0, "o1-a"}) == BeaconPolicy::OpResult::Applied, "owner1 marker 20 reaches match cap 3");
	Check(store.Live_Count() == 3, "match reaches cap 3");
	Check(store.Apply({ep, BeaconPolicy::OpKind::Place, 1, BeaconPolicy::ViewerRole::Player, 1, 21, 1, 5, 5, 0, "o1-b"}) == BeaconPolicy::OpResult::RejectedMatchCap, "match cap refuses new marker without evicting owner0");
	Check(store.Live_Count_For_Owner(0) == 2 && store.Live_Count_For_Owner(1) == 1, "other owner markers untouched on match cap refusal");

	auto const vis0 = store.Visible_Markers_For(BeaconPolicy::ViewerRole::Player, 0, [](int, int) { return(false); });
	Check(vis0.size() == 2 && vis0[0].MarkerId == 11 && vis0[1].MarkerId == 12, "owner0 oldest marker 10 was evicted, 11 and 12 remain");
}

void Test_Permutations_And_Audience_And_Epochs(void)
{
	BeaconPolicy::Config cfg;
	cfg.EnableNetwork = true;
	cfg.RatePerSecond = 100;
	cfg.BurstCapacity = 100;

	auto run_perm = [&](std::vector<int> const & order) -> std::string {
		BeaconPolicy::MissionBeaconStore st(cfg, BeaconPolicy::MatchKind::Network, 64, 64);
		st.Set_Owner_Active(0, true);
		uint64_t const ep = st.Mission_Epoch();
		BeaconPolicy::BeaconOp const ops[3] = {
			{ep, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 5, 1, 10, 12, 0, "initial"},
			{ep, BeaconPolicy::OpKind::Edit, 0, BeaconPolicy::ViewerRole::Player, 0, 5, 2, 10, 12, 0, "edited"},
			{ep, BeaconPolicy::OpKind::Delete, 0, BeaconPolicy::ViewerRole::Player, 0, 5, 3, 10, 12, 0, ""}
		};
		for (int idx : order) {
			st.Apply(ops[idx]);
			st.Apply(ops[idx]); // Duplicate delivery.
		}
		auto const vis = st.Visible_Markers_For(BeaconPolicy::ViewerRole::Observer, 99, [](int, int) { return(false); });
		return(vis.empty() ? "EMPTY" : vis[0].Label);
	};

	std::vector<int> perm = {0, 1, 2};
	bool all_converged = true;
	do {
		if (run_perm(perm) != "EMPTY") {
			all_converged = false;
			break;
		}
	} while (std::next_permutation(perm.begin(), perm.end()));
	Check(all_converged, "all 6 permutations with duplicates and delete-before-place converge to deleted");

	// Audience visibility and mission epoch isolation.
	BeaconPolicy::MissionBeaconStore st(cfg, BeaconPolicy::MatchKind::Network, 64, 64);
	st.Set_Owner_Active(0, true);
	st.Set_Owner_Active(1, true);
	st.Set_Owner_Active(2, true);
	uint64_t const ep1 = st.Mission_Epoch();
	st.Apply({ep1, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 1, 1, 7, 8, 0, "secret"});

	auto mutual = [](int a, int b) { return((a == 0 && b == 1) || (a == 1 && b == 0)); };
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Player, 0, mutual).size() == 1, "owner sees marker");
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Player, 1, mutual).size() == 1, "mutual ally sees marker");
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Player, 2, mutual).empty(), "enemy cannot see marker or label");
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Coach, 1, mutual).size() == 1, "coach sees allied marker");
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Coach, 2, mutual).empty(), "coach cannot see enemy marker");
	Check(st.Visible_Markers_For(BeaconPolicy::ViewerRole::Observer, 9, mutual).size() == 1, "observer sees active marker");

	st.Set_Owner_Active(0, false);
	Check(st.Live_Count() == 0, "departed or defeated owner markers are removed");

	st.Set_Owner_Active(0, true);
	st.Reset_Mission();
	Check(st.Apply({ep1, BeaconPolicy::OpKind::Place, 0, BeaconPolicy::ViewerRole::Player, 0, 2, 1, 7, 8, 0, "old"}) == BeaconPolicy::OpResult::RejectedStaleMission, "prior mission epoch rejected after reset");
}

}

int main(void)
{
	Test_Defaults_And_Campaign_Block();
	Test_Validation_And_Utf8();
	Test_Rate_Limit_And_Caps();
	Test_Permutations_And_Audience_And_Epochs();
	if (g_failures > 0) {
		std::fprintf(stderr, "BeaconPolicyTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("BeaconPolicyTest PASSED\n");
	return(EXIT_SUCCESS);
}
