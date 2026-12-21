#include "vqasource.h"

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
	using namespace VqaSource;

	// Open result
	Expect(Open_Result(true) == 0L, "open success returns 0");
	Expect(Open_Result(false) == 1L, "open failure returns 1");

	// Read result
	Expect(Read_Result(1024, 1024) == 0L, "exact read returns 0");
	Expect(Read_Result(0, 0) == 0L, "zero-byte read returns 0");
	Expect(Read_Result(512, 1024) == 1L, "short read returns 1");
	Expect(Read_Result(-1, 1024) == 1L, "error read returns 1");
	Expect(Read_Result(0, -1) == 1L, "negative request returns 1");

	// Seek result: position 0 succeeds (start of loose/biased VQA), negative fails
	Expect(Seek_Result(0) == 0L, "seek to offset 0 succeeds");
	Expect(Seek_Result(4096) == 0L, "seek to positive offset succeeds");
	Expect(Seek_Result(-1) == 1L, "seek returning -1 fails");
	Expect(Seek_Result(-100) == 1L, "negative seek fails");

	// Close cleanup on failed open
	Expect(Should_Close_On_Failed_Open(true), "open handle closed on failure");
	Expect(!Should_Close_On_Failed_Open(false), "closed handle left alone");

	return failures == 0 ? 0 : 1;
}
