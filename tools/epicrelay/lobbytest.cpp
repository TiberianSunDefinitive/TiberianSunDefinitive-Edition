// Drive the games at Epic offline against a small stand-in for its lobbies. As at Epic, answers come later.
#include "lobby.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

using Result = EOS_EResult;
using Status = EOS_ELobbyMemberStatus;
using Lines = std::vector<std::string>;

struct GameType
{
	std::string Id;
	EOS_ProductUserId Owner = nullptr;
	std::string Text;
	std::uint32_t Seats = 8;
	std::vector<std::pair<EOS_ProductUserId, std::string>> Members;		// Each with his key.
	std::string Region;
};

// Everything that has to be given back.
std::set<void const *> Handles;

struct CountedType
{
	CountedType(void) {Handles.insert(this);}
	~CountedType(void) {Handles.erase(this);}
};

struct EOS_LobbyDetailsHandle : CountedType {GameType Game;};
struct EOS_LobbySearchHandle : CountedType {std::vector<GameType> Games;};
struct EOS_LobbyModificationHandle : CountedType {GameType Game;};
struct EOS_PresenceModificationHandle : CountedType
{
	EOS_Presence_EStatus Status = EOS_Presence_EStatus::EOS_PS_Offline;
	std::string RichText;
	std::map<std::string, std::string> Records;
	std::set<std::string> Deleted;
};

