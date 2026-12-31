#include "lobby.h"

#include <algorithm>
#include <charconv>
#include <utility>

namespace {

using Result = EOS_EResult;
constexpr char BUCKET[] = "OpenTS1";
constexpr char GAME[] = "GAME";
constexpr char REGION[] = "REGION";
constexpr char KEY[] = "KEY";
constexpr char PRESENCE_LOBBY[] = "OPENTS_LOBBY";
constexpr std::size_t MAX_PRESENCE = 4;
constexpr std::uint64_t SEARCH_EVERY = 2500;
constexpr std::uint64_t STORE_EVERY = 1500;
constexpr std::uint64_t BACK_OFF = 10'000;		// After Epic has said that there were too many requests.
constexpr std::uint64_t COMPARE_EVERY = 5000;	// Epic says nothing when its connection was away for a while.
constexpr std::uint64_t LEAVING_TIME = 5000;	// How long the next game waits for the last one to be left.
constexpr std::uint64_t KEY_WAIT = 45'000;		// For a member's key. The game gives a member without a seat as long.
constexpr std::uint64_t NAME_EVERY = 5000;
constexpr int NAME_TRIES = 5;
constexpr std::uint64_t NEVER = UINT64_MAX;


bool Is_Printable(std::string_view text, char first)
{
	return(!text.empty() && std::ranges::all_of(text, [first](char ch) {return(ch >= first && ch <= '~');}));
}


bool Is_Lobby(std::string_view text) {return(text.size() <= 64 && Is_Printable(text, '!'));}
bool Is_Text(std::string_view text) {return(text.size() <= 1000 && Is_Printable(text, ' '));}
bool Is_Key(std::string_view text) {return(text.size() == 128 && text.find_first_not_of("0123456789abcdef") == text.npos);}


std::string_view Take_Word(std::string_view & line)
{
	std::string_view const word = line.substr(0, line.find(' '));
	line.remove_prefix(std::min(word.size() + 1, line.size()));
	return(word);
}


bool Take_Seats(std::string_view & line, std::uint32_t & seats)
{
	std::string_view const word = Take_Word(line);
	auto const [end, error] = std::from_chars(word.data(), word.data() + word.size(), seats);
	return(error == std::errc() && end == word.data() + word.size() && seats >= 2 && seats <= EOS_LOBBY_MAX_LOBBY_MEMBERS);
}


EOS_Lobby_AttributeData Attribute(char const * key, char const * text)
{
	EOS_Lobby_AttributeData data{};
	data.ApiVersion = EOS_LOBBY_ATTRIBUTEDATA_API_LATEST;
	data.Key = key;
	data.Value.AsUtf8 = text;
	data.ValueType = EOS_ELobbyAttributeType::EOS_AT_STRING;
	return(data);
}


std::string Take_Text(EOS_Lobby_Attribute * attribute)
{
	if (!attribute) return(std::string());
	auto const data = attribute->Data;
	std::string const text = data && data->ValueType == EOS_ELobbyAttributeType::EOS_AT_STRING && data->Value.AsUtf8 ? data->Value.AsUtf8 : "";
	EOS_Lobby_Attribute_Release(attribute);
	return(text);
}


std::string Game_Text(EOS_HLobbyDetails details)
{
	EOS_LobbyDetails_CopyAttributeByKeyOptions options{EOS_LOBBYDETAILS_COPYATTRIBUTEBYKEY_API_LATEST, GAME};
	EOS_Lobby_Attribute * attribute = nullptr;
	EOS_LobbyDetails_CopyAttributeByKey(details, &options, &attribute);
	return(Take_Text(attribute));
}


std::string Game_Region(EOS_HLobbyDetails details)
{
	EOS_LobbyDetails_CopyAttributeByKeyOptions options{EOS_LOBBYDETAILS_COPYATTRIBUTEBYKEY_API_LATEST, REGION};
	EOS_Lobby_Attribute * attribute = nullptr;
	EOS_LobbyDetails_CopyAttributeByKey(details, &options, &attribute);
	std::string const region = Take_Text(attribute);
	return(Valid_Region(region) ? region : std::string());
}


std::string Member_Key(EOS_HLobbyDetails details, EOS_ProductUserId player)
{
	EOS_LobbyDetails_CopyMemberAttributeByKeyOptions options{EOS_LOBBYDETAILS_COPYMEMBERATTRIBUTEBYKEY_API_LATEST, player, KEY};
	EOS_Lobby_Attribute * attribute = nullptr;
	EOS_LobbyDetails_CopyMemberAttributeByKey(details, &options, &attribute);
	std::string const key = Take_Text(attribute);
	return(Is_Key(key) ? key : std::string());
}


std::vector<EOS_ProductUserId> Players_In(EOS_HLobbyDetails details)
{
	std::vector<EOS_ProductUserId> players;
	EOS_LobbyDetails_GetMemberCountOptions size{EOS_LOBBYDETAILS_GETMEMBERCOUNT_API_LATEST};
	std::uint32_t const count = EOS_LobbyDetails_GetMemberCount(details, &size);
	for (std::uint32_t i = 0; i < count; ++i) {
		EOS_LobbyDetails_GetMemberByIndexOptions at{EOS_LOBBYDETAILS_GETMEMBERBYINDEX_API_LATEST, i};
		if (auto const player = EOS_LobbyDetails_GetMemberByIndex(details, &at)) players.push_back(player);
	}
	return(players);
}


template <typename Owner>
Owner & From(auto const * info)
{
	return(*static_cast<Owner *>(info->ClientData));
}

}


