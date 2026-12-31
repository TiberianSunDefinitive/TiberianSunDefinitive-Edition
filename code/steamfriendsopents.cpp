/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "steamfriendsopents.h"
#include "spawner.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

namespace OpenTSSteam {

bool Open_Chat(void)
{
	if (Spawner_Background()) return(false);
	// Windows offers an app search for an unregistered link type, so check for Steam's handler first.
	if (RegGetValueA(HKEY_CLASSES_ROOT, "steam\\shell\\open\\command", nullptr, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
		return(false);
	}
	return(reinterpret_cast<INT_PTR>(ShellExecuteA(nullptr, "open", "steam://open/friends", nullptr, nullptr, SW_SHOWNORMAL)) > 32);
}

}

#if defined(OPENTS_STEAMWORKS)

#include "cncnetinvite.h"

#include <delayimp.h>
#include <steam/steam_api.h>

#include <cstring>
#include <string_view>
#include <utility>

namespace OpenTSSteam {
namespace {

constexpr std::string_view FLAG = "-OPENTSINVITE=";

// A missing or incompatible optional runtime must leave the rest of the game usable.
bool Load_Runtime(void)
{
	HMODULE module = LoadLibraryExW(L"steam_api64.dll", nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!module) return(false);
	bool ready = false;
	__try {
		ready = SUCCEEDED(__HrLoadAllImportsForDll("steam_api64.dll"));
	} __except (GetExceptionCode() == VcppException(ERROR_SEVERITY_ERROR, ERROR_MOD_NOT_FOUND)
		|| GetExceptionCode() == VcppException(ERROR_SEVERITY_ERROR, ERROR_PROC_NOT_FOUND)
		? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		ready = false;
	}
	FreeLibrary(module);
	return(ready);
}


class SteamClientClass
{
	public:
		SteamClientClass(void)
		{
			if (!Load_Runtime() || !SteamAPI_Init()) return;
			if (!SteamApps() || !SteamFriends() || !SteamUser() || !SteamUtils() || SteamUtils()->GetAppID() == k_uAppIdInvalid) {
				SteamAPI_Shutdown();
				return;
			}
			Ready = true;
			Join.Register(this, &SteamClientClass::On_Join);
			Launch.Register(this, &SteamClientClass::On_Launch);
			Read_Launch();
		}

		~SteamClientClass(void)
		{
			if (!Ready) return;
			Launch.Unregister();
			Join.Unregister();
			SteamAPI_Shutdown();
		}

		bool Ready = false;
		std::string Pending;

	private:
		CCallbackManual<SteamClientClass, GameRichPresenceJoinRequested_t> Join;
		CCallbackManual<SteamClientClass, NewUrlLaunchParameters_t> Launch;

		void Receive(std::string_view parameters)
		{
			if (!parameters.starts_with(FLAG)) return;
			parameters.remove_prefix(FLAG.size());
			if (CnCNetInvite::Parse(parameters)) Pending.assign(parameters);
		}

		void On_Join(GameRichPresenceJoinRequested_t * event)
		{
			auto const & text = event->m_rgchConnect;
			size_t const length = strnlen_s(text, sizeof(text));
			if (length < sizeof(text)) Receive({text, length});
		}

		void On_Launch(NewUrlLaunchParameters_t *)
		{
			Read_Launch();
		}

		// Enable "Use launch command line" in Steamworks to keep tickets off the OS command line.
		void Read_Launch(void)
		{
			char text[k_cchMaxRichPresenceValueLength] = {};
			int const count = SteamApps()->GetLaunchCommandLine(text, sizeof(text));
			if (count <= 0 || count >= (int)sizeof(text)) return;
			size_t const length = strnlen_s(text, sizeof(text));
			if ((size_t)count == length || (size_t)count == length + 1) Receive({text, length});
		}
};


SteamClientClass * Client(void)
{
	if (Spawner_Background()) return(nullptr);
	static SteamClientClass client;
	return(client.Ready ? &client : nullptr);
}

}


bool Available(void)
{
	return(Client() && SteamUser()->BLoggedOn() && SteamUtils()->IsOverlayEnabled());
}


bool Invite(std::string const & code)
{
	if (!CnCNetInvite::Parse(code) || !Available()) return(false);
	std::string const connect = std::string(FLAG) + code;
	if (connect.size() >= k_cchMaxRichPresenceValueLength) return(false);
	SteamFriends()->ActivateGameOverlayInviteDialogConnectString(connect.c_str());
	return(true);
}


std::string Poll_Invite(void)
{
	SteamClientClass * client = Client();
	if (!client) return {};
	SteamAPI_RunCallbacks();
	return(std::exchange(client->Pending, std::string()));
}

}

#else

namespace OpenTSSteam {

bool Available(void) {return(false);}
bool Invite(std::string const &) {return(false);}
std::string Poll_Invite(void) {return {};}

}

#endif
