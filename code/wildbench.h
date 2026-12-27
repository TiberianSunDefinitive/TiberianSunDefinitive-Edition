/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class INIClass;


/*
 * Bench keys for the animals with Habitat= (habitatmap.h), in SPAWN.INI [Benchmark]. All of them change the simulation
 * of the run. Results are log lines that start with [WILDBENCH]. Several copies on this computer may play a match with them,
 * all with the same keys and without WildPrey=, which asks for the rival of whoever sits at the machine.
 *
 *	Wild<n>=TYPE:x:y:count		up to 16 entries: puts `count` of Neutral's animals on the cells nearest to x,y that take
 *								them, at frame 10. x and y of 0 choose a cell of the habitat near the middle of the map.
 *	WildOrders=n				every n frames sends each animal somewhere else, mostly out of its habitat.
 *	WildPrey=TYPE:hold:walk		puts a rival's TYPE beside each Wild entry's first animal; it stands `hold` frames, then
 *								walks straight on for `walk` cells.
 *	WildTry=n					at frame 12 tries to force each type of the Wild entries onto up to n forbidden cells, the
 *								way a map file or a trigger does, and to order it there.
 *	WildHide=from:to			animals with a hide block go into hiding at one frame and come up at the other.
 *	WildAttack=yes				an animal on guard that has a target goes for it.
 *	WildStorm=from:length		an ion storm of `length` frames breaks out at frame `from`. Entries with HabitatStorm= are
 *								placed three frames later.
 *	WildBolt=TYPE:from:every	from frame `from`, lightning is meant for a cell four cells beside the last TYPE every
 *								`every` frames, ten times.
 *	WildPlace=n					the Wild entries come at frame n instead of 10. Nothing hurts a player's units while the
 *								start delivery lasts (startdelivery.h, about 400 frames).
 *	WildNear=dx:dy				where the prey stands, seen from its animal; 2:1 by default.
 *	WildLog=n					the state of every animal each n frames instead of 100.
 *	WildKill=TYPE:frame			the last TYPE dies at that frame.
 *	WildPod=TYPE:x:y:count		at the frame of the Wild entries, brings `count` infantry animals down in drop pods round x,y.
 *
 * Every frame each animal's cell is judged; the count of frames on forbidden cells is logged every 100 frames, with the
 * longest time an animal stood on one cell while it had a place to go to. WildTry= also asks an APC to take each type.
 */
void Wildbench_Configure(INIClass const & ini);
void Wildbench_Tick(void);