LobbyClass::ListType::~ListType(void)
{
	for (auto const & [id, game] : Games) EOS_LobbyDetails_Release(game.Details);
	if (Search) EOS_LobbySearch_Release(Search);
}


LobbyClass::LobbyClass(ServicesType const & services, RelayClass::WriteType write) :
	Services(services),
	Friends(services.Connect, services.Friends, [this](EOS_EResult result) {On_Friends(result);}),
	Write(write)
{
}


LobbyClass::~LobbyClass(void)
{
	if (OnChanged) EOS_Lobby_RemoveNotifyLobbyMemberUpdateReceived(Services.Lobby, OnChanged);
	if (OnMoved) EOS_Lobby_RemoveNotifyLobbyMemberStatusReceived(Services.Lobby, OnMoved);
	if (Services.Presence && OnPresence) EOS_Presence_RemoveNotifyOnPresenceChanged(Services.Presence, OnPresence);
}


bool LobbyClass::Begin(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t now)
{
	Now = now;
	FriendsBy = now + SEARCH_EVERY;
	Me.Player = local;
	Me.Id = Id_Text(local);
	Me.Account = epic;
	Me.NameTries = NAME_TRIES;
	EOS_Lobby_AddNotifyLobbyMemberUpdateReceivedOptions changed{EOS_LOBBY_ADDNOTIFYLOBBYMEMBERUPDATERECEIVED_API_LATEST};
	OnChanged = EOS_Lobby_AddNotifyLobbyMemberUpdateReceived(Services.Lobby, &changed, this, Changed);
	EOS_Lobby_AddNotifyLobbyMemberStatusReceivedOptions moved{EOS_LOBBY_ADDNOTIFYLOBBYMEMBERSTATUSRECEIVED_API_LATEST};
	OnMoved = EOS_Lobby_AddNotifyLobbyMemberStatusReceived(Services.Lobby, &moved, this, Moved);
	if (Services.Presence) {
		EOS_Presence_AddNotifyOnPresenceChangedOptions presence{EOS_PRESENCE_ADDNOTIFYONPRESENCECHANGED_API_LATEST};
		OnPresence = EOS_Presence_AddNotifyOnPresenceChanged(Services.Presence, &presence, this, Presence_Changed);
		Want_Presence("In Epic Lobby", std::string());
	}
	return(OnChanged && OnMoved && (!Services.Presence || OnPresence) && Friends.Start(local, epic, now));
}


void LobbyClass::Say(std::string_view line)
{
	if (!Silent) Write(line);
}


std::uint64_t LobbyClass::Retry_At(EOS_EResult result) const
{
	return(Now + (result == Result::EOS_TooManyRequests ? BACK_OFF : STORE_EVERY));
}


void LobbyClass::Tick(std::uint64_t now)
{
	Now = now;
	if (Silent && now >= EndAt) Go_Out();
	if (Friends.Is_Due(now)) Friends.Read(now);
	if (Asked && !Searching && now >= NextSearch && now >= FriendsBy) Search();

	bool free = true;
	for (StayType & stay : Stays) {
		if (stay.Step == StepType::LEAVING && now >= stay.NextTry) Leave_Epic(stay);
		if (&stay != Current && stay.Step != StepType::OUTSIDE) free = false;
	}
	if (Current && Current->Step == StepType::WAITING && (free || now >= Current->NextTry)) Enter(*Current);
	if (Current && Current->Step == StepType::INSIDE && now >= CompareAt) Compare(*Current);
	if (Current && Current->Step == StepType::INSIDE && Current->Fresh && !Current->Storing && now >= Current->NextTry) Store(*Current);
	Ask_Names();
	Push_Presence();
}


bool LobbyClass::Command(std::string_view line)
{
	std::string_view const verb = Take_Word(line);
	if (verb == "TELL") return(Tell(line));
	if (verb == "KICK") {
		Kick(line);
		return(true);
	}
	if (Current) return(false);
	if (verb == "HOST") return(Host(line));
	if (verb == "JOIN") return(Join(line));
	if (verb != "SEARCH" || !line.empty()) return(false);
	Asked = true;
	return(true);
}


