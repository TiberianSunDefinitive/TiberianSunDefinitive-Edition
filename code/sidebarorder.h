/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "buildorder.h"

class CCINIClass;
class HouseClass;
class TechnoTypeClass;

/*
 * The sidebar's build list order and its counterpart table (buildorder.h), read from the rules.
 * [SidebarCounterparts] (GDI type = Nod type) and [SidebarGroups] (type = group name) come from the
 * Definitive overlay or a mode overlay; under the other rulesets both tables stay empty, so nothing
 * is hidden and every group is derived from the type's own rules.
 */
void Sidebar_Order_Reset(void);
void Sidebar_Order_Read(CCINIClass const & ini);

BuildOrder::Key Sidebar_Order_Key(TechnoTypeClass const * type);

// The house's own-side member of the type's counterpart pair, or nullptr when the type shows as it is.
char const * Sidebar_Own_Counterpart(TechnoTypeClass const * type, HouseClass const * house);

// True while hiding the type would lock the house out of something: a building it owns none of that
// a buildable type names as a prerequisite.
bool Sidebar_Counterpart_Needed(TechnoTypeClass const * type, HouseClass const * house);

std::vector<BuildOrder::Pair> const & Sidebar_Counterparts(void);
