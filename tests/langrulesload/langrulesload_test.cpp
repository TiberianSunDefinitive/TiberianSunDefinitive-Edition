#include "langrulesload.h"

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
	using namespace LangRulesLoad;

	Expect(!USE_DIGEST_CHECK, "language rules loaded without digest check");

	Outcome const missing = Evaluate_Load(false, 1);
	Expect(missing == Outcome::Missing && !Should_Apply(missing), "missing file not applied");

	Outcome const loaded = Evaluate_Load(true, 1);
	Expect(loaded == Outcome::Loaded && Should_Apply(loaded), "valid editable INI applied");

	Outcome const bad0 = Evaluate_Load(true, 0);
	Expect(bad0 == Outcome::Malformed && !Should_Apply(bad0), "Load==0 treated as malformed and skipped");

	Outcome const bad2 = Evaluate_Load(true, 2);
	Expect(bad2 == Outcome::Malformed && !Should_Apply(bad2), "Load>1 treated as malformed and skipped");

	return failures == 0 ? 0 : 1;
}