void LobbyClass::Search(void)
{
	NextSearch = Now + SEARCH_EVERY;
	Searching = std::make_shared<ListType>();
	EOS_Lobby_CreateLobbySearchOptions options{EOS_LOBBY_CREATELOBBYSEARCH_API_LATEST, EOS_LOBBY_MAX_SEARCH_RESULTS};
	Result result = EOS_Lobby_CreateLobbySearch(Services.Lobby, &options, &Searching->Search);
	if (result == Result::EOS_Success) {
		EOS_Lobby_AttributeData const bucket = Attribute(EOS_LOBBY_SEARCH_BUCKET_ID, BUCKET);
		EOS_LobbySearch_SetParameterOptions parameter{EOS_LOBBYSEARCH_SETPARAMETER_API_LATEST, &bucket, EOS_EComparisonOp::EOS_CO_EQUAL};
		result = EOS_LobbySearch_SetParameter(Searching->Search, &parameter);
	}
	if (result != Result::EOS_Success) return(Finish_Search(result));
	EOS_LobbySearch_FindOptions find{EOS_LOBBYSEARCH_FIND_API_LATEST, Me.Player};
	EOS_LobbySearch_Find(Searching->Search, &find, this, Found);
}


void EOS_CALL LobbyClass::Found(EOS_LobbySearch_FindCallbackInfo const * info)
{
	if (EOS_EResult_IsOperationComplete(info->ResultCode)) From<LobbyClass>(info).Finish_Search(info->ResultCode);
}


void LobbyClass::Finish_Search(EOS_EResult result)
{
	std::shared_ptr<ListType> const list = std::exchange(Searching, nullptr);
	Asked = false;
	// Epic also calls it not found when there is no game at all.
	if (result != Result::EOS_Success && result != Result::EOS_NotFound) {
		if (result == Result::EOS_TooManyRequests) NextSearch = Now + BACK_OFF;
		return(Say("UNLISTED " + std::string(EOS_EResult_ToString(result))));
	}
	EOS_LobbySearch_GetSearchResultCountOptions size{EOS_LOBBYSEARCH_GETSEARCHRESULTCOUNT_API_LATEST};
	std::uint32_t const count = EOS_LobbySearch_GetSearchResultCount(list->Search, &size);
	for (std::uint32_t i = 0; i < count; ++i) {
		EOS_LobbySearch_CopySearchResultByIndexOptions at{EOS_LOBBYSEARCH_COPYSEARCHRESULTBYINDEX_API_LATEST, i};
		EOS_HLobbyDetails details = nullptr;
		if (EOS_LobbySearch_CopySearchResultByIndex(list->Search, &at, &details) != Result::EOS_Success) continue;
		if (!List_Game(*list, details)) EOS_LobbyDetails_Release(details);
	}
	List = list;
	Say("LISTED " + std::to_string(list->Games.size()));
}


bool LobbyClass::List_Game(ListType & list, EOS_HLobbyDetails details)
{
	EOS_LobbyDetails_CopyInfoOptions options{EOS_LOBBYDETAILS_COPYINFO_API_LATEST};
	EOS_LobbyDetails_Info * info = nullptr;
	if (EOS_LobbyDetails_CopyInfo(details, &options, &info) != Result::EOS_Success) return(false);
	std::string const id = info->LobbyId ? info->LobbyId : "";
	EOS_ProductUserId const player = info->LobbyOwnerUserId;
	std::uint32_t const members = info->MaxMembers - info->AvailableSlots;
	EOS_LobbyDetails_Info_Release(info);

	std::string const owner = Id_Text(player);
	std::string const text = Game_Text(details);
	if (player == Me.Player || owner.empty() || !Is_Lobby(id) || !Is_Text(text) || !list.Games.try_emplace(id, owner, details).second) return(false);
	auto const players = Players_In(details);
	bool const known = Is_Friend(player) || std::ranges::any_of(players, [this](EOS_ProductUserId member) {return(Is_Friend(member));})
		|| Has_Friend_In_Lobby(id);
	Say("GAME " + id + " " + owner + " " + std::to_string(members) + (known ? " 1 " : " 0 ") + text);
	if (std::string const region = Game_Region(details); !region.empty()) Say("GAMEREGION " + id + " " + region);
	return(true);
}


bool LobbyClass::Is_Friend(EOS_ProductUserId player) const
{
	return(std::ranges::any_of(Friends.Players(), [player](FriendListClass::FriendType const & entry) {return(entry.Player == player);}));
}


bool LobbyClass::Has_Friend_In_Lobby(std::string_view id) const
{
	return(std::ranges::any_of(FriendLobbies, [this, id](auto const & entry) {
		return(entry.second == id && Friends.Is_Friend(entry.first));
	}));
}


