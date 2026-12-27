#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool ok, char const * desc)
{
	if (!ok) {
		std::printf("FAIL: %s\n", desc);
		Failures++;
	}
}


std::string Read_Source(char const * rel_path)
{
	std::filesystem::path p = std::filesystem::path(OPENTS_SOURCE_DIR) / rel_path;
	std::ifstream in(p, std::ios::binary);
	if (!in) {
		return(std::string());
	}
	std::ostringstream ss;
	ss << in.rdbuf();
	return(ss.str());
}


std::string Extract_Block(std::string const & src, char const * anchor, char const * stop)
{
	std::size_t const start = src.find(anchor);
	if (start == std::string::npos) {
		return(std::string());
	}
	if (stop == nullptr) {
		return(src.substr(start));
	}
	std::size_t const end = src.find(stop, start + 1);
	if (end == std::string::npos) {
		return(src.substr(start));
	}
	return(src.substr(start, end - start));
}


enum MissionState {
	MISSION_NONE = 0,
	MISSION_GUARD,
	MISSION_DECONSTRUCTION
};

struct SaleOutcome {
	bool ReleasedSurvivors = false;
	bool SpokeSold = false;
	bool IsSurvivorless = false;
	bool Undeployed = false;
};

struct DeconstructModel {
	bool HasUndeploysInto = false;
	bool IsMobileDeployer = false;
	bool CanAlwaysUndeploy = false;
	bool HasArchiveTarget = false;
	bool CanRedeployYard = false;
	bool IsOwnedByPlayer = true;

	bool Can_Be_Undeployed(void) const
	{
		if (!HasUndeploysInto) {
			return(false);
		}
		if (IsMobileDeployer || CanAlwaysUndeploy) {
			return(true);
		}
		if (HasArchiveTarget && CanRedeployYard) {
			return(true);
		}
		return(false);
	}

	SaleOutcome Execute_Holding_And_During(void) const
	{
		SaleOutcome out;
		if (!Can_Be_Undeployed()) {
			out.ReleasedSurvivors = true;
		}
		out.IsSurvivorless = true;
		if (IsOwnedByPlayer && !Can_Be_Undeployed()) {
			out.SpokeSold = true;
		}
		out.Undeployed = Can_Be_Undeployed();
		return(out);
	}
};


void Test_Sale_Survivors_Logic(void)
{
	// Regular building sold: releases crew, marks survivorless, speaks sold.
	DeconstructModel regular;
	SaleOutcome const reg_out = regular.Execute_Holding_And_During();
	Check(reg_out.ReleasedSurvivors && reg_out.IsSurvivorless && reg_out.SpokeSold && !reg_out.Undeployed,
		"regular building sale drops crew, sets IsSurvivorless, speaks sold");

	// Construction Yard sold directly (Can_Redeploy_Yard off or no ArchiveTarget): now drops crew & speaks sold.
	DeconstructModel cyard_sold;
	cyard_sold.HasUndeploysInto = true;
	cyard_sold.HasArchiveTarget = false;
	cyard_sold.CanRedeployYard = false;
	SaleOutcome const cy_sold_out = cyard_sold.Execute_Holding_And_During();
	Check(cy_sold_out.ReleasedSurvivors && cy_sold_out.IsSurvivorless && cy_sold_out.SpokeSold && !cy_sold_out.Undeployed,
		"Construction Yard sale drops crew, sets IsSurvivorless, speaks sold when not undeployable");

	// Construction Yard with stale ArchiveTarget but redeploy disabled: must still sell cleanly.
	DeconstructModel cyard_archive_no_redeploy = cyard_sold;
	cyard_archive_no_redeploy.HasArchiveTarget = true;
	cyard_archive_no_redeploy.CanRedeployYard = false;
	SaleOutcome const cy_no_redeploy = cyard_archive_no_redeploy.Execute_Holding_And_During();
	Check(cy_no_redeploy.ReleasedSurvivors && cy_no_redeploy.IsSurvivorless && cy_no_redeploy.SpokeSold,
		"Construction Yard with ArchiveTarget but CanRedeployYard==false sells with survivors");

	// True undeploy (mobile deployer or Construction Yard undeploying): no crew, no sold voice, still IsSurvivorless.
	DeconstructModel undeploy_yard = cyard_sold;
	undeploy_yard.HasArchiveTarget = true;
	undeploy_yard.CanRedeployYard = true;
	SaleOutcome const und_out = undeploy_yard.Execute_Holding_And_During();
	Check(!und_out.ReleasedSurvivors && und_out.IsSurvivorless && !und_out.SpokeSold && und_out.Undeployed,
		"undeploying Construction Yard skips crew and sold speech while still setting IsSurvivorless");

	// ARCHIVE event must ignore units/buildings whose mission or queue is MISSION_DECONSTRUCTION.
	auto allow_archive = [](MissionState mission, MissionState queue) -> bool {
		return(!(mission == MISSION_DECONSTRUCTION || queue == MISSION_DECONSTRUCTION));
	};
	Check(!allow_archive(MISSION_DECONSTRUCTION, MISSION_NONE), "ARCHIVE ignored while MISSION_DECONSTRUCTION active");
	Check(!allow_archive(MISSION_GUARD, MISSION_DECONSTRUCTION), "ARCHIVE ignored while MISSION_DECONSTRUCTION queued");
	Check(allow_archive(MISSION_GUARD, MISSION_NONE), "ARCHIVE accepted while not deconstructing");
}


void Test_Source_Contracts(void)
{
	std::string const b_cpp = Read_Source("code/building.cpp");
	std::string const e_cpp = Read_Source("code/event.cpp");
	Check(!b_cpp.empty() && !e_cpp.empty(), "engine sources are readable");

	std::string const deconstruct = Extract_Block(b_cpp, "int BuildingClass::Do_MISSION_DECONSTRUCTION(", "int BuildingClass::Do_MISSION_ATTACK(");
	Check(deconstruct.find("if (!Can_Be_Undeployed())") != std::string::npos,
		"Do_MISSION_DECONSTRUCTION checks !Can_Be_Undeployed() for crew");
	Check(deconstruct.find("IsSurvivorless = true;") != std::string::npos,
		"Do_MISSION_DECONSTRUCTION sets IsSurvivorless = true unconditionally after HOLDING block");
	Check(deconstruct.find("if (IsOwnedByPlayer && !Can_Be_Undeployed()) Speak(VOX_STRUCTURE_SOLD);") != std::string::npos,
		"Do_MISSION_DECONSTRUCTION checks !Can_Be_Undeployed() on VOX_STRUCTURE_SOLD");

	std::string const arch = Extract_Block(e_cpp, "case ARCHIVE:", "case DEPLOY:");
	Check(arch.find("MISSION_DECONSTRUCTION") != std::string::npos,
		"EventClass::Execute case ARCHIVE guards MISSION_DECONSTRUCTION");

	std::string const dep = Extract_Block(e_cpp, "case DEPLOY:", "case SELL:");
	Check(dep.find("if (!techno->Can_Deploy_Now())") != std::string::npos
		|| dep.find("if (techno->RTTI == RTTI_UNIT && !techno->Can_Deploy_Now())") != std::string::npos,
		"EventClass::Execute case DEPLOY guards deploy with !techno->Can_Deploy_Now()");
	Check(dep.find("Evacuate_Garrison()") < dep.find("Can_Deploy_Now()"),
		"case DEPLOY places Can_Deploy_Now() guard after RTTI_BUILDING garrison block");
}

}


int main(void)
{
	Test_Sale_Survivors_Logic();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
