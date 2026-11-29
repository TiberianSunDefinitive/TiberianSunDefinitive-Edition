/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwissecret.h"

#include "xwisproto.h"

#include <algorithm>
#include <cctype>


namespace Xwis {

namespace {

std::string Lower(std::string text)
{
	for (char & c : text) c = (char)std::tolower((unsigned char)c);
	return(text);
}

}


std::vector<std::string> SavedLoginsType::Nicks(void)
{
	return(Store.Read_Order());
}


bool SavedLoginsType::Remember(std::string const & nick, std::string const & password)
{
	if (!Is_Valid_Nick(nick) || !Is_Valid_Password(password)) return(false);
	std::string key = Lower(nick);
	BlobType blob;
	if (!Protector.Protect(password, key, blob)) return(false);
	if (!Store.Write_Blob(key, blob)) return(false);

	std::vector<std::string> order = Store.Read_Order();
	order.erase(std::remove(order.begin(), order.end(), key), order.end());
	order.insert(order.begin(), key);
	while (order.size() > SLOTS) {
		Store.Delete_Blob(order.back());
		order.pop_back();
	}
	Store.Write_Order(order);
	return(true);
}


bool SavedLoginsType::Recall(std::string const & nick, std::string & password)
{
	std::string key = Lower(nick);
	BlobType blob;
	if (!Store.Read_Blob(key, blob)) return(false);
	return(Protector.Unprotect(blob, key, password));
}


void SavedLoginsType::Forget(std::string const & nick)
{
	std::string key = Lower(nick);
	Store.Delete_Blob(key);
	std::vector<std::string> order = Store.Read_Order();
	order.erase(std::remove(order.begin(), order.end(), key), order.end());
	Store.Write_Order(order);
}


void SavedLoginsType::Forget_All(void)
{
	for (std::string const & key : Store.Read_Order()) Store.Delete_Blob(key);
	Store.Write_Order(std::vector<std::string>());
}

}