void LobbyClass::On_Friends(EOS_EResult result)
{
	if (!Services.Presence || result != Result::EOS_Success) {
		FriendsBy = 0;
		return;
	}
	auto const listed = [this](EOS_EpicAccountId account) {
		return(std::ranges::any_of(Friends.Players(), [account](FriendListClass::FriendType const & entry) {return(entry.Account == account);}));
	};
	std::erase_if(FriendLobbies, [&](auto const & entry) {return(!listed(entry.first));});
	std::erase_if(PresenceKnown, [&](EOS_EpicAccountId account) {return(!listed(account));});
	for (auto const & entry : Friends.Players()) {
		if (Read_Friend_Presence(entry.Account) && PresenceKnown.contains(entry.Account)) continue;
		if (std::ranges::find(PresenceQueue, entry.Account) == PresenceQueue.end()) PresenceQueue.push_back(entry.Account);
	}
	Query_Presence();
	if (PresenceQueries == 0 && PresenceQueue.empty()) FriendsBy = 0;
}


void LobbyClass::Query_Presence(void)
{
	if (!Services.Presence) return;
	while (!PresenceQueue.empty() && PresenceQueries < MAX_PRESENCE) {
		EOS_EpicAccountId const account = PresenceQueue.front();
		PresenceQueue.pop_front();
		++PresenceQueries;
		EOS_Presence_QueryPresenceOptions query{EOS_PRESENCE_QUERYPRESENCE_API_LATEST, Me.Account, account};
		EOS_Presence_QueryPresence(Services.Presence, &query, this, Presence_Queried);
	}
}


bool LobbyClass::Read_Friend_Presence(EOS_EpicAccountId account)
{
	if (!Services.Presence) return(false);
	EOS_Presence_CopyPresenceOptions copy{EOS_PRESENCE_COPYPRESENCE_API_LATEST, Me.Account, account};
	EOS_Presence_Info * info = nullptr;
	if (EOS_Presence_CopyPresence(Services.Presence, &copy, &info) != Result::EOS_Success || !info) {
		FriendLobbies.erase(account);
		return(false);
	}
	std::string found;
	if (info->Status != EOS_Presence_EStatus::EOS_PS_Offline && info->Records && info->RecordsCount > 0) {
		for (std::int32_t i = 0; i < info->RecordsCount; ++i) {
			EOS_Presence_DataRecord const & record = info->Records[i];
			if (record.Key && std::string_view(record.Key) == PRESENCE_LOBBY && record.Value && Is_Lobby(record.Value)) {
				found = record.Value;
				break;
			}
		}
	}
	EOS_Presence_Info_Release(info);
	if (found.empty()) FriendLobbies.erase(account);
	else FriendLobbies[account] = std::move(found);
	return(true);
}


void LobbyClass::Want_Presence(std::string rich, std::string lobby)
{
	WantedRich = std::move(rich);
	WantedLobby = std::move(lobby);
}


void LobbyClass::Push_Presence(void)
{
	if (!Services.Presence || PresenceBusy || Now < PresenceAt || WantedRich.empty()) return;
	if (PresenceSent && WantedRich == ShownRich && WantedLobby == ShownLobby) return;
	EOS_Presence_CreatePresenceModificationOptions create{EOS_PRESENCE_CREATEPRESENCEMODIFICATION_API_LATEST, Me.Account};
	EOS_HPresenceModification change = nullptr;
	Result result = EOS_Presence_CreatePresenceModification(Services.Presence, &create, &change);
	if (result == Result::EOS_Success) {
		EOS_PresenceModification_SetStatusOptions status{EOS_PRESENCEMODIFICATION_SETSTATUS_API_LATEST, EOS_Presence_EStatus::EOS_PS_Online};
		result = EOS_PresenceModification_SetStatus(change, &status);
	}
	if (result == Result::EOS_Success) {
		EOS_PresenceModification_SetRawRichTextOptions rich{EOS_PRESENCEMODIFICATION_SETRAWRICHTEXT_API_LATEST, WantedRich.c_str()};
		result = EOS_PresenceModification_SetRawRichText(change, &rich);
	}
	if (result == Result::EOS_Success) {
		if (!WantedLobby.empty()) {
			EOS_Presence_DataRecord const record{EOS_PRESENCE_DATARECORD_API_LATEST, PRESENCE_LOBBY, WantedLobby.c_str()};
			EOS_PresenceModification_SetDataOptions data{EOS_PRESENCEMODIFICATION_SETDATA_API_LATEST, 1, &record};
			result = EOS_PresenceModification_SetData(change, &data);
		} else {
			EOS_PresenceModification_DataRecordId const key{EOS_PRESENCEMODIFICATION_DATARECORDID_API_LATEST, PRESENCE_LOBBY};
			EOS_PresenceModification_DeleteDataOptions data{EOS_PRESENCEMODIFICATION_DELETEDATA_API_LATEST, 1, &key};
			result = EOS_PresenceModification_DeleteData(change, &data);
		}
	}
	if (result == Result::EOS_Success) {
		PendingRich = WantedRich;
		PendingLobby = WantedLobby;
		PresenceBusy = true;
		EOS_Presence_SetPresenceOptions set{EOS_PRESENCE_SETPRESENCE_API_LATEST, Me.Account, change};
		EOS_Presence_SetPresence(Services.Presence, &set, this, Presence_Set);
	} else {
		PresenceAt = Now + BACK_OFF;
	}
	if (change) EOS_PresenceModification_Release(change);
}


