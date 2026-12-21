#include "harvesterexit.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace HarvesterExit;

	// Factory exit auto-harvest rules
	Expect(Should_Auto_Harvest_On_Factory_Exit(true, true, true, false, true, true), "human Tiberium harvester auto-harvests");
	Expect(Should_Auto_Harvest_On_Factory_Exit(true, true, false, true, true, true), "human weeder auto-harvests");
	Expect(!Should_Auto_Harvest_On_Factory_Exit(false, true, true, false, true, true), "RADIO_NEGATIVE blocks auto-harvest");
	Expect(!Should_Auto_Harvest_On_Factory_Exit(true, false, true, false, true, true), "Classic HarvesterAutoSeek=false blocks auto-harvest");
	Expect(!Should_Auto_Harvest_On_Factory_Exit(true, true, false, false, true, true), "non-harvester excluded");
	Expect(!Should_Auto_Harvest_On_Factory_Exit(true, true, true, false, false, true), "AI house handled by AI path");
	Expect(!Should_Auto_Harvest_On_Factory_Exit(true, true, true, false, true, false), "non-weapons-factory excluded here");

	// NavCom clearing during factory exit
	Expect(Should_Allow_Clear_Factory_Nav(true, true, false), "null clear allowed at exit cell");
	Expect(Should_Allow_Clear_Factory_Nav(true, false, true), "null clear allowed once off factory");
	Expect(!Should_Allow_Clear_Factory_Nav(true, false, false), "null clear blocked while still exiting inside factory");
	Expect(!Should_Allow_Clear_Factory_Nav(false, true, true), "non-null player click still queued before exit completes");

	// Hover post-PCP guard
	Expect(!Should_Abort_Hover_Step_After_PCP(true, false, false, false), "normal active hover step continues");
	Expect(Should_Abort_Hover_Step_After_PCP(false, false, false, false), "inactive aborts");
	Expect(Should_Abort_Hover_Step_After_PCP(true, true, false, false), "limbo aborts");
	Expect(Should_Abort_Hover_Step_After_PCP(true, false, true, false), "falling aborts");
	Expect(Should_Abort_Hover_Step_After_PCP(true, false, false, true), "cleared HeadToCoord aborts before Set_Occupy_Bit");

	// Matching resource rally points
	Expect(Matches_Resource_Rally(true, false, true, false), "Tiberium harvester matches Tiberium");
	Expect(!Matches_Resource_Rally(true, false, false, true), "Tiberium harvester ignores weeds");
	Expect(!Matches_Resource_Rally(true, false, false, false), "Tiberium harvester ignores plain land");
	Expect(Matches_Resource_Rally(false, true, false, true), "weeder matches weeds");
	Expect(!Matches_Resource_Rally(false, true, true, false), "weeder ignores Tiberium");
	Expect(!Matches_Resource_Rally(false, true, false, false), "weeder ignores plain land");

	return failures == 0 ? 0 : 1;
}
