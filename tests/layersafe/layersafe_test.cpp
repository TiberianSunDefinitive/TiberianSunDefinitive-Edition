#include "layersafe.h"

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

struct Obj {
	int SortY;
};

}

int main()
{
	using namespace LayerSafe;

	Obj a{ 30 }, b{ 10 }, c{ 20 };

	// Submission check
	Expect(!Accept_Submission(nullptr), "null submission rejected");
	Expect(Accept_Submission(&a), "valid submission accepted");

	// Bubble_Pass matches single incremental pass on valid objects
	Obj * valid[3] = { &a, &b, &c };
	Bubble_Pass(valid, 3, [](Obj * o) { return(o->SortY); });
	// Pass: (30,10)->(10,30), then (30,20)->(20,30)
	Expect(valid[0] == &b && valid[1] == &c && valid[2] == &a, "valid incremental sort pass exact");

	// Bubble_Pass with nulls at start, middle, end never dereferences null and still sorts valid neighbors
	Obj * with_nulls[5] = { nullptr, &a, &b, nullptr, &c };
	Bubble_Pass(with_nulls, 5, [](Obj * o) { return(o->SortY); });
	Expect(with_nulls[0] == nullptr, "leading null safe");
	Expect(with_nulls[1] == &b && with_nulls[2] == &a, "adjacent valid objects still swap");
	Expect(with_nulls[3] == nullptr && with_nulls[4] == &c, "middle null safe");

	Bubble_Pass<Obj>(nullptr, 5, [](Obj * o) { return(o->SortY); });
	Bubble_Pass(valid, 1, [](Obj * o) { return(o->SortY); });

	// Compact_Nulls cases
	Obj * none_null[3] = { &a, &b, &c };
	Expect(Compact_Nulls(none_null, 3) == 3 && none_null[0] == &a && none_null[1] == &b && none_null[2] == &c, "no nulls unchanged");

	Obj * mixed[6] = { nullptr, &a, nullptr, &b, &c, nullptr };
	int const kept = Compact_Nulls(mixed, 6);
	Expect(kept == 3 && mixed[0] == &a && mixed[1] == &b && mixed[2] == &c, "leading/middle/trailing nulls compacted in order");

	Obj * all_null[3] = { nullptr, nullptr, nullptr };
	Expect(Compact_Nulls(all_null, 3) == 0, "all nulls returns 0");

	Expect(Compact_Nulls<Obj>(nullptr, 4) == 0, "null array returns 0");
	Expect(Compact_Nulls(none_null, 0) == 0, "zero count returns 0");

	return(failures == 0 ? 0 : 1);
}
