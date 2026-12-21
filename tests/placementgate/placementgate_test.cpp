#include "placementgate.h"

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
	using namespace PlacementGate;

	// Right sidebar: tactical view is (0, 0, 1000, 720)
	Expect(Point_In_Rect(0, 0, 0, 0, 1000, 720), "top-left inclusive");
	Expect(Point_In_Rect(999, 719, 0, 0, 1000, 720), "bottom-right - 1 inclusive");
	Expect(!Point_In_Rect(1000, 719, 0, 0, 1000, 720), "right edge exclusive");
	Expect(!Point_In_Rect(999, 720, 0, 0, 1000, 720), "bottom edge exclusive");
	Expect(!Should_Reject_Screen_Release(true, 500, 360, 0, 0, 1000, 720), "normal tactical release accepted");
	Expect(Should_Reject_Screen_Release(true, 1050, 360, 0, 0, 1000, 720), "right sidebar release rejected");
	Expect(Should_Reject_Screen_Release(true, -1, 360, 0, 0, 1000, 720), "negative x rejected");
	Expect(Should_Reject_Screen_Release(true, 500, -1, 0, 0, 1000, 720), "negative y rejected");

	// Left sidebar: tactical view origin is shifted right (168, 16, 1000, 704)
	Expect(Should_Reject_Screen_Release(true, 100, 360, 168, 16, 1000, 704), "left sidebar release rejected");
	Expect(Should_Reject_Screen_Release(true, 167, 16, 168, 16, 1000, 704), "just left of origin rejected");
	Expect(Should_Reject_Screen_Release(true, 168, 15, 168, 16, 1000, 704), "just above origin rejected");
	Expect(!Should_Reject_Screen_Release(true, 168, 16, 168, 16, 1000, 704), "shifted origin inclusive");
	Expect(!Should_Reject_Screen_Release(true, 1167, 719, 168, 16, 1000, 704), "shifted max-1 inclusive");
	Expect(Should_Reject_Screen_Release(true, 1168, 719, 168, 16, 1000, 704), "shifted right edge rejected");

	// Degenerate rect
	Expect(Should_Reject_Screen_Release(true, 0, 0, 0, 0, 0, 720), "zero width rejects");
	Expect(Should_Reject_Screen_Release(true, 0, 0, 0, 0, 1000, 0), "zero height rejects");
	Expect(Should_Reject_Screen_Release(true, 0, 0, 0, 0, -10, 720), "negative width rejects");

	// No pending object never rejects
	Expect(!Should_Reject_Screen_Release(false, 1050, 360, 0, 0, 1000, 720), "no pending never rejects right sidebar");
	Expect(!Should_Reject_Screen_Release(false, 0, 0, 168, 16, 0, 0), "no pending never rejects empty rect");

	// Release-cell validation matrix (never relies on last hovered cell)
	Expect(Can_Emit_Place_Event(true, false, true), "proximity+shroud ok emits PLACE");
	Expect(Can_Emit_Place_Event(false, true, true), "upgrade+shroud ok emits PLACE");
	Expect(Can_Emit_Place_Event(true, true, true), "proximity+upgrade+shroud ok emits PLACE");
	Expect(!Can_Emit_Place_Event(false, false, true), "radar release failing proximity rejected");
	Expect(!Can_Emit_Place_Event(true, false, false), "radar release failing shroud rejected");
	Expect(!Can_Emit_Place_Event(false, true, false), "upgrade under shroud rejected");
	Expect(!Can_Emit_Place_Event(false, false, false), "both failed rejected");

	return(failures == 0 ? 0 : 1);
}
