#pragma once

namespace DepotRally {

inline bool Accepts_Rally_Point(
	bool builds_infantry,
	bool builds_units,
	bool builds_aircraft,
	bool can_unit_repair)
{
	return builds_infantry || builds_units || builds_aircraft || can_unit_repair;
}

enum class ExitAction {
	AircraftDock,
	HarvesterAutoSeek,
	UnitArchiveTarget,
	DepotRallyPoint,
	ExitCell,
};

struct ExitContext {
	bool HasAircraftDock = false;
	bool HarvesterAutoSeek = false;
	bool UnitHasArchiveTarget = false;
	bool UnitIsHuman = false;
	bool DepotHasRallyTarget = false;
	bool SameHouseAsDepot = false;
	bool DepotRallyReachable = false;
};

inline ExitAction Choose_Exit_Action(ExitContext const & ctx)
{
	if (ctx.HasAircraftDock) {
		return ExitAction::AircraftDock;
	}
	if (ctx.HarvesterAutoSeek) {
		return ExitAction::HarvesterAutoSeek;
	}
	if (ctx.UnitHasArchiveTarget && !ctx.UnitIsHuman) {
		return ExitAction::UnitArchiveTarget;
	}
	if (ctx.DepotHasRallyTarget && ctx.SameHouseAsDepot && ctx.DepotRallyReachable) {
		return ExitAction::DepotRallyPoint;
	}
	return ExitAction::ExitCell;
}

}
