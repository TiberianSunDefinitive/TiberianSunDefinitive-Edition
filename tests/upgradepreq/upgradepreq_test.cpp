#include "upgradepreq.h"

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

}

int main()
{
	using namespace UpgradePreq;

	// Negative required upgrade id and empty host list
	std::vector<HostSnapshot> empty;
	Expect(!Has_Installed_Upgrade(empty, 5), "empty hosts false");
	Expect(!Has_Installed_Upgrade(empty, -1), "negative upgrade id false");

	// First eligible host has no upgrade or different upgrade; 2nd and 3rd eligible hosts hold it in slots 0/1/2
	{
		std::vector<HostSnapshot> hosts = {
			{ false, true, true, false, { -1, 10, -1 } },
			{ false, true, true, false, { 11, -1, 42 } },
		};
		Expect(Has_Installed_Upgrade(hosts, 42), "upgrade found on second eligible host slot 2");
		Expect(Has_Installed_Upgrade(hosts, 11), "upgrade found on second eligible host slot 0");
		Expect(Has_Installed_Upgrade(hosts, 10), "upgrade found on first eligible host slot 1");
		Expect(!Has_Installed_Upgrade(hosts, 99), "missing upgrade returns false after checking all hosts");
		Expect(!Has_Installed_Upgrade(hosts, -1), "negative id rejected even with empty slots");
	}

	// Third host holds upgrade after two empty/different hosts
	{
		std::vector<HostSnapshot> hosts = {
			{ false, true, true, false, { -1, -1, -1 } },
			{ false, true, true, false, { 1, 2, 3 } },
			{ false, true, true, false, { 7, -1, -1 } },
		};
		Expect(Has_Installed_Upgrade(hosts, 7), "upgrade found on third eligible host");
	}

	// Ineligible hosts ignored: in limbo, other house, powered off, deconstructing
	{
		std::vector<HostSnapshot> hosts = {
			{ true, true, true, false, { 42, -1, -1 } },
			{ false, false, true, false, { 42, -1, -1 } },
			{ false, true, false, false, { 42, -1, -1 } },
			{ false, true, true, true, { 42, -1, -1 } },
		};
		Expect(!Has_Installed_Upgrade(hosts, 42), "all ineligible hosts rejected");
	}

	// Losing one upgraded host keeps superweapon while another eligible host retains it
	{
		std::vector<HostSnapshot> hosts = {
			{ false, true, true, true, { 42, -1, -1 } },
			{ false, true, true, false, { -1, 42, -1 } },
		};
		Expect(Is_Aux_Building_Satisfied(true, true, 0, Has_Installed_Upgrade(hosts, 42)), "second host keeps aux upgrade active");
		hosts[1].IsOn = false;
		Expect(!Is_Aux_Building_Satisfied(true, true, 0, Has_Installed_Upgrade(hosts, 42)), "losing last powered host disables aux upgrade");
	}

	// AuxBuilding contract for null, upgrade, and ordinary buildings
	Expect(Is_Aux_Building_Satisfied(false, false, 0, false), "no aux building always satisfied");
	Expect(Is_Aux_Building_Satisfied(true, true, 0, true), "upgrade aux satisfied via installed upgrade even with ABQuantity 0");
	Expect(!Is_Aux_Building_Satisfied(true, true, 3, false), "upgrade aux requires installed upgrade even if ABQuantity > 0");
	Expect(Is_Aux_Building_Satisfied(true, false, 1, false), "ordinary aux satisfied by ABQuantity > 0");
	Expect(!Is_Aux_Building_Satisfied(true, false, 0, true), "ordinary aux fails when ABQuantity == 0");

	return failures == 0 ? 0 : 1;
}
