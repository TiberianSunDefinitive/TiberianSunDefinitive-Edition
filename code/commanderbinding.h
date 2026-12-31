/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <memory>
#include <string>
#include <string_view>

namespace Commander {

// Holds the profile folder and an exclusive sync lock until the operation ends.
class Binding
{
	public:
		Binding(void);
		~Binding(void);
		enum class State {Local, Linked, Other};
		static State Inspect(std::string const & directory, std::string const & name);
		bool Open(std::string const & directory, std::string const & name);
		// With take_over, a binding no profile here can use any more counts as none.
		bool Check(std::string_view identity, bool take_over = false);
		// Uses the token of the account's record, made on another PC; Reserve then keeps it here.
		bool Adopt(std::string_view token);
		bool Reserve(void);
		std::string const & Token(void) const {return(Key);}

	private:
		bool Open_Folder(std::string const & directory, std::string const & name);
		State Read(bool preview);
		static bool Abandoned(std::string const & directory);

		struct Handles;
		std::unique_ptr<Handles> Files;
		std::string Folder;
		std::string Path;
		std::string Owner;
		std::string Key;
		bool Stored = false;
};

}
