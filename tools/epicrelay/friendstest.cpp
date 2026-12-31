// Drive the friends service offline against a local double. No SDK library or player data required.
#include "friends.h"

#include <cstdio>
#include <cstring>
#include <map>

namespace {

using Result = EOS_EResult;
using Lines = std::vector<std::string>;
auto const LOCAL = reinterpret_cast<EOS_ProductUserId>(1);
auto const PLAYER_A = reinterpret_cast<EOS_ProductUserId>(2);
auto const PLAYER_B = reinterpret_cast<EOS_ProductUserId>(3);
auto const STRANGER = reinterpret_cast<EOS_ProductUserId>(4);
auto const TOKEN = reinterpret_cast<EOS_ContinuanceToken>(5);
auto const AUTH = reinterpret_cast<EOS_HAuth>(6);
auto const SELF = reinterpret_cast<EOS_EpicAccountId>(10);
auto const FRIEND_A = reinterpret_cast<EOS_EpicAccountId>(11);
auto const FRIEND_B = reinterpret_cast<EOS_EpicAccountId>(12);
auto const FRIEND_C = reinterpret_cast<EOS_EpicAccountId>(13);
constexpr char ID_A[] = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr char ID_B[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
constexpr char LIST_A[] = "FRIENDS aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:416e6e";
constexpr char LIST_AB[] = "FRIENDS aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:416e6e bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb:42c3a9";
int Failures = 0;


struct DoubleType
{
	Lines Output;
	std::vector<EOS_ELoginCredentialType> Logins;
	Result Remembered = Result::EOS_Success;
	Result Query = Result::EOS_Success;
	Result Mapping = Result::EOS_Success;
	Result Sending = Result::EOS_Success;
	Result Finalize = Result::EOS_Success;
	Result Link = Result::EOS_Success;
	bool KnownAccount = true;
	bool LoggedOut = false;
	int DeviceLogins = 0;
	int Links = 0;
	int Maps = 0;
	std::vector<EOS_EpicAccountId> Friends{FRIEND_A, FRIEND_B, FRIEND_C};
	std::map<EOS_EpicAccountId, EOS_ProductUserId> Players{{FRIEND_A, PLAYER_A}};
	std::map<EOS_EpicAccountId, bool> Named;
	struct PresenceMockType
	{
		EOS_Presence_EStatus Status = EOS_Presence_EStatus::EOS_PS_Offline;
		std::string RichText;
	};
	std::map<EOS_EpicAccountId, PresenceMockType> Presence;
	int PresenceQueries = 0;
	std::vector<std::pair<EOS_ProductUserId, std::string>> Sent;
	std::vector<std::pair<std::string, Result>> Finished;
	std::string Payload;
	void * Session = nullptr;
	EOS_Friends_OnFriendsUpdateCallback Update = nullptr;
	EOS_CustomInvites_OnCustomInviteReceivedCallback Arrive = nullptr;
	EOS_Presence_OnPresenceChangedCallback PresenceChanged = nullptr;
	int Registered = 0;
};

DoubleType Mock;


void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("Failed %s\n", what);
		++Failures;
	}
}


bool Write(std::string_view line)
{
	Mock.Output.emplace_back(line);
	return(true);
}


Lines Said(void)
{
	return(std::exchange(Mock.Output, Lines()));
}


FriendsClass Make(AskType ask = AskType::NEVER, bool with_presence = false)
{
	FriendsClass::ServicesType services{};
	if (with_presence) services.Presence = reinterpret_cast<EOS_HPresence>(7);
	return(FriendsClass(nullptr, AUTH, services, Write, ask));
}


void Presence_Change(EOS_EpicAccountId account)
{
	EOS_Presence_PresenceChangedCallbackInfo info{};
	info.ClientData = Mock.Session;
	info.LocalUserId = SELF;
	info.PresenceUserId = account;
	Mock.PresenceChanged(&info);
}


void Arrive(EOS_ProductUserId sender, char const * id, char const * ticket)
{
	EOS_CustomInvites_OnCustomInviteReceivedCallbackInfo info{};
	info.ClientData = Mock.Session;
	info.TargetUserId = sender;
	info.LocalUserId = LOCAL;
	info.CustomInviteId = id;
	info.Payload = ticket;
	Mock.Arrive(&info);
}


