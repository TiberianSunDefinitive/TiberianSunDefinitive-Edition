#include "beacondelete.h"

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
	using namespace BeaconDelete;

	// Owned beacon + dragged waypoint -> deletes only beacon
	auto d = Resolve_Delete_Command(true, 1, true, false, -1, true, false);
	Expect(d.RemoveBeaconSlot == 1 && !d.DeleteWaypoint && !d.ClearStaleSelection && !d.CancelLabel,
		"owned beacon takes precedence over dragged waypoint");

	// Owned beacon + selected path waypoint -> deletes only beacon
	d = Resolve_Delete_Command(true, 2, true, false, -1, false, true);
	Expect(d.RemoveBeaconSlot == 2 && !d.DeleteWaypoint && !d.ClearStaleSelection,
		"owned beacon takes precedence over path waypoint");

	// Owned beacon with open draft label -> cancels draft without publishing and removes only beacon
	d = Resolve_Delete_Command(true, 0, true, true, 0, true, true);
	Expect(d.CancelLabel && d.RemoveBeaconSlot == 0 && !d.DeleteWaypoint,
		"open draft label cancelled and owned beacon removed");

	// Stale selected slot (removed between selection and execution) -> clears stale, never removes another beacon
	d = Resolve_Delete_Command(true, 1, false, true, 1, false, true);
	Expect(d.CancelLabel && d.ClearStaleSelection && d.RemoveBeaconSlot == -1 && d.DeleteWaypoint,
		"stale beacon cleared without removing another beacon; falls through to waypoint");

	// Other player's beacon (not owned/alive) -> cannot be deleted or hidden
	d = Resolve_Delete_Command(true, 1, false, false, -1, false, false);
	Expect(d.ClearStaleSelection && d.RemoveBeaconSlot == -1 && !d.DeleteWaypoint,
		"non-owned beacon never removed");

	// No selected beacon preserves dragged waypoint and last-waypoint behavior
	d = Resolve_Delete_Command(true, -1, false, false, -1, true, false);
	Expect(d.RemoveBeaconSlot == -1 && !d.ClearStaleSelection && d.DeleteWaypoint,
		"dragged waypoint deleted when no beacon selected");
	d = Resolve_Delete_Command(true, -1, false, false, -1, false, true);
	Expect(d.RemoveBeaconSlot == -1 && d.DeleteWaypoint,
		"path waypoint deleted when no beacon selected");
	d = Resolve_Delete_Command(true, -1, false, false, -1, false, false);
	Expect(d.RemoveBeaconSlot == -1 && !d.DeleteWaypoint && !d.CancelLabel,
		"no beacon and no waypoint does nothing");

	// Observer / defeated / replay cannot delete or hide any beacon
	d = Resolve_Delete_Command(false, 0, true, true, 0, true, false);
	Expect(d.CancelLabel && d.ClearStaleSelection && d.RemoveBeaconSlot == -1 && d.DeleteWaypoint,
		"disallowed player never removes beacon and cancels stale label");

	// Unrelated open label (different slot) is not falsely cancelled when removing valid selected slot
	d = Resolve_Delete_Command(true, 1, true, true, 2, false, false);
	Expect(!d.CancelLabel && d.RemoveBeaconSlot == 1,
		"different label slot not cancelled");

	return(failures == 0 ? 0 : 1);
}