void EOS_CALL LobbyClass::Presence_Queried(EOS_Presence_QueryPresenceCallbackInfo const * info)
{
	auto & self = From<LobbyClass>(info);
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (self.PresenceQueries) --self.PresenceQueries;
	if (info->ResultCode == Result::EOS_Success) {
		self.PresenceKnown.insert(info->TargetUserId);
		self.Read_Friend_Presence(info->TargetUserId);
	}
	self.Query_Presence();
	if (self.PresenceQueries == 0 && self.PresenceQueue.empty()) self.FriendsBy = 0;
}


void EOS_CALL LobbyClass::Presence_Changed(EOS_Presence_PresenceChangedCallbackInfo const * info)
{
	auto & self = From<LobbyClass>(info);
	if (info->LocalUserId != self.Me.Account || info->PresenceUserId == self.Me.Account) return;
	if (!self.Friends.Is_Friend(info->PresenceUserId)) return;
	if (self.Read_Friend_Presence(info->PresenceUserId)) {
		self.PresenceKnown.insert(info->PresenceUserId);
	} else if (std::ranges::find(self.PresenceQueue, info->PresenceUserId) == self.PresenceQueue.end()) {
		self.PresenceQueue.push_back(info->PresenceUserId);
		self.Query_Presence();
	}
}


void EOS_CALL LobbyClass::Presence_Set(EOS_Presence_SetPresenceCallbackInfo const * info)
{
	auto & self = From<LobbyClass>(info);
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	self.PresenceBusy = false;
	if (info->ResultCode == Result::EOS_Success || info->ResultCode == Result::EOS_NoChange) {
		self.PresenceSent = true;
		self.ShownRich = self.PendingRich;
		self.ShownLobby = self.PendingLobby;
		self.PresenceAt = self.Now + STORE_EVERY;
	} else {
		self.PresenceAt = self.Now + BACK_OFF;
	}
}


LobbyClass::StayType & LobbyClass::New_Stay(std::string_view key)
{
	Stays.remove_if([](StayType const & stay) {return(stay.Step == StepType::OUTSIDE && !stay.Storing);});
	Current = &Stays.emplace_back(*this, std::string(key));
	Current->NextTry = Now + LEAVING_TIME;
	return(*Current);
}


bool LobbyClass::Host(std::string_view line)
{
	std::uint32_t seats = 0;
	if (!Take_Seats(line, seats)) return(false);
	std::string_view const key = Take_Word(line);
	if (!Is_Key(key) || !Is_Text(line)) return(false);
	StayType & stay = New_Stay(key);
	stay.Hosting = true;
	stay.Owner = Me.Id;
	stay.Seats = seats;
	stay.Text = line;
	return(true);
}


bool LobbyClass::Join(std::string_view line)
{
	std::string_view const id = Take_Word(line);
	if (!Is_Lobby(id) || !Is_Key(line)) return(false);
	auto const game = List->Games.find(id);
	if (game == List->Games.end()) {
		Say("REFUSED EOS_NotFound");
		return(true);
	}
	StayType & stay = New_Stay(line);
	stay.Id = id;
	stay.Owner = game->second.Owner;
	stay.List = List;
	return(true);
}


bool LobbyClass::Tell(std::string_view line)
{
	std::uint32_t seats = 0;
	if (!Take_Seats(line, seats) || !Is_Text(line)) return(false);
	if (Current && Current->Hosting) {
		Current->Seats = seats;
		Current->Text = line;
		Current->Fresh = true;
	}
	return(true);
}


void LobbyClass::Kick(std::string_view id)
{
	if (!Current || !Current->Hosting || id == Me.Id) return;
	auto const member = std::ranges::find(Current->Members, id, &MemberType::Id);
	if (member == Current->Members.end()) return;
	member->Out = true;
	member->Since = Now;
	EOS_Lobby_KickMemberOptions options{EOS_LOBBY_KICKMEMBER_API_LATEST, Current->Id.c_str(), Me.Player, member->Player};
	EOS_Lobby_KickMember(Services.Lobby, &options, this, Kicked);
}