char const * Id_Of(EOS_EpicAccountId account)
{
	return(account == FRIEND_A ? ID_A : account == FRIEND_B ? ID_B : "cccccccccccccccccccccccccccccccc");
}

}


EOS_Bool EOS_CALL EOS_EResult_IsOperationComplete(Result result)
{
	return(result == Result::EOS_OperationWillRetry ? EOS_FALSE : EOS_TRUE);
}


char const * EOS_CALL EOS_EResult_ToString(Result)
{
	return("EOS_Test");
}


void EOS_CALL EOS_Connect_CreateDeviceId(EOS_HConnect, EOS_Connect_CreateDeviceIdOptions const *, void * context, EOS_Connect_OnCreateDeviceIdCallback done)
{
	EOS_Connect_CreateDeviceIdCallbackInfo info{Result::EOS_DuplicateNotAllowed, context};
	done(&info);
}


void EOS_CALL EOS_Connect_Login(EOS_HConnect, EOS_Connect_LoginOptions const * login, void * context, EOS_Connect_OnLoginCallback done)
{
	bool const account = login->Credentials->Type == EOS_EExternalCredentialType::EOS_ECT_EPIC_ID_TOKEN;
	if (!account) ++Mock.DeviceLogins;
	bool const known = !account || Mock.KnownAccount;
	EOS_Connect_LoginCallbackInfo info{known ? Result::EOS_Success : Result::EOS_InvalidUser, context, known ? LOCAL : nullptr, known ? nullptr : TOKEN};
	done(&info);
}


void EOS_CALL EOS_Connect_CreateUser(EOS_HConnect, EOS_Connect_CreateUserOptions const *, void *, EOS_Connect_OnCreateUserCallback)
{
	Check(false, "never a second player");
}


void EOS_CALL EOS_Connect_LinkAccount(EOS_HConnect, EOS_Connect_LinkAccountOptions const *, void * context, EOS_Connect_OnLinkAccountCallback done)
{
	++Mock.Links;
	EOS_Connect_LinkAccountCallbackInfo info{Mock.Link, context, LOCAL};
	done(&info);
}


void EOS_CALL EOS_Auth_Login(EOS_HAuth, EOS_Auth_LoginOptions const * options, void * context, EOS_Auth_OnLoginCallback done)
{
	auto const type = options->Credentials->Type;
	Mock.Logins.push_back(type);
	Check(options->ScopeFlags == (EOS_EAuthScopeFlags::EOS_AS_BasicProfile | EOS_EAuthScopeFlags::EOS_AS_FriendsList
		| EOS_EAuthScopeFlags::EOS_AS_Presence | EOS_EAuthScopeFlags::EOS_AS_Country), "all four account scopes requested");
	EOS_Auth_LoginCallbackInfo info{};
	info.ResultCode = type == EOS_ELoginCredentialType::EOS_LCT_AccountPortal ? Result::EOS_Success : Mock.Remembered;
	info.ClientData = context;
	info.LocalUserId = SELF;
	done(&info);
}


void EOS_CALL EOS_Auth_DeletePersistentAuth(EOS_HAuth, EOS_Auth_DeletePersistentAuthOptions const *, void *, EOS_Auth_OnDeletePersistentAuthCallback)
{
	Check(false, "sign-in kept");
}


