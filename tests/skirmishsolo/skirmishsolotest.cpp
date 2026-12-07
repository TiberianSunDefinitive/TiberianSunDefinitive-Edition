#include "shellscreen.h"

#include <cstdio>

namespace {

SkirmishStartRules::TeamCheckInput Base_Input(void)
{
	SkirmishStartRules::TeamCheckInput in = {};
	in.Observing = false;
	in.TotalPlayers = 1;
	in.MinPlayers = 2;
	in.MaxPlayers = 8;
	in.MapMaxPlayers = 0;
	in.MapPlayerCount = 2;
	in.MapOfferedByMode = true;
	in.FixedTeams = false;
	in.AnyUnassignedTeam = false;
	in.TeamMaskExcludingNone = 0;
	in.ModeNameUpper = "BATTLE";
	return(in);
}

} // namespace

int main(void)
{
	// 1. Solo play (0 AI opponents) allowed when !Observing even if mode.MinPlayers == 2.
	{
		auto in = Base_Input();
		std::string const r = SkirmishStartRules::Validate(in);
		if (!r.empty()) {
			std::printf("FAIL: solo skirmish refused: %s\n", r.c_str());
			return(1);
		}
	}

	// 2. Solo play in a Fixed-team mode allowed with or without a team assigned (#473).
	{
		auto in = Base_Input();
		in.FixedTeams = true;
		in.AnyUnassignedTeam = true;
		std::string r = SkirmishStartRules::Validate(in);
		if (!r.empty()) {
			std::printf("FAIL: solo fixed-team unassigned refused: %s\n", r.c_str());
			return(1);
		}
		in.AnyUnassignedTeam = false;
		in.TeamMaskExcludingNone = 1u << 1;
		r = SkirmishStartRules::Validate(in);
		if (!r.empty()) {
			std::printf("FAIL: solo fixed-team single team refused: %s\n", r.c_str());
			return(1);
		}
	}

	// 3. Observing still requires at least 2 computer players.
	{
		auto in = Base_Input();
		in.Observing = true;
		in.TotalPlayers = 1;
		std::string r = SkirmishStartRules::Validate(in);
		if (r != "OBSERVING NEEDS TWO COMPUTER PLAYERS") {
			std::printf("FAIL: observing with 1 AI not refused cleanly: '%s'\n", r.c_str());
			return(1);
		}
		in.TotalPlayers = 2;
		r = SkirmishStartRules::Validate(in);
		if (!r.empty()) {
			std::printf("FAIL: observing with 2 AIs refused: %s\n", r.c_str());
			return(1);
		}
	}

	// 4. Zero active seats refused.
	{
		auto in = Base_Input();
		in.TotalPlayers = 0;
		std::string const r = SkirmishStartRules::Validate(in);
		if (r.empty()) {
			std::printf("FAIL: 0 total players was allowed\n");
			return(1);
		}
	}

	// 5. 2+ player Fixed-team match still enforces unassigned & >= 2 distinct teams.
	{
		auto in = Base_Input();
		in.TotalPlayers = 2;
		in.FixedTeams = true;
		in.AnyUnassignedTeam = true;
		std::string r = SkirmishStartRules::Validate(in);
		if (r.find("PUT EVERY PLAYER ON A TEAM") == std::string::npos) {
			std::printf("FAIL: 2-player unassigned not refused: '%s'\n", r.c_str());
			return(1);
		}
		in.AnyUnassignedTeam = false;
		in.TeamMaskExcludingNone = 1u << 1;
		r = SkirmishStartRules::Validate(in);
		if (r != "BATTLE NEEDS TWO TEAMS") {
			std::printf("FAIL: 2-player same-team not refused: '%s'\n", r.c_str());
			return(1);
		}
		in.TeamMaskExcludingNone = (1u << 1) | (1u << 2);
		r = SkirmishStartRules::Validate(in);
		if (!r.empty()) {
			std::printf("FAIL: 2-player 2-team match refused: %s\n", r.c_str());
			return(1);
		}
	}

	// 6. Mode seat cap & map checks remain intact.
	{
		auto in = Base_Input();
		in.TotalPlayers = 9;
		if (SkirmishStartRules::Validate(in).empty()) {
			std::printf("FAIL: >MaxPlayers allowed\n");
			return(1);
		}
	}

	// 7. Horde maxed (MaxPlayers=4, 4 bots, Observing=true): cycling any bot's side
	// changes Random (-1) -> GDI (0) -> Nod (1) -> Random (-1), keeps Observing=true, sets no error.
	{
		SkirmishStartRules::SideCycleInput in;
		in.IsHuman = false;
		in.Observing = true;
		in.Side = -1;
		in.Team = 0;
		in.ForcedSide = -1;
		in.Direction = 1;
		in.OpenPlayingSlots = 4;
		in.MapMaxPlayers = 4;
		in.ExtraObserverSeatOpen = false;
		in.ExtraObserverSeatNumber = 9;
		in.Houses = {0, 1};

		auto res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.LeftObserver || res.Side != 0 || !res.Error.empty()) {
			std::printf("FAIL: Horde maxed bot side Random->GDI failed (changed=%d obs=%d side=%d err='%s')\n",
				res.Changed, res.Observing, res.Side, res.Error.c_str());
			return(1);
		}
		in.Side = res.Side;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.LeftObserver || res.Side != 1 || !res.Error.empty()) {
			std::printf("FAIL: Horde maxed bot side GDI->Nod failed (changed=%d obs=%d side=%d err='%s')\n",
				res.Changed, res.Observing, res.Side, res.Error.c_str());
			return(1);
		}
		in.Side = res.Side;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.LeftObserver || res.Side != -1 || !res.Error.empty()) {
			std::printf("FAIL: Horde maxed bot side Nod->Random failed (changed=%d obs=%d side=%d err='%s')\n",
				res.Changed, res.Observing, res.Side, res.Error.c_str());
			return(1);
		}
	}

	// 8. Under-capacity (2 bots, Observing=true): cycling bot side keeps Observing=true.
	{
		SkirmishStartRules::SideCycleInput in;
		in.IsHuman = false;
		in.Observing = true;
		in.Side = 0;
		in.Direction = -1;
		in.OpenPlayingSlots = 2;
		in.MapMaxPlayers = 8;
		in.Houses = {0, 1};

		auto const res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.LeftObserver || res.Side != -1 || !res.Error.empty()) {
			std::printf("FAIL: under-capacity bot cycle changed Observing or failed\n");
			return(1);
		}
	}

	// 9. Extra observer row occupied (Seat 09 active): cycling bot side succeeds without "CLOSE SEAT 09 TO PLAY".
	{
		SkirmishStartRules::SideCycleInput in;
		in.IsHuman = false;
		in.Observing = true;
		in.Side = -1;
		in.Direction = 1;
		in.OpenPlayingSlots = 8;
		in.MapMaxPlayers = 8;
		in.ExtraObserverSeatOpen = true;
		in.ExtraObserverSeatNumber = 9;
		in.Houses = {0, 1};

		auto const res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.Side != 0 || !res.Error.empty()) {
			std::printf("FAIL: bot cycle blocked when Seat 09 open (err='%s')\n", res.Error.c_str());
			return(1);
		}
	}

	// 10. Human (Seat 01) switching off Observer when full or when Seat 09 is open still refuses properly,
	// and succeeds when room is available and Seat 09 is closed.
	{
		SkirmishStartRules::SideCycleInput in;
		in.IsHuman = true;
		in.Observing = true;
		in.Side = 1;	// Human's remembered previous side (Nod)
		in.Direction = 1;
		in.OpenPlayingSlots = 8;
		in.MapMaxPlayers = 8;
		in.ExtraObserverSeatOpen = true;
		in.ExtraObserverSeatNumber = 9;
		in.Houses = {0, 1};

		auto res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (res.Changed || !res.Observing || res.LeftObserver || res.Side != 1 || res.Error != "CLOSE SEAT 09 TO PLAY") {
			std::printf("FAIL: human leave observer with Seat 09 open got wrong result ('%s')\n", res.Error.c_str());
			return(1);
		}

		in.ExtraObserverSeatOpen = false;
		in.OpenPlayingSlots = 4;
		in.MapMaxPlayers = 4;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (res.Changed || !res.Observing || res.LeftObserver || res.Side != 1 ||
			res.Error != "THE MAP IS FULL " SHELL_EN_DASH " CLOSE A SEAT TO PLAY") {
			std::printf("FAIL: human leave observer when map full got wrong result ('%s')\n", res.Error.c_str());
			return(1);
		}

		in.OpenPlayingSlots = 3;
		in.MapMaxPlayers = 4;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || res.Observing || !res.LeftObserver || res.Side != 0 || !res.Error.empty()) {
			std::printf("FAIL: human leave observer with room available failed (err='%s')\n", res.Error.c_str());
			return(1);
		}

		// Forced side: human enters and leaves Observer without overwriting remembered Side.
		in.IsHuman = true;
		in.Observing = false;
		in.Side = 1;
		in.Team = 2;
		in.ForcedSide = 0;
		in.Direction = 1;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || !res.Observing || res.Team != 0 || res.Side != 1 || !res.Error.empty()) {
			std::printf("FAIL: human enter observer under forced side failed\n");
			return(1);
		}
		in.Observing = true;
		in.Team = res.Team;
		res = SkirmishStartRules::Apply_Side_Cycle(in);
		if (!res.Changed || res.Observing || !res.LeftObserver || res.Side != 1 || !res.Error.empty()) {
			std::printf("FAIL: human leave observer under forced side failed\n");
			return(1);
		}
	}

	return(0);
}
