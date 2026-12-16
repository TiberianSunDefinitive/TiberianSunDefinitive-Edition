/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "dropmode.h"

#include "_map.h"
#include "_rules.h"
#include "animtype.h"
#include "cell.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "event.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "hud.h"
#include "language/language.h"
#include "rules.h"
#include "session.h"
#include "voc.h"

#include <cstring>

namespace
{
	bool _Placing = false;

	bool Local_Player_May_Set(void)
	{
		if (PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map || Session.Play) {
			return(false);
		}
		return(GameModes::Is_Drop_Active() && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated);
	}

	void Queue_LZ_Event(Cell const & cell)
	{
		EventClass event;
		std::memset(&event, 0, sizeof(event));
		event.Type = (unsigned char)EventClass::DROP_SET_LZ;
		event.ID = PlayerPtr->HeapID;
		event.Frame = Frame;
		event.IsExecuted = false;
		event.Data.SellCell.Where = cell;
		OutList.push_back(event);
	}

	class SetDropZoneCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("SetDropZone");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Set dropship landing zone");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_INTERFACE)));
			}
			virtual char const * Get_Description(void) const {
				return("Reinforcements: click open ground you have explored to bring your next waves in there, at least six cells from any enemy bay or tunnel entrance. Click your own to bring them in there again.");
			}

			virtual void Execute(void) const {
				Drop_LZ_Toggle_Placement();
			}
	};

	class DropshipBayCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("DropshipBay");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Dropship bay");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_INTERFACE)));
			}
			virtual char const * Get_Description(void) const {
				return("Reinforcements: open or close the dropship bay or tunnel entrance, where you choose the units your next waves carry.");
			}

			virtual void Execute(void) const {
				Hud_Drop_Bay_Toggle();
			}
	};

	bool _ReadySent = false;
}


CommandClass const * Drop_Bay_Create_Command(void)
{
	return(new DropshipBayCommandClass);
}


void Drop_Bay_Request_Ready(void)
{
	if (!Local_Player_May_Set()) {
		_ReadySent = false;
		return;
	}
	DropStatusType status{};
	if (!GameModes::Drop_Status(PlayerPtr, status) || !status.Prematch || status.Ready) {
		_ReadySent = false;
		return;
	}
	if (Hud_Active() || _ReadySent) {
		return;
	}
	_ReadySent = true;
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DROP_MANIFEST, GameModes::Drop_Event_Value(DROP_OP_READY, 0, 0, NULL)));
}


CommandClass const * Drop_LZ_Create_Command(void)
{
	return(new SetDropZoneCommandClass);
}


void Drop_LZ_Toggle_Placement(void)
{
	if (_Placing) {
		_Placing = false;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return;
	}
	if (!Local_Player_May_Set() || Session.Messages.Is_Edit() || Map.PendingObject != NULL) {
		return;
	}
	Map.Repair_Mode_Control(0);
	Map.Sell_Mode_Control(0);
	Map.Power_Mode_Control(0);
	Map.Waypoint_Mode_Control(0);
	Map.IsTargettingMode = SUPER_NONE;
	_Placing = true;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


bool Drop_LZ_Is_Placing(void)
{
	return(_Placing && Local_Player_May_Set());
}


bool Drop_LZ_Left_Click(Cell const & cell)
{
	if (!_Placing) {
		return(false);
	}
	_Placing = false;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	if (!Local_Player_May_Set()) {
		return(true);
	}

	// The own bay resets; otherwise the ground must be explored here and legal for the match.
	if (GameModes::Is_Near_Own_Bay(PlayerPtr, cell)) {
		Queue_LZ_Event(Cell(0, 0));
		Sound_Effect(Rule->GenericClick);
		return(true);
	}
	if (!Map.In_Local_Radar(cell) || !Map[cell].IsMapped || !GameModes::Drop_LZ_Is_Legal(PlayerPtr, cell)) {
		Sound_Effect(Rule->ScoldSound);
		return(true);
	}
	Queue_LZ_Event(cell);
	Sound_Effect(Rule->GenericClick);
	return(true);
}


bool Drop_LZ_Cancel(void)
{
	if (!_Placing) {
		return(false);
	}
	_Placing = false;
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	return(true);
}


bool Drop_LZ_Keyboard(KeyNumType & input)
{
	if (!_Placing || input == KN_NONE || (int(input) & KN_RLSE_BIT)) {
		return(false);
	}
	int const plain = int(input) & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT);
	if (plain != KN_ESC) {
		return(false);
	}
	return(Drop_LZ_Cancel());
}


void Drop_LZ_Clear(void)
{
	_Placing = false;
}
