/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwissecret.h"

#include <windows.h>
#include <wincrypt.h>

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")


namespace Xwis {

namespace {

char const * const LOGIN_KEY = "Software\\OpenTS\\XWIS\\Logins";
char const * const ORDER_VALUE = "Order";
char const * const ENTROPY_PREFIX = "OpenTS XWIS sign-in:";

DATA_BLOB Entropy_For(std::string const & binding, std::string & storage)
{
	storage = std::string(ENTROPY_PREFIX) + binding;
	DATA_BLOB blob;
	blob.cbData = (DWORD)storage.size();
	blob.pbData = (BYTE *)&storage[0];
	return(blob);
}


class DpapiType : public ProtectorType
{
	public:
		bool Protect(std::string const & plain, std::string const & binding, BlobType & blob) override
		{
			std::string storage;
			DATA_BLOB entropy = Entropy_For(binding, storage);
			DATA_BLOB in;
			in.cbData = (DWORD)plain.size();
			in.pbData = (BYTE *)plain.data();
			DATA_BLOB out = {};
			// No machine flag: only this Windows user can open the result.
			if (!CryptProtectData(&in, L"OpenTS XWIS", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return(false);
			blob.assign(out.pbData, out.pbData + out.cbData);
			LocalFree(out.pbData);
			return(true);
		}

		bool Unprotect(BlobType const & blob, std::string const & binding, std::string & plain) override
		{
			std::string storage;
			DATA_BLOB entropy = Entropy_For(binding, storage);
			DATA_BLOB in;
			in.cbData = (DWORD)blob.size();
			in.pbData = (BYTE *)blob.data();
			DATA_BLOB out = {};
			if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return(false);
			plain.assign((char const *)out.pbData, out.cbData);
			SecureZeroMemory(out.pbData, out.cbData);
			LocalFree(out.pbData);
			return(true);
		}
};


class RegistryType : public StoreType
{
	public:
		std::vector<std::string> Read_Order(void) override
		{
			std::vector<std::string> order;
			HKEY key;
			if (RegOpenKeyExA(HKEY_CURRENT_USER, LOGIN_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS) return(order);
			char text[1024] = "";
			DWORD size = sizeof(text) - 1;
			DWORD type = 0;
			if (RegQueryValueExA(key, ORDER_VALUE, nullptr, &type, (BYTE *)text, &size) == ERROR_SUCCESS && type == REG_SZ) {
				text[sizeof(text) - 1] = '\0';
				std::string all = text;
				size_t at = 0;
				while (at < all.size()) {
					size_t end = all.find(',', at);
					if (end == std::string::npos) end = all.size();
					if (end > at) order.push_back(all.substr(at, end - at));
					at = end + 1;
				}
			}
			RegCloseKey(key);
			return(order);
		}

		void Write_Order(std::vector<std::string> const & nicks) override
		{
			HKEY key;
			if (RegCreateKeyExA(HKEY_CURRENT_USER, LOGIN_KEY, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
			std::string all;
			for (std::string const & nick : nicks) all += (all.empty() ? "" : ",") + nick;
			RegSetValueExA(key, ORDER_VALUE, 0, REG_SZ, (BYTE const *)all.c_str(), (DWORD)all.size() + 1);
			RegCloseKey(key);
		}

		bool Read_Blob(std::string const & nick, BlobType & blob) override
		{
			HKEY key;
			if (RegOpenKeyExA(HKEY_CURRENT_USER, LOGIN_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS) return(false);
			DWORD size = 0;
			DWORD type = 0;
			bool ok = false;
			std::string name = "Pw_" + nick;
			if (RegQueryValueExA(key, name.c_str(), nullptr, &type, nullptr, &size) == ERROR_SUCCESS && type == REG_BINARY && size > 0 && size < 4096) {
				blob.assign(size, 0);
				ok = RegQueryValueExA(key, name.c_str(), nullptr, &type, blob.data(), &size) == ERROR_SUCCESS;
			}
			RegCloseKey(key);
			return(ok);
		}

		bool Write_Blob(std::string const & nick, BlobType const & blob) override
		{
			HKEY key;
			if (RegCreateKeyExA(HKEY_CURRENT_USER, LOGIN_KEY, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) return(false);
			std::string name = "Pw_" + nick;
			bool ok = RegSetValueExA(key, name.c_str(), 0, REG_BINARY, blob.data(), (DWORD)blob.size()) == ERROR_SUCCESS;
			RegCloseKey(key);
			return(ok);
		}

		void Delete_Blob(std::string const & nick) override
		{
			HKEY key;
			if (RegOpenKeyExA(HKEY_CURRENT_USER, LOGIN_KEY, 0, KEY_WRITE, &key) != ERROR_SUCCESS) return;
			std::string name = "Pw_" + nick;
			RegDeleteValueA(key, name.c_str());
			RegCloseKey(key);
		}
};

}


ProtectorType & Dpapi_Protector(void)
{
	static DpapiType _protector;
	return(_protector);
}


StoreType & Registry_Store(void)
{
	static RegistryType _store;
	return(_store);
}

}
