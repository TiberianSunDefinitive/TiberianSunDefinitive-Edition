#include "harvesterretry.h"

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
	using namespace HarvesterRetry;

	// Clearing IsTiberiumShort
	Expect(Should_Clear_Tiberium_Short(true, true), "finding Tiberium clears IsTiberiumShort");
	Expect(!Should_Clear_Tiberium_Short(false, true), "failed Tiberium search keeps IsTiberiumShort");
	Expect(!Should_Clear_Tiberium_Short(true, false), "weeder finding weeds does not clear IsTiberiumShort");

	// Partial load delivery
	Expect(Should_Deliver_Partial_Load(true, true, false, 0.25), "Tiberium partial load delivered");
	Expect(Should_Deliver_Partial_Load(true, false, true, 0.1), "weed partial load delivered");
	Expect(!Should_Deliver_Partial_Load(true, true, false, 0.0), "empty Tiberium harvester does not head home");
	Expect(!Should_Deliver_Partial_Load(false, true, false, 0.5), "Classic auto_seek=false skips partial delivery");
	Expect(!Should_Deliver_Partial_Load(true, false, false, 0.5), "non-harvester skipped");

	// Idle retry gated on auto_seek and active dock
	Expect(Should_Retry_From_Idle(true, true, false, true), "Tiberium harvester retries when dock exists");
	Expect(Should_Retry_From_Idle(true, false, true, true), "weeder retries when dock exists");
	Expect(!Should_Retry_From_Idle(true, true, false, false), "Tiberium harvester without dock does not loop");
	Expect(!Should_Retry_From_Idle(true, false, true, false), "weeder without dock does not loop");
	Expect(!Should_Retry_From_Idle(false, true, false, true), "Classic auto_seek=false does not retry from idle");

	// Guard resume checks
	Expect(Should_Resume_From_Guard(false, true, false, true, false, false), "AI Tiberium harvester resumes with dock");
	Expect(!Should_Resume_From_Guard(false, true, false, true, true, false), "AI Tiberium harvester blocked by IsTiberiumShort");
	Expect(Should_Resume_From_Guard(false, false, true, true, true, false), "AI weeder ignores IsTiberiumShort");
	Expect(!Should_Resume_From_Guard(false, true, false, false, false, false), "AI harvester without dock stays guarded");
	Expect(!Should_Resume_From_Guard(true, true, false, true, false, false), "human harvester not force-resumed in guard");
	Expect(Should_Resume_From_Guard(true, false, true, false, true, true), "dropped-from-team weeder resumes");

	return failures == 0 ? 0 : 1;
}