void LobbyClass::Enter(StayType & stay)
{
	stay.Step = StepType::ENTERING;
	if (stay.Hosting) {
		EOS_Lobby_CreateLobbyOptions options{};
		options.ApiVersion = EOS_LOBBY_CREATELOBBY_API_LATEST;
		options.LocalUserId = Me.Player;
		options.MaxLobbyMembers = stay.Seats;
		options.PermissionLevel = EOS_ELobbyPermissionLevel::EOS_LPL_PUBLICADVERTISED;
		options.BucketId = BUCKET;
		options.bDisableHostMigration = EOS_TRUE;
		options.bRejoinAfterKickRequiresInvite = EOS_TRUE;
		EOS_Lobby_CreateLobby(Services.Lobby, &options, &stay, Entered);
	} else {
		EOS_Lobby_JoinLobbyOptions options{};
		options.ApiVersion = EOS_LOBBY_JOINLOBBY_API_LATEST;
		options.LobbyDetailsHandle = stay.List->Games.at(stay.Id).Details;
		options.LocalUserId = Me.Player;
		EOS_Lobby_JoinLobby(Services.Lobby, &options, &stay, Entered);
	}
}


template <typename Info>
void EOS_CALL LobbyClass::Entered(Info const * info)
{
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	StayType & stay = From<StayType>(info);
	LobbyClass & self = stay.Self;
	bool const inside = info->ResultCode == Result::EOS_Success;
	bool const wanted = self.Current == &stay;
	stay.List.reset();
	stay.NextTry = 0;
	stay.Step = !inside ? StepType::OUTSIDE : wanted ? StepType::INSIDE : StepType::LEAVING;
	if (inside) stay.Id = info->LobbyId;
	if (!wanted) return;
	if (!inside) {
		self.Current = nullptr;
		return(self.Say("REFUSED " + std::string(EOS_EResult_ToString(info->ResultCode))));
	}
	self.CompareAt = 0;
	self.Want_Presence("In Game Room", stay.Id);
	self.Say("LOBBY " + stay.Id + " " + stay.Owner);
}


// Everybody stores his own key, and only the owner may change anything else.
void LobbyClass::Store(StayType & stay)
{
	EOS_Lobby_UpdateLobbyModificationOptions options{EOS_LOBBY_UPDATELOBBYMODIFICATION_API_LATEST, Me.Player, stay.Id.c_str()};
	EOS_HLobbyModification change = nullptr;
	Result result = EOS_Lobby_UpdateLobbyModification(Services.Lobby, &options, &change);
	if (result == Result::EOS_Success && stay.Hosting) {
		// Epic refuses a number below that of the players who are in.
		std::uint32_t const seats = std::max(stay.Seats, static_cast<std::uint32_t>(stay.Members.size()));
		EOS_LobbyModification_SetMaxMembersOptions max{EOS_LOBBYMODIFICATION_SETMAXMEMBERS_API_LATEST, seats};
		result = EOS_LobbyModification_SetMaxMembers(change, &max);
	}
	if (result == Result::EOS_Success && stay.Hosting) {
		EOS_Lobby_AttributeData const text = Attribute(GAME, stay.Text.c_str());
		EOS_LobbyModification_AddAttributeOptions add{};
		add.ApiVersion = EOS_LOBBYMODIFICATION_ADDATTRIBUTE_API_LATEST;
		add.Attribute = &text;
		add.Visibility = EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC;
		result = EOS_LobbyModification_AddAttribute(change, &add);
	}
	if (result == Result::EOS_Success && stay.Hosting && !Region.empty()) {
		EOS_Lobby_AttributeData const region = Attribute(REGION, Region.c_str());
		EOS_LobbyModification_AddAttributeOptions add{};
		add.ApiVersion = EOS_LOBBYMODIFICATION_ADDATTRIBUTE_API_LATEST;
		add.Attribute = &region;
		add.Visibility = EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC;
		result = EOS_LobbyModification_AddAttribute(change, &add);
	}
	if (result == Result::EOS_Success && !stay.Keyed) {
		EOS_Lobby_AttributeData const key = Attribute(KEY, stay.Key.c_str());
		EOS_LobbyModification_AddMemberAttributeOptions add{};
		add.ApiVersion = EOS_LOBBYMODIFICATION_ADDMEMBERATTRIBUTE_API_LATEST;
		add.Attribute = &key;
		add.Visibility = EOS_ELobbyAttributeVisibility::EOS_LAT_PUBLIC;
		result = EOS_LobbyModification_AddMemberAttribute(change, &add);
	}
	stay.NextTry = Retry_At(result);
	if (result == Result::EOS_Success) {
		stay.Fresh = false;
		stay.Storing = true;
		EOS_Lobby_UpdateLobbyOptions update{EOS_LOBBY_UPDATELOBBY_API_LATEST, change};
		EOS_Lobby_UpdateLobby(Services.Lobby, &update, &stay, Stored);
	}
	if (change) EOS_LobbyModification_Release(change);
}