Result EOS_CALL EOS_Auth_CopyIdToken(EOS_HAuth, EOS_Auth_CopyIdTokenOptions const *, EOS_Auth_IdToken ** token)
{
	*token = new EOS_Auth_IdToken{EOS_AUTH_IDTOKEN_API_LATEST, SELF, "jwt"};
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Auth_IdToken_Release(EOS_Auth_IdToken * token)
{
	delete token;
}


EOS_ELoginStatus EOS_CALL EOS_Auth_GetLoginStatus(EOS_HAuth, EOS_EpicAccountId)
{
	return(Mock.LoggedOut ? EOS_ELoginStatus::EOS_LS_NotLoggedIn : EOS_ELoginStatus::EOS_LS_LoggedIn);
}


EOS_ELoginStatus EOS_CALL EOS_Connect_GetLoginStatus(EOS_HConnect, EOS_ProductUserId)
{
	return(EOS_ELoginStatus::EOS_LS_LoggedIn);
}


Result EOS_CALL EOS_ProductUserId_ToString(EOS_ProductUserId, char * text, int32_t * size)
{
	std::memcpy(text, "0123456789abcdef0123456789abcdef", 33);
	*size = 33;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_EpicAccountId_ToString(EOS_EpicAccountId account, char * text, int32_t * size)
{
	std::memcpy(text, Id_Of(account), 33);
	*size = 33;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Friends_QueryFriends(EOS_HFriends, EOS_Friends_QueryFriendsOptions const *, void * context, EOS_Friends_OnQueryFriendsCallback done)
{
	EOS_Friends_QueryFriendsCallbackInfo info{Mock.Query, context, SELF};
	done(&info);
}


int32_t EOS_CALL EOS_Friends_GetFriendsCount(EOS_HFriends, EOS_Friends_GetFriendsCountOptions const *)
{
	return(static_cast<int32_t>(Mock.Friends.size()));
}


EOS_EpicAccountId EOS_CALL EOS_Friends_GetFriendAtIndex(EOS_HFriends, EOS_Friends_GetFriendAtIndexOptions const * options)
{
	return(Mock.Friends[options->Index]);
}


EOS_EFriendsStatus EOS_CALL EOS_Friends_GetStatus(EOS_HFriends, EOS_Friends_GetStatusOptions const * options)
{
	bool const found = std::find(Mock.Friends.begin(), Mock.Friends.end(), options->TargetUserId) != Mock.Friends.end();
	return(found ? EOS_EFriendsStatus::EOS_FS_Friends : EOS_EFriendsStatus::EOS_FS_NotFriends);
}


EOS_NotificationId EOS_CALL EOS_Friends_AddNotifyFriendsUpdate(EOS_HFriends, EOS_Friends_AddNotifyFriendsUpdateOptions const *, void * context,
	EOS_Friends_OnFriendsUpdateCallback const done)
{
	++Mock.Registered;
	Mock.Session = context;
	Mock.Update = done;
	return(1);
}


void EOS_CALL EOS_Friends_RemoveNotifyFriendsUpdate(EOS_HFriends, EOS_NotificationId)
{
	--Mock.Registered;
}


void EOS_CALL EOS_Connect_QueryExternalAccountMappings(EOS_HConnect, EOS_Connect_QueryExternalAccountMappingsOptions const *, void * context,
	EOS_Connect_OnQueryExternalAccountMappingsCallback done)
{
	++Mock.Maps;
	EOS_Connect_QueryExternalAccountMappingsCallbackInfo info{Mock.Mapping, context, LOCAL};
	done(&info);
}


EOS_ProductUserId EOS_CALL EOS_Connect_GetExternalAccountMapping(EOS_HConnect, EOS_Connect_GetExternalAccountMappingsOptions const * options)
{
	for (auto const & [account, player] : Mock.Players) if (!std::strcmp(Id_Of(account), options->TargetExternalUserId)) return(player);
	return(nullptr);
}


void EOS_CALL EOS_UserInfo_QueryUserInfo(EOS_HUserInfo, EOS_UserInfo_QueryUserInfoOptions const * options, void * context, EOS_UserInfo_OnQueryUserInfoCallback done)
{
	Mock.Named[options->TargetUserId] = true;
	EOS_UserInfo_QueryUserInfoCallbackInfo info{Result::EOS_Success, context, SELF, options->TargetUserId};
	done(&info);
}


Result EOS_CALL EOS_UserInfo_CopyUserInfo(EOS_HUserInfo, EOS_UserInfo_CopyUserInfoOptions const * options, EOS_UserInfo ** info)
{
	if (!Mock.Named[options->TargetUserId]) return(Result::EOS_NotFound);
	*info = new EOS_UserInfo{};
	(*info)->DisplayNameSanitized = options->TargetUserId == FRIEND_A ? "Ann" : "B\xc3\xa9";
	return(Result::EOS_Success);
}


void EOS_CALL EOS_UserInfo_Release(EOS_UserInfo * info)
{
	delete info;
}


namespace {

struct PresenceInfoMockType : EOS_Presence_Info
{
	std::string Rich;
};

}


void EOS_CALL EOS_Presence_QueryPresence(EOS_HPresence, EOS_Presence_QueryPresenceOptions const * options, void * context,
	EOS_Presence_OnQueryPresenceCompleteCallback const done)
{
	++Mock.PresenceQueries;
	EOS_Presence_QueryPresenceCallbackInfo info{};
	info.ResultCode = Result::EOS_Success;
	info.ClientData = context;
	info.LocalUserId = SELF;
	info.TargetUserId = options->TargetUserId;
	done(&info);
}


Result EOS_CALL EOS_Presence_CopyPresence(EOS_HPresence, EOS_Presence_CopyPresenceOptions const * options, EOS_Presence_Info ** out)
{
	auto const found = Mock.Presence.find(options->TargetUserId);
	if (found == Mock.Presence.end()) return(Result::EOS_NotFound);
	auto const info = new PresenceInfoMockType{};
	info->ApiVersion = EOS_PRESENCE_INFO_API_LATEST;
	info->Status = found->second.Status;
	info->UserId = options->TargetUserId;
	info->Rich = found->second.RichText;
	info->RichText = info->Rich.empty() ? nullptr : info->Rich.c_str();
	*out = info;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Presence_Info_Release(EOS_Presence_Info * info)
{
	delete static_cast<PresenceInfoMockType *>(info);
}


EOS_NotificationId EOS_CALL EOS_Presence_AddNotifyOnPresenceChanged(EOS_HPresence, EOS_Presence_AddNotifyOnPresenceChangedOptions const *,
	void * context, EOS_Presence_OnPresenceChangedCallback const done)
{
	++Mock.Registered;
	Mock.Session = context;
	Mock.PresenceChanged = done;
	return(3);
}


void EOS_CALL EOS_Presence_RemoveNotifyOnPresenceChanged(EOS_HPresence, EOS_NotificationId)
{
	--Mock.Registered;
}


Result EOS_CALL EOS_CustomInvites_SetCustomInvite(EOS_HCustomInvites, EOS_CustomInvites_SetCustomInviteOptions const * options)
{
	Mock.Payload = options->Payload;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_CustomInvites_SendCustomInvite(EOS_HCustomInvites, EOS_CustomInvites_SendCustomInviteOptions const * options, void * context,
	EOS_CustomInvites_OnSendCustomInviteCallback const done)
{
	Check(options->TargetUserIdsCount == 1, "one recipient");
	Mock.Sent.emplace_back(options->TargetUserIds[0], Mock.Payload);
	EOS_CustomInvites_SendCustomInviteCallbackInfo info{Mock.Sending, context, LOCAL, options->TargetUserIds, 1};
	done(&info);
}


EOS_NotificationId EOS_CALL EOS_CustomInvites_AddNotifyCustomInviteReceived(EOS_HCustomInvites, EOS_CustomInvites_AddNotifyCustomInviteReceivedOptions const *,
	void * context, EOS_CustomInvites_OnCustomInviteReceivedCallback const done)
{
	++Mock.Registered;
	Mock.Session = context;
	Mock.Arrive = done;
	return(2);
}


void EOS_CALL EOS_CustomInvites_RemoveNotifyCustomInviteReceived(EOS_HCustomInvites, EOS_NotificationId)
{
	--Mock.Registered;
}


Result EOS_CALL EOS_CustomInvites_FinalizeInvite(EOS_HCustomInvites, EOS_CustomInvites_FinalizeInviteOptions const * options)
{
	Mock.Finished.emplace_back(options->CustomInviteId, options->ProcessingResult);
	return(Mock.Finalize);
}


int main(void)
{
	{
		Mock = {};
		auto service = Make();
		service.Start(100);
		Check(Said() == Lines{"READY", LIST_A}, "remembered account lists only friends who play");
		Check(Mock.Logins.size() == 1 && !Mock.DeviceLogins && !Mock.Links, "no browser and no device login");
		Mock.Players[FRIEND_B] = PLAYER_B;
		service.Tick(200);
		Check(Said().empty() && Mock.Maps == 1, "list not read again at once");
		service.Tick(120'200);
		Check(Said() == Lines{LIST_AB}, "a friend who started playing appears");
		service.Tick(240'400);
		Check(Said().empty() && Mock.Maps == 3, "unchanged list not repeated");
		Mock.Mapping = Result::EOS_TimedOut;
		service.Tick(360'600);
		Check(Said().empty() && service.Running(), "failed refresh keeps the list");

		service.Feed(std::string("INVITE ") + ID_B + " ticket\n");
		Check(Said() == Lines{"SENT"} && Mock.Sent.size() == 1 && Mock.Sent[0].first == PLAYER_B && Mock.Sent[0].second == "ticket", "invitation sent");
		service.Feed("INVITE cccccccccccccccccccccccccccccccc ticket\n");
		Mock.Friends = {FRIEND_A};
		service.Feed(std::string("INVITE ") + ID_B + " ticket\n");
		Check(Said() == Lines{"UNSENT", "UNSENT"} && Mock.Sent.size() == 1, "only a current friend who plays is invited");
		Mock.Sending = Result::EOS_TimedOut;
		service.Feed(std::string("INVITE ") + ID_A + " ticket\n");
		Check(Said() == Lines{"UNSENT"}, "failed send reported");
	}
	Check(Mock.Registered == 0, "notifications removed");

	{
		Mock = {};
		auto service = Make();
		service.Start(100);
		Said();
		Arrive(PLAYER_A, "one", "ticket-1");
		Arrive(PLAYER_A, "one", "ticket-1");
		Arrive(PLAYER_A, "two", "ticket-2");
		Check(Mock.Finished.size() == 1 && Mock.Finished[0].first == "two" && Mock.Finished[0].second == Result::EOS_Canceled, "one invitation at a time");
		service.Tick(200);
		service.Tick(300);
		Check(Said() == Lines{"OFFER 1 ticket-1"}, "invitation offered once");
		service.Feed("ACCEPT 2\nACCEPT 1\nACCEPT 1\n");
		Check(Said() == Lines{"LOST 2", "JOIN 1", "LOST 1"} && Mock.Finished.back().second == Result::EOS_Success, "accepted once by number");

		Arrive(PLAYER_A, "three", "ticket-3");
		service.Tick(400);
		service.Feed("DECLINE 2\n");
		Check(Said() == Lines{"OFFER 2 ticket-3"} && Mock.Finished.back() == std::pair<std::string, Result>{"three", Result::EOS_Canceled}, "declined");

		Arrive(PLAYER_A, "four", "ticket-4");
		service.Tick(500);
		service.Tick(120'500);
		Said();
		service.Feed("ACCEPT 3\n");
		Check(Said() == Lines{"LOST 3"} && Mock.Finished.back().second == Result::EOS_Canceled, "expired invitation cannot be accepted");

		Arrive(PLAYER_A, "five", "ticket-5");
		service.Tick(120'600);
		Said();
		Mock.Friends.clear();
		service.Feed("ACCEPT 4\n");
		Check(Said() == Lines{"WITHDRAWN 4", "LOST 4"} && Mock.Finished.back().second == Result::EOS_Canceled, "former friend withdrawn");

		auto const before = Mock.Finished.size();
		Arrive(STRANGER, "six", "ticket-6");
		service.Tick(120'700);
		service.Tick(120'800);
		Check(Mock.Finished.size() == before + 1, "stranger refused");
		for (auto const & line : Said()) Check(line.starts_with("FRIENDS"), "stranger never shown");
		Arrive(PLAYER_A, "seven", "two words");
		Arrive(PLAYER_A, "eight", "line\nbreak");
		Check(Mock.Finished.size() == before + 3, "unprintable tickets refused");
	}

	{
		Mock = {};
		auto service = Make();
		service.Start(100);
		Said();
		Mock.Players[FRIEND_B] = PLAYER_B;
		Arrive(PLAYER_B, "new", "ticket");
		service.Tick(200);
		service.Tick(300);
		Check(Said() == Lines{LIST_AB, "OFFER 1 ticket"}, "list read again for a new player");
		Mock.LoggedOut = true;
		service.Tick(400);
		Check(Said() == Lines{"ERROR LOST"} && service.Failed(), "expired sign-in ends the service");
	}

	{
		Mock = {};
		Mock.Remembered = Result::EOS_NotFound;
		auto service = Make();
		service.Start(100);
		Check(Said() == Lines{"ERROR SIGNIN EOS_Test"} && !Mock.DeviceLogins, "no silent device login");
	}

	{
		Mock = {};
		Mock.KnownAccount = false;
		auto silent = Make();
		silent.Start(100);
		Check(Said() == Lines{"ERROR SIGNIN EOS_Test"} && !Mock.Links, "account joined only when asked");
		auto service = Make(AskType::ALWAYS);
		service.Start(100);
		Check(Said() == Lines{"SIGNIN", "READY", LIST_A} && Mock.DeviceLogins == 1 && Mock.Links == 1, "account joins this device's player");
		Check(Mock.Logins.back() == EOS_ELoginCredentialType::EOS_LCT_AccountPortal, "browser when asked");
	}

	{
		Mock = {};
		Mock.KnownAccount = false;
		Mock.Link = Result::EOS_InvalidUser;
		auto service = Make(AskType::ALWAYS);
		service.Start(100);
		Check(Said() == Lines{"SIGNIN", "ERROR LINK EOS_Test"}, "device of another account");
	}

	{
		Mock = {};
		Mock.Query = Result::EOS_InvalidUser;
		auto service = Make();
		service.Start(100);
		Check(Said() == Lines{"READY", "ERROR FRIENDS EOS_Test"}, "missing friends permission");
	}

	for (char const * bad : {"HELLO\n", "INVITE x\n", "ACCEPT\n", "ACCEPT 1x\n", "DECLINE 0\n", "a\tb\n"}) {
		Mock = {};
		auto service = Make();
		service.Start(100);
		Said();
		service.Feed(bad);
		Check(Said() == Lines{"ERROR PROTOCOL"}, "malformed command");
	}

	{
		Mock = {};
		Mock.Players[FRIEND_B] = PLAYER_B;
		Mock.Presence[FRIEND_A] = {EOS_Presence_EStatus::EOS_PS_Offline, ""};
		Mock.Presence[FRIEND_B] = {EOS_Presence_EStatus::EOS_PS_Online, "In Game Room"};
		auto service = Make(AskType::NEVER, true);
		service.Start(100);
		std::string const expected = std::string("FRIENDS ") + ID_B + ":42c3a9:1:" + To_Hex("In Game Room") + " " + ID_A + ":416e6e";
		Check(Said() == Lines{"READY", expected} && Mock.PresenceQueries == 2, "online friend sorted first with rich status");
		Mock.Presence[FRIEND_A] = {EOS_Presence_EStatus::EOS_PS_DoNotDisturb, ""};
		Presence_Change(FRIEND_A);
		std::string const both = std::string("FRIENDS ") + ID_A + ":416e6e:1:" + To_Hex("Busy") + " " + ID_B + ":42c3a9:1:" + To_Hex("In Game Room");
		Check(Said() == Lines{both}, "live presence change updates and re-sorts roster");
		Mock.Presence[FRIEND_B] = {EOS_Presence_EStatus::EOS_PS_Away, "\t\n"};
		Presence_Change(FRIEND_B);
		std::string const away = std::string("FRIENDS ") + ID_A + ":416e6e:1:" + To_Hex("Busy") + " " + ID_B + ":42c3a9:1:" + To_Hex("Away");
		Check(Said() == Lines{away}, "control-only rich text falls back to status");
	}
	Check(Mock.Registered == 0, "presence notification removed");

	if (!Failures) std::puts("epicfriends passed");
	return(Failures ? 1 : 0);
}
