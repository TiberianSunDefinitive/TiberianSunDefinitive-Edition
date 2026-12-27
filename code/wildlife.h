/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "wildrules.h"

class AbstractClass;
class Cell;
class FootClass;
class HouseClass;
class ObjectClass;
class SaveStreamClass;
class TechnoClass;


/*
 * The animals bound to a habitat (Habitat=, habitatmap.h): what each does by its WildBehavior=, and the director that
 * puts them on the map of a skirmish or network match. Part of the simulation. A type without WildBehavior= is never
 * looked at.
 */
namespace Wildlife {

/// An animal has entered the map.
void Enter(FootClass & animal);

/// An animal's behavior, once a frame. The caller checks IsActive afterwards.
void AI(FootClass & animal);

/// Once a frame before the objects move: the start and end of a storm, growing up, and the director.
void Tick(void);

/// Lies this one hidden, so that nothing can see, choose or shoot it? Not a cloak: no sensor finds it.
bool Is_Hidden(ObjectClass const * object);

/// Is this an animal that an end of the storm dries up? It belongs nowhere any more, and the lock leaves it alone.
bool Is_Drying(FootClass const & animal);

/// Drops the targets an animal does not go for by itself or by an order.
bool May_Target(TechnoClass const & hunter, AbstractClass const * target);

/// Does the animal's weapon fire by the engine's own rules at this moment?
bool May_Fire(FootClass const & animal);

/// Is this damage it never takes: any while it dies, and for an open rod what no enemy stands behind, as lightning?
bool Is_Unhurt(FootClass const & animal, TechnoClass const * source);

/// Its strength has just run out.
void On_Killed(FootClass & animal);

/// The cell lightning meant for `cell` strikes: that of an open Ion Kite close by, or `cell`.
Cell Rod_Cell(Cell const & cell);

/// Speed of a unit after a sting.
int Slowed_Speed(FootClass const & foot, int speed);

void Reset(void);
void Serialize(SaveStreamClass & stream);

/// The director's part of the sync check; 0 when it has no work.
unsigned CRC(void);

}