void EOS_CALL LobbyClass::Stored(EOS_Lobby_UpdateLobbyCallbackInfo const * info)
{
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	StayType & stay = From<StayType>(info);
	stay.Storing = false;
	if (stay.Step != StepType::INSIDE) return;
	if (info->ResultCode == Result::EOS_Success || info->ResultCode == Result::EOS_NoChange) {
		stay.Keyed = true;
		stay.Self.CompareAt = 0;
	} else {
		stay.Fresh = true;
		stay.NextTry = stay.Self.Retry_At(info->ResultCode);
	}
}


void EOS_CALL LobbyClass::Changed(EOS_Lobby_LobbyMemberUpdateReceivedCallbackInfo const * info)
{
	From<LobbyClass>(info).CompareAt = 0;
}


void EOS_CALL LobbyClass::Moved(EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo const * info)
{
	using Status = EOS_ELobbyMemberStatus;
	auto & self = From<LobbyClass>(info);
	self.CompareAt = 0;
	if (!self.Current || self.Current->Step != StepType::INSIDE || self.Current->Id != info->LobbyId) return;
	Status const status = info->CurrentStatus;
	// An owner has not closed his own game here, so for him Epic has given it up.
	if (status == Status::EOS_LMS_CLOSED) return(self.Close(self.Current->Hosting ? "LOST" : "CLOSED"));
	if (info->TargetUserId != self.Me.Player) return;
	if (status == Status::EOS_LMS_KICKED) return(self.Close("KICKED"));
	if (status == Status::EOS_LMS_LEFT || status == Status::EOS_LMS_DISCONNECTED) self.Close("LOST");
}


// Reads who is in the game and tells what is new since the last time.
void LobbyClass::Compare(StayType & stay)
{
	CompareAt = Now + COMPARE_EVERY;
	EOS_Lobby_CopyLobbyDetailsHandleOptions options{EOS_LOBBY_COPYLOBBYDETAILSHANDLE_API_LATEST, stay.Id.c_str(), Me.Player};
	EOS_HLobbyDetails details = nullptr;
	Result const result = EOS_Lobby_CopyLobbyDetailsHandle(Services.Lobby, &options, &details);
	if (result == Result::EOS_NotFound) return(Close("LOST"));
	if (result != Result::EOS_Success) return;
	std::map<EOS_ProductUserId, std::string> keys;
	auto const players = Players_In(details);
	for (EOS_ProductUserId const player : players) keys[player] = player != Me.Player ? Member_Key(details, player) : stay.Keyed ? stay.Key : "";
	EOS_LobbyDetails_Release(details);

	for (auto member = stay.Members.begin(); member != stay.Members.end();) {
		auto const key = keys.find(member->Player);
		if (key == keys.end() && member->Player == Me.Player) return(Close("LOST"));
		if (key != keys.end() && (member->Key.empty() || key->second.empty() || key->second == member->Key)) {
			++member;
			continue;
		}
		if (!member->Key.empty()) Say("GONE " + member->Id);
		member = stay.Members.erase(member);
	}
	for (EOS_ProductUserId const player : players) {
		auto member = std::ranges::find(stay.Members, player, &MemberType::Player);
		if (member == stay.Members.end()) member = stay.Members.insert(member, {.Player = player, .Id = Id_Text(player), .Since = Now});
		// The game never hears of one without a key, and Epic may have refused to put somebody out.
		bool const unwanted = member->Out || (member->Key.empty() && keys[player].empty());
		if (stay.Hosting && unwanted && Now - member->Since >= KEY_WAIT) Kick(member->Id);
		if (!member->Key.empty() || keys[player].empty() || member->Id.empty()) continue;
		member->Key = keys[player];
		if (player != Me.Player) member->NameTries = NAME_TRIES;
		Say("MEMBER " + member->Id + " " + member->Key);
	}
}


void LobbyClass::Close(std::string_view why)
{
	Current->Step = StepType::OUTSIDE;
	Current = nullptr;
	if (!Silent) Want_Presence("In Epic Lobby", std::string());
	Say("CLOSED " + std::string(why));
}


void LobbyClass::Leave(void)
{
	Silent = false;
	Go_Out();
	Want_Presence("In Epic Lobby", std::string());
}


void LobbyClass::End(std::uint64_t at)
{
	Silent = true;
	EndAt = at;
	if (at > 0) Want_Presence("In Match", std::string());
}


bool LobbyClass::Is_Out(void) const
{
	return(std::ranges::all_of(Stays, [](StayType const & stay) {return(stay.Step == StepType::OUTSIDE);}));
}


// One that Epic is still letting the player into is left when its answer comes.
void LobbyClass::Go_Out(void)
{
	if (!Current) return;
	StayType & stay = *std::exchange(Current, nullptr);
	if (stay.Step == StepType::WAITING) stay.Step = StepType::OUTSIDE;
	if (stay.Step != StepType::INSIDE) return;
	stay.Step = StepType::LEAVING;
	stay.NextTry = 0;
}


