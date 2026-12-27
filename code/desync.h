/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "sun.h"

#include <cstdint>
#include <string>

/*
 * Bookkeeping for the out-of-sync dialog: who has been heard from and who has left. Times
 * are milliseconds handed in, so it holds no engine state.
 */
class DesyncClass
{
	public:

		static constexpr std::int64_t HEARTBEAT_INTERVAL_MS = 1000;
		static constexpr std::int64_t HEARTBEAT_TIMEOUT_MS = 25000;
		static constexpr std::int64_t QUIT_DELAY_MS = 10000;
		static constexpr std::int64_t EARLY_DECISION_MS = 10000;
		static constexpr std::int64_t COMPANY_MS = 10000;

		// Every house counts as heard when the dialog opens, and the first heartbeat is due at once.
		void Begin(std::int64_t now);

		void Heard(int house, std::int64_t now);
		bool Is_Silent(int house, std::int64_t now) const;

		// Whether a house has shown no sign of a dialog of its own although this one has been open for a while.
		bool Never_Came(int house, std::int64_t now) const;

		bool Heartbeat_Is_Due(std::int64_t now) const;
		void Heartbeat_Sent(std::int64_t now);

		// The master's decision to continue, heard before the dialog was open here. It is used up by the dialog that takes it.
		void Decided_Early(std::int64_t now);
		bool Take_Early_Decision(std::int64_t now);

		// The name is kept because the computer renames a house it takes over.
		void Mark_Left(int house, char const * name);
		// A player who was only silent is heard again.
		void Mark_Back(int house);
		bool Has_Left(int house) const;
		char const * Left_Name(int house) const;

	private:

		static bool Is_House(int house);

		std::int64_t LastHeard[MAX_PLAYERS] = {};
		std::int64_t LastHeartbeat = 0;
		std::int64_t EarlyDecision = -1;
		std::int64_t OpenedAt = 0;
		bool HasCome[MAX_PLAYERS] = {};
		bool HasLeft[MAX_PLAYERS] = {};
		std::string LeftName[MAX_PLAYERS];
};
