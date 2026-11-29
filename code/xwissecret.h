/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The saved XWIS sign-ins ("remember me"). A password is sealed with a protector before it is
// stored; the Windows protector is the per-user data protection API, and the store is the current
// user's registry hive. SUN.INI and every other plain file never see a nickname or a password.

#pragma once

#include <cstdint>
#include <string>
#include <vector>


namespace Xwis {

using BlobType = std::vector<uint8_t>;

class ProtectorType
{
	public:
		virtual ~ProtectorType(void) {}
		virtual bool Protect(std::string const & plain, std::string const & binding, BlobType & blob) = 0;
		virtual bool Unprotect(BlobType const & blob, std::string const & binding, std::string & plain) = 0;
};

class StoreType
{
	public:
		virtual ~StoreType(void) {}
		virtual std::vector<std::string> Read_Order(void) = 0;
		virtual void Write_Order(std::vector<std::string> const & nicks) = 0;
		virtual bool Read_Blob(std::string const & nick, BlobType & blob) = 0;
		virtual bool Write_Blob(std::string const & nick, BlobType const & blob) = 0;
		virtual void Delete_Blob(std::string const & nick) = 0;
};

// Saved sign-ins, most recently used first, at most SLOTS of them (the original login dialog
// kept 32 nicknames).
class SavedLoginsType
{
	public:
		static size_t const SLOTS = 32;

		SavedLoginsType(ProtectorType & protector, StoreType & store) : Protector(protector), Store(store) {}

		std::vector<std::string> Nicks(void);
		bool Remember(std::string const & nick, std::string const & password);
		bool Recall(std::string const & nick, std::string & password);
		void Forget(std::string const & nick);
		void Forget_All(void);

	private:
		ProtectorType & Protector;
		StoreType & Store;
};

// The Windows implementations. Both are always available; they touch nothing until used.
ProtectorType & Dpapi_Protector(void);
StoreType & Registry_Store(void);

}
