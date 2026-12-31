// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "maplogic.h"
#include "mapvalue.h"

#include <string>
#include <vector>

// Looks for what cannot work in a map's logic.
namespace MapCheck {

struct Finding {
	bool Serious = true;					// False: it works, but probably not as meant.
	MapLogic::Kind Kind = MapLogic::Kind::TRIGGER;
	std::string Id;
	MapLogic::Reference::By Part = MapLogic::Reference::By::TAG;	// TRIGGER_EVENT, TRIGGER_ACTION or SCRIPT if 'Where' counts lines there.
	int Where = -1;
	std::string Text;						// For the player, without the name of the item: "Action 3 names a team that does not exist."
};

// Serious ones first, then in the order of the file.
std::vector<Finding> Check(MapLogic::Map const & map, MapValue::Lists const & lists);

}
