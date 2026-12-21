#include "animcreate.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

struct FakeAnimType {
	int InitialRate = 3;
	int InitialStage = 1;
	int FreeCalls = 0;
};

struct FakeAnim {
	FakeAnimType * Type = nullptr;
	bool Active = false;
	bool ToDelete = false;
	int Rate = 0;
	int Stage = 0;
	bool OwnerSet = false;

	FakeAnim(FakeAnimType * type, std::vector<FakeAnim *> & pool)
		: Type(type)
	{
		if (!AnimCreate::Has_Valid_Type(Type)) {
			Active = false;
			ToDelete = true;
			return;
		}
		pool.push_back(this);
		Active = true;
		Rate = Type->InitialRate;
		Stage = Type->InitialStage;
		OwnerSet = true;
	}

	~FakeAnim()
	{
		if (AnimCreate::Has_Valid_Type(Type)) {
			++Type->FreeCalls;
		}
	}
};

}

int main()
{
	using namespace AnimCreate;

	// Null type refused without registering or reading type fields; destruction is safe
	std::vector<FakeAnim *> pool;
	{
		FakeAnim bad(nullptr, pool);
		Expect(pool.empty(), "null type adds nothing to anim list");
		Expect(!bad.Active && bad.ToDelete, "null type marked inactive and deletable");
	}

	// Valid type registers and keeps stage, rate, and ownership
	FakeAnimType valid_type{ 7, 2, 0 };
	{
		FakeAnim good(&valid_type, pool);
		Expect(pool.size() == 1 && pool[0] == &good, "valid type registered");
		Expect(good.Active && !good.ToDelete && good.Rate == 7 && good.Stage == 2 && good.OwnerSet, "valid type initialized");
	}
	Expect(valid_type.FreeCalls == 1, "valid type frees image once");

	// Resolve_Indexed handles invalid indices, empty/null tables, and null slots
	FakeAnimType t0{ 1, 0, 0 };
	FakeAnimType t2{ 3, 0, 0 };
	FakeAnimType * table[3] = { &t0, nullptr, &t2 };
	Expect(Resolve_Indexed(-1, table, 3) == nullptr, "ANIM_NONE (-1) rejected");
	Expect(Resolve_Indexed(3, table, 3) == nullptr, "count index rejected");
	Expect(Resolve_Indexed(99, table, 3) == nullptr, "large index rejected");
	Expect(Resolve_Indexed(1, table, 3) == nullptr, "null slot returns nullptr");
	Expect(Resolve_Indexed(0, table, 3) == &t0, "index 0 resolved");
	Expect(Resolve_Indexed(2, table, 3) == &t2, "index 2 resolved");
	Expect(Resolve_Indexed(0, table, 0) == nullptr, "empty table returns nullptr");
	Expect(Resolve_Indexed<FakeAnimType>(0, nullptr, 3) == nullptr, "null table returns nullptr");

	return(failures == 0 ? 0 : 1);
}