void LobbyClass::Leave_Epic(StayType & stay)
{
	stay.NextTry = NEVER;
	if (stay.Hosting) {
		EOS_Lobby_DestroyLobbyOptions options{EOS_LOBBY_DESTROYLOBBY_API_LATEST, Me.Player, stay.Id.c_str()};
		EOS_Lobby_DestroyLobby(Services.Lobby, &options, &stay, Left);
	} else {
		EOS_Lobby_LeaveLobbyOptions options{EOS_LOBBY_LEAVELOBBY_API_LATEST, Me.Player, stay.Id.c_str()};
		EOS_Lobby_LeaveLobby(Services.Lobby, &options, &stay, Left);
	}
}


template <typename Info>
void EOS_CALL LobbyClass::Left(Info const * info)
{
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	StayType & stay = From<StayType>(info);
	if (info->ResultCode == Result::EOS_Success || info->ResultCode == Result::EOS_NotFound) stay.Step = StepType::OUTSIDE;
	else stay.NextTry = stay.Self.Retry_At(info->ResultCode);
}


// A name takes two steps, from the player of this game to his Epic account and from there to what it is called.
void LobbyClass::Ask_Names(void)
{
	std::vector<EOS_ProductUserId> strangers;
	auto const ask = [&](MemberType & member) {
		if (!member.Name.empty() || !member.NameTries || Now < member.NameAt) return;
		--member.NameTries;
		member.NameAt = Now + NAME_EVERY;
		if (member.Account) Ask_Name(member.Account);
		else strangers.push_back(member.Player);
	};
	ask(Me);
	if (Current) std::ranges::for_each(Current->Members, ask);
	if (strangers.empty()) return;
	EOS_Connect_QueryProductUserIdMappingsOptions query{};
	query.ApiVersion = EOS_CONNECT_QUERYPRODUCTUSERIDMAPPINGS_API_LATEST;
	query.LocalUserId = Me.Player;
	query.ProductUserIds = strangers.data();
	query.ProductUserIdCount = static_cast<std::uint32_t>(strangers.size());
	EOS_Connect_QueryProductUserIdMappings(Services.Connect, &query, this, Mapped);
}


void EOS_CALL LobbyClass::Mapped(EOS_Connect_QueryProductUserIdMappingsCallbackInfo const * info)
{
	auto & self = From<LobbyClass>(info);
	if (!EOS_EResult_IsOperationComplete(info->ResultCode) || !self.Current) return;
	for (MemberType & member : self.Current->Members) {
		if (member.Account || member.Player == self.Me.Player) continue;
		char id[EOS_CONNECT_EXTERNAL_ACCOUNT_ID_MAX_LENGTH + 1] = {};
		std::int32_t length = sizeof(id);
		EOS_Connect_GetProductUserIdMappingOptions find{EOS_CONNECT_GETPRODUCTUSERIDMAPPING_API_LATEST, self.Me.Player,
			EOS_EExternalAccountType::EOS_EAT_EPIC, member.Player};
		if (EOS_Connect_GetProductUserIdMapping(self.Services.Connect, &find, id, &length) != Result::EOS_Success) continue;
		member.Account = EOS_EpicAccountId_FromString(id);
		if (member.Account) self.Ask_Name(member.Account);
	}
}


void LobbyClass::Ask_Name(EOS_EpicAccountId account)
{
	EOS_UserInfo_QueryUserInfoOptions query{EOS_USERINFO_QUERYUSERINFO_API_LATEST, Me.Account, account};
	EOS_UserInfo_QueryUserInfo(Services.Users, &query, this, Named);
}


void EOS_CALL LobbyClass::Named(EOS_UserInfo_QueryUserInfoCallbackInfo const * info)
{
	auto & self = From<LobbyClass>(info);
	if (info->ResultCode != Result::EOS_Success) return;
	std::string const name = Display_Name(self.Services.Users, self.Me.Account, info->TargetUserId);
	auto const take = [&](MemberType & member, std::string const & line) {
		if (name.empty() || member.Account != info->TargetUserId || !member.Name.empty()) return;
		member.Name = name;
		self.Say(line + To_Hex(name));
	};
	take(self.Me, "ME ");
	if (info->TargetUserId == self.Me.Account && self.Region.empty()) {
		if (std::string const region = Country_Region(User_Country(self.Services.Users, self.Me.Account, self.Me.Account)); !region.empty()) {
			self.Region = region;
			if (self.Current && self.Current->Hosting) self.Current->Fresh = true;
			self.Say("REGION " + self.Region);
		}
	}
	if (!self.Current || name.empty()) return;
	for (MemberType & member : self.Current->Members) take(member, "NAME " + member.Id + " ");
}