namespace {

struct AttributeType : EOS_Lobby_Attribute, CountedType
{
	EOS_Lobby_AttributeData Content{};
	std::string Text;
};
struct InfoType : EOS_LobbyDetails_Info, CountedType {std::string Id;};
struct UserType : EOS_UserInfo, CountedType {std::string Text; std::string CountryText;};
struct PresenceInfoType : EOS_Presence_Info, CountedType
{
	std::string Rich;
	std::vector<std::pair<std::string, std::string>> Pairs;
	std::vector<EOS_Presence_DataRecord> Data;
};

struct PresenceMockType
{
	EOS_Presence_EStatus Status = EOS_Presence_EStatus::EOS_PS_Offline;
	std::string RichText;
	std::map<std::string, std::string> Records;
};

template <typename Handle>
Handle Make(std::uintptr_t number) {return(reinterpret_cast<Handle>(number));}

auto const LOCAL = Make<EOS_ProductUserId>(1);
auto const ANN = Make<EOS_ProductUserId>(2);
auto const BOB = Make<EOS_ProductUserId>(3);
auto const CID = Make<EOS_ProductUserId>(4);
auto const SELF = Make<EOS_EpicAccountId>(1);
std::string const ID_LOCAL = "00000000000000000000000000000001";
std::string const ID_ANN = "00000000000000000000000000000002";
std::string const ID_BOB = "00000000000000000000000000000003";
std::string const KEY_LOCAL(128, '1');
std::string const KEY_ANN(128, 'a');
std::string const KEY_BOB(128, 'b');
int Failures = 0;


struct DoubleType
{
	Lines Output;
	std::vector<std::function<void(void)>> Answers;		// What Epic will say at the next tick.
	bool Hold = false;
	std::map<std::string, GameType> Games;
	int Finds = 0;
	int Entries = 0;
	int Updates = 0;
	int Leaves = 0;
	int NameQueries = 0;
	int Notices = 0;
	Result Find = Result::EOS_Success;
	Result Entry = Result::EOS_Success;
	Result Update = Result::EOS_Success;
	Result Leave = Result::EOS_Success;
	Result Name = Result::EOS_Success;
	std::set<EOS_EpicAccountId> Friends{Make<EOS_EpicAccountId>(3)};
	std::vector<EOS_ProductUserId> Kicks;
	std::map<EOS_EpicAccountId, std::string> Countries;
	std::map<EOS_EpicAccountId, PresenceMockType> Presences;
	int PresenceSets = 0;
	int PresenceQueries = 0;
	Result PresenceSet = Result::EOS_Success;
	void * Session = nullptr;
	EOS_Lobby_OnLobbyMemberUpdateReceivedCallback Changed = nullptr;
	EOS_Lobby_OnLobbyMemberStatusReceivedCallback Moved = nullptr;
	EOS_Presence_OnPresenceChangedCallback PresenceChanged = nullptr;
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


// Everything that happens until a time, with nothing left to say at the end of it.
Lines Run(LobbyClass & lobby, std::uint64_t until)
{
	static std::uint64_t now = 0;
	if (until < now) now = until;
	for (int last = 0; last < 4; now < until ? now = std::min(now + 100, until) : ++last) {
		if (!Mock.Hold) for (auto const & answer : std::exchange(Mock.Answers, {})) answer();
		lobby.Tick(now);
	}
	return(std::exchange(Mock.Output, Lines()));
}


Lines Say(LobbyClass & lobby, std::string const & line, std::uint64_t until)
{
	Check(lobby.Command(line), line.c_str());
	return(Run(lobby, until));
}


Lines Start(LobbyClass & lobby)
{
	Check(lobby.Begin(LOCAL, SELF, 1000), "start");
	return(Run(lobby, 1000));
}


void Notice(std::string const & id, EOS_ProductUserId player, Status status)
{
	EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo const info{Mock.Session, id.c_str(), player, status};
	Mock.Moved(&info);
}


void Notice(std::string const & id, EOS_ProductUserId player)
{
	EOS_Lobby_LobbyMemberUpdateReceivedCallbackInfo const info{Mock.Session, id.c_str(), player};
	Mock.Changed(&info);
}


// This player opens a game, which Epic calls "own-1" and so on.
Lines Host(LobbyClass & lobby)
{
	return(Say(lobby, "HOST 4 " + KEY_LOCAL + " My game", 1000));
}


// Ann's game with Bob in it, which this player joins.
Lines Join(LobbyClass & lobby)
{
	Mock.Games["ann"] = {"ann", ANN, "Ann's game", 8, {{ANN, KEY_ANN}, {BOB, KEY_BOB}}};
	Check(Say(lobby, "SEARCH", 1000) == Lines{"GAME ann " + ID_ANN + " 2 1 Ann's game", "LISTED 1"}, "Ann's game");
	return(Say(lobby, "JOIN ann " + KEY_LOCAL, 1000));
}

}


EOS_Bool EOS_CALL EOS_EResult_IsOperationComplete(Result result) {return(result != Result::EOS_OperationWillRetry);}


char const * EOS_CALL EOS_EResult_ToString(Result result)
{
	return(result == Result::EOS_TooManyRequests ? "EOS_TooManyRequests" : "EOS_Test");
}


// The sign-in belongs to the relay.
void EOS_CALL EOS_Connect_CreateDeviceId(EOS_HConnect, EOS_Connect_CreateDeviceIdOptions const *, void *, EOS_Connect_OnCreateDeviceIdCallback) {}
void EOS_CALL EOS_Connect_Login(EOS_HConnect, EOS_Connect_LoginOptions const *, void *, EOS_Connect_OnLoginCallback) {}
void EOS_CALL EOS_Connect_CreateUser(EOS_HConnect, EOS_Connect_CreateUserOptions const *, void *, EOS_Connect_OnCreateUserCallback) {}


Result EOS_CALL EOS_ProductUserId_ToString(EOS_ProductUserId id, char * text, int32_t * size)
{
	*size = std::snprintf(text, *size, "%032llX", static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(id))) + 1;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_EpicAccountId_ToString(EOS_EpicAccountId id, char * text, int32_t * size)
{
	return(EOS_ProductUserId_ToString(reinterpret_cast<EOS_ProductUserId>(id), text, size));
}


EOS_EpicAccountId EOS_CALL EOS_EpicAccountId_FromString(char const * text)
{
	return(Make<EOS_EpicAccountId>(std::strtoull(text, nullptr, 16)));
}


void EOS_CALL EOS_Friends_QueryFriends(EOS_HFriends, EOS_Friends_QueryFriendsOptions const *, void * context, EOS_Friends_OnQueryFriendsCallback done)
{
	Mock.Answers.push_back([=] {
		EOS_Friends_QueryFriendsCallbackInfo info{Result::EOS_Success, context, SELF};
		done(&info);
	});
}


int32_t EOS_CALL EOS_Friends_GetFriendsCount(EOS_HFriends, EOS_Friends_GetFriendsCountOptions const *) {return(static_cast<int32_t>(Mock.Friends.size()));}


EOS_EpicAccountId EOS_CALL EOS_Friends_GetFriendAtIndex(EOS_HFriends, EOS_Friends_GetFriendAtIndexOptions const * options)
{
	return(*std::next(Mock.Friends.begin(), options->Index));
}


EOS_EFriendsStatus EOS_CALL EOS_Friends_GetStatus(EOS_HFriends, EOS_Friends_GetStatusOptions const * options)
{
	return(Mock.Friends.contains(options->TargetUserId) ? EOS_EFriendsStatus::EOS_FS_Friends : EOS_EFriendsStatus::EOS_FS_NotFriends);
}


EOS_NotificationId EOS_CALL EOS_Friends_AddNotifyFriendsUpdate(EOS_HFriends, EOS_Friends_AddNotifyFriendsUpdateOptions const *, void *,
	EOS_Friends_OnFriendsUpdateCallback const)
{
	return(++Mock.Notices);
}


void EOS_CALL EOS_Friends_RemoveNotifyFriendsUpdate(EOS_HFriends, EOS_NotificationId) {--Mock.Notices;}


void EOS_CALL EOS_Connect_QueryExternalAccountMappings(EOS_HConnect, EOS_Connect_QueryExternalAccountMappingsOptions const *, void * context,
	EOS_Connect_OnQueryExternalAccountMappingsCallback done)
{
	Mock.Answers.push_back([=] {
		EOS_Connect_QueryExternalAccountMappingsCallbackInfo info{Result::EOS_Success, context, LOCAL};
		done(&info);
	});
}


EOS_ProductUserId EOS_CALL EOS_Connect_GetExternalAccountMapping(EOS_HConnect, EOS_Connect_GetExternalAccountMappingsOptions const * options)
{
	return(reinterpret_cast<EOS_ProductUserId>(EOS_EpicAccountId_FromString(options->TargetExternalUserId)));
}


void EOS_CALL EOS_Connect_QueryProductUserIdMappings(EOS_HConnect, EOS_Connect_QueryProductUserIdMappingsOptions const * options, void * context,
	EOS_Connect_OnQueryProductUserIdMappingsCallback done)
{
	Check(options->LocalUserId == LOCAL && !std::count(options->ProductUserIds, options->ProductUserIds + options->ProductUserIdCount, LOCAL), "others only");
	Mock.Answers.push_back([=] {
		EOS_Connect_QueryProductUserIdMappingsCallbackInfo info{Result::EOS_Success, context, LOCAL};
		done(&info);
	});
}


Result EOS_CALL EOS_Connect_GetProductUserIdMapping(EOS_HConnect, EOS_Connect_GetProductUserIdMappingOptions const * options, char * text, int32_t * size)
{
	return(EOS_ProductUserId_ToString(options->TargetProductUserId, text, size));
}


void EOS_CALL EOS_UserInfo_QueryUserInfo(EOS_HUserInfo, EOS_UserInfo_QueryUserInfoOptions const * options, void * context, EOS_UserInfo_OnQueryUserInfoCallback done)
{
	++Mock.NameQueries;
	Mock.Answers.push_back([=, target = options->TargetUserId] {
		EOS_UserInfo_QueryUserInfoCallbackInfo info{Mock.Name, context, SELF, target};
		done(&info);
	});
}


Result EOS_CALL EOS_UserInfo_CopyUserInfo(EOS_HUserInfo, EOS_UserInfo_CopyUserInfoOptions const * options, EOS_UserInfo ** out)
{
	auto const user = new UserType{};
	user->Text = "P" + std::to_string(reinterpret_cast<std::uintptr_t>(options->TargetUserId));
	user->DisplayName = user->Text.c_str();
	if (auto const found = Mock.Countries.find(options->TargetUserId); found != Mock.Countries.end()) {
		user->CountryText = found->second;
		user->Country = user->CountryText.c_str();
	}
	*out = user;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_UserInfo_Release(EOS_UserInfo * info) {delete static_cast<UserType *>(info);}


EOS_NotificationId EOS_CALL EOS_Presence_AddNotifyOnPresenceChanged(EOS_HPresence, EOS_Presence_AddNotifyOnPresenceChangedOptions const *, void * context,
	EOS_Presence_OnPresenceChangedCallback const done)
{
	Mock.Session = context;
	Mock.PresenceChanged = done;
	return(++Mock.Notices);
}


void EOS_CALL EOS_Presence_RemoveNotifyOnPresenceChanged(EOS_HPresence, EOS_NotificationId) {--Mock.Notices;}


void EOS_CALL EOS_Presence_QueryPresence(EOS_HPresence, EOS_Presence_QueryPresenceOptions const * options, void * context,
	EOS_Presence_OnQueryPresenceCompleteCallback const done)
{
	++Mock.PresenceQueries;
	Mock.Answers.push_back([=, target = options->TargetUserId] {
		EOS_Presence_QueryPresenceCallbackInfo info{};
		info.ResultCode = Result::EOS_Success;
		info.ClientData = context;
		info.LocalUserId = SELF;
		info.TargetUserId = target;
		done(&info);
	});
}


Result EOS_CALL EOS_Presence_CopyPresence(EOS_HPresence, EOS_Presence_CopyPresenceOptions const * options, EOS_Presence_Info ** out)
{
	auto const found = Mock.Presences.find(options->TargetUserId);
	if (found == Mock.Presences.end()) return(Result::EOS_NotFound);
	auto const info = new PresenceInfoType{};
	info->ApiVersion = EOS_PRESENCE_INFO_API_LATEST;
	info->Status = found->second.Status;
	info->UserId = options->TargetUserId;
	info->Rich = found->second.RichText;
	info->RichText = info->Rich.empty() ? nullptr : info->Rich.c_str();
	for (auto const & [k, v] : found->second.Records) info->Pairs.emplace_back(k, v);
	for (auto const & [k, v] : info->Pairs) info->Data.push_back({EOS_PRESENCE_DATARECORD_API_LATEST, k.c_str(), v.c_str()});
	info->RecordsCount = static_cast<std::int32_t>(info->Data.size());
	info->Records = info->Data.empty() ? nullptr : info->Data.data();
	*out = info;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Presence_Info_Release(EOS_Presence_Info * info) {delete static_cast<PresenceInfoType *>(info);}


Result EOS_CALL EOS_Presence_CreatePresenceModification(EOS_HPresence, EOS_Presence_CreatePresenceModificationOptions const *, EOS_HPresenceModification * out)
{
	auto const mod = new EOS_PresenceModificationHandle;
	if (auto const found = Mock.Presences.find(SELF); found != Mock.Presences.end()) {
		mod->Status = found->second.Status;
		mod->RichText = found->second.RichText;
		mod->Records = found->second.Records;
	}
	*out = mod;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_PresenceModification_SetStatus(EOS_HPresenceModification mod, EOS_PresenceModification_SetStatusOptions const * options)
{
	mod->Status = options->Status;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_PresenceModification_SetRawRichText(EOS_HPresenceModification mod, EOS_PresenceModification_SetRawRichTextOptions const * options)
{
	mod->RichText = options->RichText ? options->RichText : "";
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_PresenceModification_SetData(EOS_HPresenceModification mod, EOS_PresenceModification_SetDataOptions const * options)
{
	for (std::int32_t i = 0; i < options->RecordsCount; ++i) {
		mod->Records[options->Records[i].Key] = options->Records[i].Value;
		mod->Deleted.erase(options->Records[i].Key);
	}
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_PresenceModification_DeleteData(EOS_HPresenceModification mod, EOS_PresenceModification_DeleteDataOptions const * options)
{
	for (std::int32_t i = 0; i < options->RecordsCount; ++i) {
		mod->Records.erase(options->Records[i].Key);
		mod->Deleted.insert(options->Records[i].Key);
	}
	return(Result::EOS_Success);
}


void EOS_CALL EOS_PresenceModification_Release(EOS_HPresenceModification mod) {delete mod;}


void EOS_CALL EOS_Presence_SetPresence(EOS_HPresence, EOS_Presence_SetPresenceOptions const * options, void * context,
	EOS_Presence_SetPresenceCompleteCallback const done)
{
	++Mock.PresenceSets;
	PresenceMockType next{options->PresenceModificationHandle->Status, options->PresenceModificationHandle->RichText,
		options->PresenceModificationHandle->Records};
	Mock.Answers.push_back([=] {
		if (Mock.PresenceSet == Result::EOS_Success) Mock.Presences[SELF] = next;
		EOS_Presence_SetPresenceCallbackInfo info{};
		info.ResultCode = Mock.PresenceSet;
		info.ClientData = context;
		info.LocalUserId = SELF;
		done(&info);
	});
}


EOS_NotificationId EOS_CALL EOS_Lobby_AddNotifyLobbyMemberUpdateReceived(EOS_HLobby, EOS_Lobby_AddNotifyLobbyMemberUpdateReceivedOptions const *, void * context,
	EOS_Lobby_OnLobbyMemberUpdateReceivedCallback const done)
{
	Mock.Session = context;
	Mock.Changed = done;
	return(++Mock.Notices);
}


EOS_NotificationId EOS_CALL EOS_Lobby_AddNotifyLobbyMemberStatusReceived(EOS_HLobby, EOS_Lobby_AddNotifyLobbyMemberStatusReceivedOptions const *, void *,
	EOS_Lobby_OnLobbyMemberStatusReceivedCallback const done)
{
	Mock.Moved = done;
	return(++Mock.Notices);
}


void EOS_CALL EOS_Lobby_RemoveNotifyLobbyMemberUpdateReceived(EOS_HLobby, EOS_NotificationId) {--Mock.Notices;}
void EOS_CALL EOS_Lobby_RemoveNotifyLobbyMemberStatusReceived(EOS_HLobby, EOS_NotificationId) {--Mock.Notices;}


Result EOS_CALL EOS_Lobby_CreateLobbySearch(EOS_HLobby, EOS_Lobby_CreateLobbySearchOptions const * options, EOS_HLobbySearch * out)
{
	Check(options->MaxResults == 200, "as many as Epic gives");
	*out = new EOS_LobbySearchHandle;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_LobbySearch_SetParameter(EOS_HLobbySearch, EOS_LobbySearch_SetParameterOptions const * options)
{
	Check(!std::strcmp(options->Parameter->Key, "bucket") && !std::strcmp(options->Parameter->Value.AsUtf8, "OpenTS1")
		&& options->ComparisonOp == EOS_EComparisonOp::EOS_CO_EQUAL, "only games of ours");
	return(Result::EOS_Success);
}


void EOS_CALL EOS_LobbySearch_Find(EOS_HLobbySearch search, EOS_LobbySearch_FindOptions const *, void * context, EOS_LobbySearch_OnFindCallback const done)
{
	++Mock.Finds;
	Mock.Answers.push_back([=] {
		if (Mock.Find == Result::EOS_Success) for (auto const & [id, game] : Mock.Games) search->Games.push_back(game);
		EOS_LobbySearch_FindCallbackInfo info{Mock.Find, context};
		done(&info);
	});
}


uint32_t EOS_CALL EOS_LobbySearch_GetSearchResultCount(EOS_HLobbySearch search, EOS_LobbySearch_GetSearchResultCountOptions const *)
{
	return(static_cast<uint32_t>(search->Games.size()));
}


Result EOS_CALL EOS_LobbySearch_CopySearchResultByIndex(EOS_HLobbySearch search, EOS_LobbySearch_CopySearchResultByIndexOptions const * options, EOS_HLobbyDetails * out)
{
	*out = new EOS_LobbyDetailsHandle{{}, search->Games[options->LobbyIndex]};
	return(Result::EOS_Success);
}


void EOS_CALL EOS_LobbySearch_Release(EOS_HLobbySearch search) {delete search;}


Result EOS_CALL EOS_Lobby_CopyLobbyDetailsHandle(EOS_HLobby, EOS_Lobby_CopyLobbyDetailsHandleOptions const * options, EOS_HLobbyDetails * out)
{
	auto const game = Mock.Games.find(options->LobbyId);
	if (game == Mock.Games.end()) return(Result::EOS_NotFound);
	*out = new EOS_LobbyDetailsHandle{{}, game->second};
	return(Result::EOS_Success);
}


void EOS_CALL EOS_LobbyDetails_Release(EOS_HLobbyDetails details) {delete details;}


Result EOS_CALL EOS_LobbyDetails_CopyInfo(EOS_HLobbyDetails details, EOS_LobbyDetails_CopyInfoOptions const *, EOS_LobbyDetails_Info ** out)
{
	auto const info = new InfoType{};
	info->Id = details->Game.Id;
	info->LobbyId = info->Id.c_str();
	info->LobbyOwnerUserId = details->Game.Owner;
	info->MaxMembers = details->Game.Seats;
	info->AvailableSlots = details->Game.Seats - static_cast<uint32_t>(details->Game.Members.size());
	*out = info;
	return(Result::EOS_Success);
}


void EOS_CALL EOS_LobbyDetails_Info_Release(EOS_LobbyDetails_Info * info) {delete static_cast<InfoType *>(info);}


namespace {

Result Copy(std::string const & text, EOS_Lobby_Attribute ** out)
{
	if (text.empty()) return(Result::EOS_NotFound);
	auto const attribute = new AttributeType{};
	attribute->Text = text;
	attribute->Content.Value.AsUtf8 = attribute->Text.c_str();
	attribute->Content.ValueType = EOS_ELobbyAttributeType::EOS_AT_STRING;
	attribute->Data = &attribute->Content;
	*out = attribute;
	return(Result::EOS_Success);
}

}


Result EOS_CALL EOS_LobbyDetails_CopyAttributeByKey(EOS_HLobbyDetails details, EOS_LobbyDetails_CopyAttributeByKeyOptions const * options, EOS_Lobby_Attribute ** out)
{
	if (!std::strcmp(options->AttrKey, "GAME")) return(Copy(details->Game.Text, out));
	if (!std::strcmp(options->AttrKey, "REGION")) return(Copy(details->Game.Region, out));
	Check(false, "known lobby attribute");
	return(Result::EOS_NotFound);
}


Result EOS_CALL EOS_LobbyDetails_CopyMemberAttributeByKey(EOS_HLobbyDetails details, EOS_LobbyDetails_CopyMemberAttributeByKeyOptions const * options,
	EOS_Lobby_Attribute ** out)
{
	Check(!std::strcmp(options->AttrKey, "KEY"), "a member's key");
	for (auto const & [player, key] : details->Game.Members) if (player == options->TargetUserId) return(Copy(key, out));
	return(Result::EOS_NotFound);
}


void EOS_CALL EOS_Lobby_Attribute_Release(EOS_Lobby_Attribute * attribute) {delete static_cast<AttributeType *>(attribute);}


uint32_t EOS_CALL EOS_LobbyDetails_GetMemberCount(EOS_HLobbyDetails details, EOS_LobbyDetails_GetMemberCountOptions const *)
{
	return(static_cast<uint32_t>(details->Game.Members.size()));
}


EOS_ProductUserId EOS_CALL EOS_LobbyDetails_GetMemberByIndex(EOS_HLobbyDetails details, EOS_LobbyDetails_GetMemberByIndexOptions const * options)
{
	return(details->Game.Members[options->MemberIndex].first);
}


void EOS_CALL EOS_Lobby_CreateLobby(EOS_HLobby, EOS_Lobby_CreateLobbyOptions const * options, void * context, EOS_Lobby_OnCreateLobbyCallback const done)
{
	Check(options->LocalUserId == LOCAL && !std::strcmp(options->BucketId, "OpenTS1") && options->PermissionLevel == EOS_ELobbyPermissionLevel::EOS_LPL_PUBLICADVERTISED
		&& options->bDisableHostMigration && options->bRejoinAfterKickRequiresInvite && !options->bAllowInvites && !options->bPresenceEnabled
		&& !options->bEnableRTCRoom && !options->bEnableJoinById, "an open lobby and nothing else");
	std::string const id = "own-" + std::to_string(++Mock.Entries);
	Mock.Answers.push_back([=, seats = options->MaxLobbyMembers] {
		if (Mock.Entry == Result::EOS_Success) Mock.Games[id] = {id, LOCAL, "", seats, {{LOCAL, ""}}};
		EOS_Lobby_CreateLobbyCallbackInfo info{Mock.Entry, context, id.c_str()};
		done(&info);
	});
}


void EOS_CALL EOS_Lobby_JoinLobby(EOS_HLobby, EOS_Lobby_JoinLobbyOptions const * options, void * context, EOS_Lobby_OnJoinLobbyCallback const done)
{
	++Mock.Entries;
	Mock.Answers.push_back([=, details = options->LobbyDetailsHandle] {
		Check(Handles.contains(static_cast<CountedType const *>(details)), "the handle lasts until Epic is done with it");
		std::string const id = details->Game.Id;
		if (Mock.Entry == Result::EOS_Success) Mock.Games[id].Members.push_back({LOCAL, ""});
		EOS_Lobby_JoinLobbyCallbackInfo info{Mock.Entry, context, id.c_str()};
		done(&info);
	});
}


void EOS_CALL EOS_Lobby_DestroyLobby(EOS_HLobby, EOS_Lobby_DestroyLobbyOptions const * options, void * context, EOS_Lobby_OnDestroyLobbyCallback const done)
{
	++Mock.Leaves;
	Mock.Answers.push_back([=, id = std::string(options->LobbyId)] {
		Check(Mock.Games[id].Owner == LOCAL, "only the owner destroys a game");
		if (Mock.Leave == Result::EOS_Success) Mock.Games.erase(id);
		EOS_Lobby_DestroyLobbyCallbackInfo info{Mock.Leave, context, id.c_str()};
		done(&info);
	});
}


void EOS_CALL EOS_Lobby_LeaveLobby(EOS_HLobby, EOS_Lobby_LeaveLobbyOptions const * options, void * context, EOS_Lobby_OnLeaveLobbyCallback const done)
{
	++Mock.Leaves;
	Mock.Answers.push_back([=, id = std::string(options->LobbyId)] {
		std::erase_if(Mock.Games[id].Members, [](auto const & member) {return(member.first == LOCAL);});
		EOS_Lobby_LeaveLobbyCallbackInfo info{Mock.Leave, context, id.c_str()};
		done(&info);
	});
}


Result EOS_CALL EOS_Lobby_UpdateLobbyModification(EOS_HLobby, EOS_Lobby_UpdateLobbyModificationOptions const * options, EOS_HLobbyModification * out)
{
	*out = new EOS_LobbyModificationHandle;
	(*out)->Game.Id = options->LobbyId;
	(*out)->Game.Seats = 0;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_LobbyModification_SetMaxMembers(EOS_HLobbyModification change, EOS_LobbyModification_SetMaxMembersOptions const * options)
{
	change->Game.Seats = options->MaxMembers;
	return(Result::EOS_Success);
}


Result EOS_CALL EOS_LobbyModification_AddAttribute(EOS_HLobbyModification change, EOS_LobbyModification_AddAttributeOptions const * options)
{
	Check(options->Visibility == EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC, "public attribute");
	if (!std::strcmp(options->Attribute->Key, "GAME")) {
		change->Game.Text = options->Attribute->Value.AsUtf8;
		return(Result::EOS_Success);
	}
	if (!std::strcmp(options->Attribute->Key, "REGION")) {
		change->Game.Region = options->Attribute->Value.AsUtf8;
		return(Result::EOS_Success);
	}
	Check(false, "public text or region");
	return(Result::EOS_InvalidParameters);
}


Result EOS_CALL EOS_LobbyModification_AddMemberAttribute(EOS_HLobbyModification change, EOS_LobbyModification_AddMemberAttributeOptions const * options)
{
	Check(!std::strcmp(options->Attribute->Key, "KEY") && options->Visibility == EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC, "public key");
	change->Game.Members.push_back({LOCAL, options->Attribute->Value.AsUtf8});
	return(Result::EOS_Success);
}


void EOS_CALL EOS_Lobby_UpdateLobby(EOS_HLobby, EOS_Lobby_UpdateLobbyOptions const * options, void * context, EOS_Lobby_OnUpdateLobbyCallback const done)
{
	++Mock.Updates;
	Mock.Answers.push_back([=, change = options->LobbyModificationHandle->Game] {
		auto const game = Mock.Games.find(change.Id);
		if (game != Mock.Games.end() && Mock.Update == Result::EOS_Success) {
			bool const owner = game->second.Owner == LOCAL;
			Check(owner == (change.Seats != 0) && owner == !change.Text.empty(), "only the owner changes the game");
			if (owner) {
				Check(change.Seats >= game->second.Members.size(), "no fewer seats than players");
				game->second.Seats = change.Seats;
				game->second.Text = change.Text;
				if (!change.Region.empty()) game->second.Region = change.Region;
			}
			for (auto & member : game->second.Members) if (member.first == LOCAL && !change.Members.empty()) member.second = change.Members[0].second;
		}
		EOS_Lobby_UpdateLobbyCallbackInfo info{Mock.Update, context, change.Id.c_str()};
		done(&info);
	});
}


void EOS_CALL EOS_LobbyModification_Release(EOS_HLobbyModification change) {delete change;}


void EOS_CALL EOS_Lobby_KickMember(EOS_HLobby, EOS_Lobby_KickMemberOptions const * options, void *, EOS_Lobby_OnKickMemberCallback const)
{
	Mock.Kicks.push_back(options->TargetUserId);
}


namespace {

void Test_Search(void)
{
	Mock = {};
	LobbyClass lobby({}, Write);
	Check(Start(lobby) == Lines{"ME 5031"}, "the player's own name");
	Mock.Games = {
		{"a", {"a", ANN, "Text with spaces", 8, {{ANN, ""}, {CID, ""}}}},
		{"b", {"b", ANN, "Friend inside", 4, {{ANN, ""}, {BOB, ""}, {CID, ""}}}},
		{"c", {"c", BOB, "Friend's own", 4, {{BOB, ""}}}},
		{"d", {"d", LOCAL, "My own", 4, {{LOCAL, ""}}}},
		{"e", {"e", ANN, "", 4, {{ANN, ""}}}},
		{"f", {"f", ANN, "Two\nlines", 4, {{ANN, ""}}}},
		{"g", {"g", ANN, std::string(1001, 'x'), 4, {{ANN, ""}}}},
		{"h", {"h h", ANN, "Bad ID", 4, {{ANN, ""}}}},
		{"i", {"i", nullptr, "Nobody's", 4, {{ANN, ""}}}},
		{"j", {"a", ANN, "Twice", 4, {{ANN, ""}}}},
	};
	Lines const list{"GAME a " + ID_ANN + " 2 0 Text with spaces", "GAME b " + ID_ANN + " 3 1 Friend inside", "GAME c " + ID_BOB + " 1 1 Friend's own", "LISTED 3"};
	Mock.Hold = true;
	Check(Say(lobby, "SEARCH", 1100).empty() && Say(lobby, "SEARCH", 1200).empty(), "Epic is asked");
	Mock.Hold = false;
	Check(Run(lobby, 1300) == list && Mock.Finds == 1, "one answer, with the games that are in order");
	Check(Handles.size() == 4, "only what joining needs is kept");
	Mock.Games.clear();
	Check(Say(lobby, "SEARCH", 3400).empty() && Mock.Finds == 1, "a search waits its turn");
	Check(Run(lobby, 3500) == Lines{"LISTED 0"} && Mock.Finds == 2, "and is answered then");
	Mock.Find = Result::EOS_NotFound;
	Check(Say(lobby, "SEARCH", 6000) == Lines{"LISTED 0"}, "nothing found is an empty list");
	Mock.Find = Result::EOS_TooManyRequests;
	Check(Say(lobby, "SEARCH", 8500) == Lines{"UNLISTED EOS_TooManyRequests"}, "too many requests");
	Mock.Find = Result::EOS_Success;
	Check(Say(lobby, "SEARCH", 18'400).empty(), "a longer pause");
	Check(Run(lobby, 18'500) == Lines{"LISTED 0"}, "after which it goes on");
	{
		Mock = {};
		LobbyClass early({}, Write);
		Mock.Games["c"] = {"c", BOB, "Friend's own", 4, {{BOB, ""}}};
		Check(early.Begin(LOCAL, SELF, 1000) && Say(early, "SEARCH", 1000) == Lines{"ME 5031", "GAME c " + ID_BOB + " 1 1 Friend's own", "LISTED 1"},
			"friends are known from the first list on");
	}
	Mock = {};
	Mock.Hold = true;
	LobbyClass alone({}, Write);
	Check(alone.Begin(LOCAL, SELF, 1000) && Say(alone, "SEARCH", 3400).empty() && !Mock.Finds, "the first search waits for the friends");
	Run(alone, 3500);
	Check(Mock.Finds == 1, "but not for long");
}


void Test_Host(void)
{
	Mock = {};
	LobbyClass lobby({}, Write);
	Start(lobby);
	std::string const text = "HOST 4 " + KEY_LOCAL + " My game";
	Check(lobby.Command(text) && lobby.Command("TELL 5 Told early") && !lobby.Command(text) && !lobby.Command("SEARCH") && !lobby.Command("JOIN x " + KEY_LOCAL), "one game at a time");
	Check(Run(lobby, 1000) == Lines{"LOBBY own-1 " + ID_LOCAL, "MEMBER " + ID_LOCAL + " " + KEY_LOCAL}, "a game is opened");
	GameType & game = Mock.Games["own-1"];
	Check(Mock.Updates == 1 && game.Text == "Told early" && game.Seats == 5 && game.Members[0].second == KEY_LOCAL, "all of it in one update");

	Check(Say(lobby, "TELL 4 One", 1100).empty() && Say(lobby, "TELL 6 Two", 2400).empty() && Mock.Updates == 1, "not at once");
	Check(Run(lobby, 2500).empty() && Mock.Updates == 2 && game.Text == "Two" && game.Seats == 6, "only the latest news");
	Mock.Update = Result::EOS_TimedOut;
	Say(lobby, "TELL 6 Three", 4000);
	Check(Mock.Updates == 3 && game.Text == "Two", "a refused update");
	Mock.Update = Result::EOS_TooManyRequests;
	Run(lobby, 5500);
	Check(Mock.Updates == 4, "tried again");
	Mock.Update = Result::EOS_Success;
	Run(lobby, 15'400);
	Check(Mock.Updates == 4 && Run(lobby, 15'500).empty() && Mock.Updates == 5 && game.Text == "Three", "and later when there were too many");
	Mock.Update = Result::EOS_NoChange;
	Say(lobby, "TELL 6 Three", 30'000);
	Check(Mock.Updates == 6, "nothing new is as good as stored");
	Mock.Update = Result::EOS_Success;

	// Ann is known once her key is, and then by name.
	game.Members.push_back({ANN, ""});
	Notice("own-1", ANN, Status::EOS_LMS_JOINED);
	Check(Run(lobby, 30'100).empty(), "no member without a key");
	game.Members[1].second = "no key";
	Notice("own-1", ANN);
	Check(Run(lobby, 30'200).empty(), "nor with a wrong one");
	Mock.Name = Result::EOS_TimedOut;
	game.Members[1].second = KEY_ANN;
	Notice("own-1", ANN);
	Check(Run(lobby, 30'300) == Lines{"MEMBER " + ID_ANN + " " + KEY_ANN}, "a member");
	Mock.Name = Result::EOS_Success;
	Check(Run(lobby, 35'300) == Lines{"NAME " + ID_ANN + " 5032"}, "his name at the second try");
	Mock.Name = Result::EOS_TimedOut;
	Mock.NameQueries = 0;
	game.Members.push_back({BOB, KEY_BOB});
	Check(Run(lobby, 61'000) == Lines{"MEMBER " + ID_BOB + " " + KEY_BOB} && Mock.NameQueries == 5, "found without a notice, and without a name");
	Mock.Name = Result::EOS_Success;
	Say(lobby, "TELL 2 Closed", 62'000);
	Check(game.Seats == 3, "never fewer seats than players");

	game.Members[1].second = KEY_BOB;
	Notice("own-1", ANN);
	Check(Run(lobby, 62'100) == Lines{"GONE " + ID_ANN, "MEMBER " + ID_ANN + " " + KEY_BOB, "NAME " + ID_ANN + " 5032"}, "another key is another player");
	Say(lobby, "KICK " + ID_LOCAL, 62'200);
	Say(lobby, "KICK 00000000000000000000000000000009", 62'200);
	Check(Mock.Kicks.empty(), "nobody to put out");
	Say(lobby, "KICK " + ID_ANN, 62'200);
	Check(Mock.Kicks == std::vector{ANN}, "a member is put out");
	game.Members.erase(game.Members.begin() + 1);
	Notice("own-1", ANN, Status::EOS_LMS_KICKED);
	Check(Run(lobby, 62'300) == Lines{"GONE " + ID_ANN}, "and gone");

	Mock.Leave = Result::EOS_TimedOut;
	lobby.Leave();
	Check(Run(lobby, 62'400).empty() && !lobby.Is_Out(), "leaving goes on behind it");
	Mock.Leave = Result::EOS_Success;
	Check(Run(lobby, 64'000).empty() && lobby.Is_Out() && Mock.Leaves == 2 && Mock.Games.empty(), "the owner destroys his game");
	Check(Say(lobby, "TELL 4 Nothing", 64'000).empty() && Say(lobby, "KICK " + ID_ANN, 64'000).empty(), "no game to tell of");
	Check(Say(lobby, "SEARCH", 64'000) == Lines{"LISTED 0"}, "back at the list");
	Check(Say(lobby, text, 64'000).front() == "LOBBY own-2 " + ID_LOCAL, "another game");
	Mock.Entry = Result::EOS_TooManyRequests;
	lobby.Leave();
	Check(Say(lobby, text, 65'000) == Lines{"REFUSED EOS_TooManyRequests"} && lobby.Is_Out(), "Epic opens no game");
}


// One who never stores a key is put out, for the game cannot see that he takes up a place.
void Test_Silent_Member(void)
{
	Mock = {};
	LobbyClass lobby({}, Write);
	Start(lobby);
	Say(lobby, "HOST 4 " + KEY_LOCAL + " My game", 1000);
	Mock.Games["own-1"].Members.push_back({ANN, ""});
	Notice("own-1", ANN, Status::EOS_LMS_JOINED);
	Check(Run(lobby, 45'000).empty() && Mock.Kicks.empty(), "he has time");
	Check(Run(lobby, 52'000).empty() && Mock.Kicks == std::vector{ANN}, "but not for ever");
	Check(Run(lobby, 90'000).empty() && Mock.Kicks.size() == 1, "not twice in a row");
	Check(Run(lobby, 102'000).empty() && Mock.Kicks.size() == 2, "again when Epic has kept him");

	Mock.Games["own-1"].Members.push_back({BOB, KEY_BOB});
	Notice("own-1", BOB);
	Run(lobby, 103'000);
	Mock.Kicks.clear();
	Say(lobby, "KICK " + ID_BOB, 104'000);
	Check(Mock.Kicks == std::vector{BOB}, "the host puts out another");
	Run(lobby, 155'000);
	Check(std::ranges::count(Mock.Kicks, BOB) == 2, "again when Epic has refused it");
}


void Test_Join(void)
{
	Lines const joined{"LOBBY ann " + ID_ANN, "MEMBER " + ID_ANN + " " + KEY_ANN, "MEMBER " + ID_BOB + " " + KEY_BOB,
		"MEMBER " + ID_LOCAL + " " + KEY_LOCAL, "NAME " + ID_ANN + " 5032", "NAME " + ID_BOB + " 5033"};
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Check(Say(lobby, "JOIN ann " + KEY_LOCAL, 1000) == Lines{"REFUSED EOS_NotFound"}, "only a game on the list");
		Lines lines = Join(lobby);
		std::sort(lines.begin() + 1, lines.end());
		Lines expected = joined;
		std::sort(expected.begin() + 1, expected.end());
		Check(lines == expected && Mock.Updates == 1, "a game is joined");
		Check(Say(lobby, "TELL 2 Mine now", 5000).empty() && Say(lobby, "KICK " + ID_BOB, 5000).empty() && Mock.Updates == 1 && Mock.Kicks.empty(), "a guest changes nothing");
		lobby.Leave();
		Check(Run(lobby, 5000).empty() && lobby.Is_Out() && Mock.Games["ann"].Members.size() == 2, "a guest leaves");
		Mock.Entry = Result::EOS_Lobby_TooManyPlayers;
		Check(Say(lobby, "JOIN ann " + KEY_LOCAL, 5000) == Lines{"REFUSED EOS_Test"}, "no seat left");
		Check(Say(lobby, "SEARCH", 5000).back() == "LISTED 1", "back at the list");
	}
	Check(Handles.empty(), "nothing of Epic's is kept");

	struct EndType
	{
		EOS_ProductUserId Player;
		Status Why;
		char const * Line;
	};
	for (EndType const & end : {EndType{LOCAL, Status::EOS_LMS_KICKED, "CLOSED KICKED"}, EndType{LOCAL, Status::EOS_LMS_CLOSED, "CLOSED CLOSED"},
		EndType{ANN, Status::EOS_LMS_CLOSED, "CLOSED CLOSED"}, EndType{LOCAL, Status::EOS_LMS_DISCONNECTED, "CLOSED LOST"}}) {
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Join(lobby);
		Notice("other", LOCAL, end.Why);
		Check(Run(lobby, 1000).empty(), "another game's notice");
		Notice("ann", end.Player, end.Why);
		Check(Run(lobby, 9000) == Lines{end.Line} && !Mock.Leaves && lobby.Is_Out(), end.Line);
		lobby.Leave();
		Check(Run(lobby, 9000).empty() && !Mock.Leaves, "nothing left to leave");
	}
	for (bool const whole : {true, false}) {
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Join(lobby);
		if (whole) Mock.Games.clear();
		else Mock.Games["ann"].Members.pop_back();
		Check(Run(lobby, 5900).empty() && Run(lobby, 6000) == Lines{"CLOSED LOST"}, "lost without a notice");
	}
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Host(lobby);
		Notice("own-1", LOCAL, Status::EOS_LMS_CLOSED);
		Check(Run(lobby, 1100) == Lines{"CLOSED LOST"}, "an owner's game that Epic gives up");
	}
}


void Test_Leave(void)
{
	std::string const text = "HOST 4 " + KEY_LOCAL + " My game";
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Mock.Hold = true;
		Check(Host(lobby).empty() && Mock.Entries == 1, "Epic is opening a game");
		lobby.Leave();
		Check(!lobby.Is_Out() && Say(lobby, text, 2000).empty() && Mock.Entries == 1, "the next one waits for it");
		Mock.Hold = false;
		Check(Run(lobby, 2100) == Lines{"LOBBY own-2 " + ID_LOCAL, "MEMBER " + ID_LOCAL + " " + KEY_LOCAL} && Mock.Leaves == 1 && Mock.Games.size() == 1,
			"one that opens late is destroyed unheard");
	}
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Mock.Hold = true;
		Host(lobby);
		lobby.Leave();
		Say(lobby, text, 5900);
		Check(Mock.Entries == 1, "still waiting");
		Run(lobby, 6000);
		Check(Mock.Entries == 2, "but not forever");
		lobby.Leave();
		Mock.Entry = Result::EOS_TimedOut;
		Mock.Hold = false;
		Check(Run(lobby, 6100).empty() && lobby.Is_Out() && !Mock.Leaves, "late refusals are nobody's");
	}
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Mock.Hold = true;
		lobby.Command(text);
		lobby.Leave();
		Check(Run(lobby, 1000).empty() && lobby.Is_Out() && !Mock.Entries, "a game never asked for");
		Mock.Hold = false;
		Join(lobby);
		Mock.Games["ann"].Members.push_back({CID, KEY_ANN});
		Notice("ann", CID);
		Mock.Hold = true;
		Check(Run(lobby, 1100).size() == 1 && !Mock.Answers.empty(), "a name is on its way");
		lobby.Leave();
		Check(lobby.Command("SEARCH"), "back at the list");
		Mock.Hold = false;
		Lines const lines = Run(lobby, 3500);
		Check(lines.size() == 2 && lines.back() == "LISTED 1", "and nothing more of the game");

		// The list this game comes from is replaced while Epic lets the player in.
		Mock.Hold = true;
		Say(lobby, "JOIN ann " + KEY_LOCAL, 6000);
		lobby.Leave();
		Say(lobby, "SEARCH", 6000);
		std::swap(Mock.Answers.front(), Mock.Answers.back());
		Mock.Hold = false;
		Run(lobby, 6000);
		Check(lobby.Is_Out() && Mock.Leaves == 2 && Mock.Games["ann"].Members.size() == 3, "a game joined late is left again");
	}
	{
		// An update is on its way when the game is left, and answered after the next one has begun.
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Host(lobby);
		Mock.Hold = true;
		Say(lobby, "TELL 4 News", 3000);
		auto const update = std::exchange(Mock.Answers, {});
		Check(update.size() == 1, "an update");
		lobby.Leave();
		Mock.Hold = false;
		Run(lobby, 3000);
		Check(Say(lobby, text, 3000).size() == 2, "the next game does not wait for it");
		Mock.Update = Result::EOS_NotFound;
		update.front()();
		Mock.Update = Result::EOS_Success;
		int const updates = Mock.Updates;
		Check(Run(lobby, 5000).empty() && Mock.Updates == updates, "and is not touched by its answer");

		// The same while Epic is still busy with the leaving.
		Mock.Hold = true;
		Say(lobby, "TELL 4 News", 7000);
		lobby.Leave();
		Run(lobby, 7000);
		Mock.Update = Result::EOS_TimedOut;
		Mock.Answers.front()();
		Mock.Answers.erase(Mock.Answers.begin());
		int const leaves = Mock.Leaves;
		Run(lobby, 10'000);
		Check(Mock.Leaves == leaves, "a game is left once");
	}
	Check(Handles.empty(), "nothing of Epic's is kept");
}


void Test_End(void)
{
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Host(lobby);
		lobby.Command("TELL 4 Started");
		lobby.End(31'000);
		Mock.Games["own-1"].Members.push_back({ANN, KEY_ANN});
		Check(Run(lobby, 30'900).empty() && !Mock.Leaves && Mock.Games["own-1"].Text == "Started", "the game stays for a while after the start");
		Check(Run(lobby, 31'000).empty() && lobby.Is_Out() && Mock.Games.empty(), "and goes without a word");
	}
	{
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Host(lobby);
		lobby.End(31'000);
		lobby.Leave();
		Check(Run(lobby, 1100).empty() && Say(lobby, "SEARCH", 1100) == Lines{"LISTED 0"}, "a match that did not start");
		Host(lobby);
		lobby.End(0);
		Check(!lobby.Is_Out() && Run(lobby, 1100).empty() && lobby.Is_Out(), "the end of the helper");
	}
	Check(Handles.empty() && Mock.Notices == 0, "nothing of Epic's is kept");
}


void Test_Lines(void)
{
	std::string const key = " " + KEY_LOCAL;
	for (std::string const & line : {std::string(), std::string("HELLO"), std::string("SEARCH now"), "HOST" + key + " x", "HOST 1" + key + " x", "HOST 65" + key + " x",
		"HOST 4x" + key + " x", "HOST -4" + key + " x", "HOST 4" + key, "HOST 4" + key + " ", "HOST 4" + key + "0 x", "HOST 4 " + std::string(128, 'A') + " x",
		"HOST 4" + key + " " + std::string(1001, 'x'), std::string("JOIN x"), "JOIN x" + key + " ", "JOIN " + key, "JOIN " + std::string(65, 'x') + key,
		std::string("TELL 4"), std::string("TELL 1 x"), "TELL 4 " + std::string(1001, 'x')}) {
		Mock = {};
		LobbyClass lobby({}, Write);
		Start(lobby);
		Check(!lobby.Command(line) && Run(lobby, 1000).empty(), line.c_str());
	}
}

void Test_Region_And_Presence(void)
{
	Check(Country_Region("US") == "NA" && Country_Region("ca") == "NA" && Country_Region("DE") == "EU" && Country_Region("gb") == "EU"
		&& Country_Region("BR") == "SA" && Country_Region("JP") == "APAC" && Country_Region("AU") == "APAC"
		&& Country_Region("AE") == "ME" && Country_Region("ZA") == "AF"
		&& Country_Region("") == "" && Country_Region("ZZ") == "" && Country_Region("USA") == "", "country to region map");
	{
		Mock = {};
		Mock.Countries[SELF] = "US";
		// Friend Bob (3) is in Ann's lobby "ann" via presence, even though Epic search does not list guest members.
		Mock.Presences[Make<EOS_EpicAccountId>(3)] = {EOS_Presence_EStatus::EOS_PS_Online, "In Game Room", {{"OPENTS_LOBBY", "ann"}}};
		LobbyClass::ServicesType services{};
		services.Presence = Make<EOS_HPresence>(9);
		LobbyClass lobby(services, Write);
		Check(Start(lobby) == Lines{"ME 5031", "REGION NA"}, "own name and region");
		Check(Mock.Presences[SELF].Status == EOS_Presence_EStatus::EOS_PS_Online
			&& Mock.Presences[SELF].RichText == "In Epic Lobby"
			&& Mock.Presences[SELF].Records.empty(), "lobby presence set on start");

		Mock.Games = {
			{"ann", {"ann", ANN, "Ann's game", 8, {{ANN, ""}}, "EU"}},
			{"bad", {"bad", ANN, "Bad region", 4, {{ANN, ""}}, "MARS"}},
		};
		Lines const expected{
			"GAME ann " + ID_ANN + " 1 1 Ann's game",
			"GAMEREGION ann EU",
			"GAME bad " + ID_ANN + " 1 0 Bad region",
			"LISTED 2",
		};
		Check(Say(lobby, "SEARCH", 1000) == expected, "presence marks guest friend and valid region is emitted");

		// Friend leaves the lobby in presence; live notification clears guest-friend flag.
		Mock.Presences[Make<EOS_EpicAccountId>(3)] = {EOS_Presence_EStatus::EOS_PS_Online, "In Epic Lobby", {}};
		EOS_Presence_PresenceChangedCallbackInfo changed{};
		changed.ClientData = Mock.Session;
		changed.LocalUserId = SELF;
		changed.PresenceUserId = Make<EOS_EpicAccountId>(3);
		Mock.PresenceChanged(&changed);
		Lines const after{
			"GAME ann " + ID_ANN + " 1 0 Ann's game",
			"GAMEREGION ann EU",
			"GAME bad " + ID_ANN + " 1 0 Bad region",
			"LISTED 2",
		};
		Check(Say(lobby, "SEARCH", 4000) == after, "presence change clears friend flag");

		// Hosting stores REGION attribute and publishes room presence with OPENTS_LOBBY.
		Say(lobby, "HOST 4 " + KEY_LOCAL + " My game", 6000);
		Check(Mock.Games["own-1"].Region == "NA", "hosted lobby stores REGION");
		Check(Mock.Presences[SELF].RichText == "In Game Room"
			&& Mock.Presences[SELF].Records["OPENTS_LOBBY"] == "own-1", "room presence publishes lobby ID");

		// Match launch switches presence to In Match and clears OPENTS_LOBBY.
		lobby.End(40'000);
		Run(lobby, 8000);
		Check(Mock.Presences[SELF].RichText == "In Match" && Mock.Presences[SELF].Records.empty(), "match presence clears lobby ID");

		// Leaving returns to In Epic Lobby.
		lobby.Leave();
		Run(lobby, 10'000);
		Check(Mock.Presences[SELF].RichText == "In Epic Lobby" && Mock.Presences[SELF].Records.empty(), "leaving restores lobby presence");
	}
	Check(Handles.empty() && Mock.Notices == 0, "presence handles and notifications cleaned up");
}

}


int main(void)
{
	Test_Search();
	Test_Host();
	Test_Silent_Member();
	Test_Join();
	Test_Leave();
	Test_End();
	Test_Lines();
	Test_Region_And_Presence();
	if (!Failures) std::puts("epicrelaylobby passed");
	return(Failures ? 1 : 0);
}
