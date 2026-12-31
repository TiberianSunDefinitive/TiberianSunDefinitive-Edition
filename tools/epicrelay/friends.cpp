#include "friends.h"

#include <algorithm>
#include <charconv>

namespace {

using Result = EOS_EResult;
constexpr std::uint64_t TIMEOUT = 60'000;
constexpr std::uint64_t ASK_TIMEOUT = 600'000;	// The player signs in in a browser.
constexpr std::uint64_t OFFER_TIME = 120'000;
constexpr std::size_t MAX_LINE = 32'768;		// The game refuses lines over 32,776 bytes.
constexpr std::size_t MAX_INPUT = 640;
constexpr std::size_t MAX_NAMES = 4;
constexpr std::size_t MAX_STATUS = 64;


std::string Clean_Status(char const * raw)
{
	if (!raw) return(std::string());
	std::string text;
	for (unsigned char const ch : std::string_view(raw)) {
		if (ch < ' ' || ch == 0x7f) continue;
		if (text.size() >= MAX_STATUS) break;
		text += static_cast<char>(ch);
	}
	while (!text.empty() && text.front() == ' ') text.erase(text.begin());
	while (!text.empty() && text.back() == ' ') text.pop_back();
	return(text);
}


template <typename Info>
FriendsClass & Owner(Info const * info)
{
	return(*static_cast<FriendsClass *>(info->ClientData));
}


// The pipe carries single lines of printable ASCII; the game checks the ticket itself.
bool Valid_Ticket(std::string_view text)
{
	return(!text.empty() && text.size() < EOS_CUSTOMINVITES_MAX_PAYLOAD_LENGTH
		&& std::all_of(text.begin(), text.end(), [](char ch) {return(ch > ' ' && ch <= '~');}));
}

}


FriendsClass::FriendsClass(EOS_HConnect connect, EOS_HAuth auth, ServicesType const & services, WriteType write, AskType ask) :
	AccountLoginClass(connect, auth, ask, WithFriends()),
	Services(services),
	Friends(connect, services.Friends, [this](EOS_EResult result) {Listed(result);}),
	Write(write)
{
}


FriendsClass::~FriendsClass(void)
{
	State = Phase::STOPPED;
	if (Offer.Number) Finish_Offer(false);
	if (Arrivals) EOS_CustomInvites_RemoveNotifyCustomInviteReceived(Services.Invites, Arrivals);
	if (Services.Presence && OnPresence) EOS_Presence_RemoveNotifyOnPresenceChanged(Services.Presence, OnPresence);
}


void FriendsClass::Start(std::uint64_t now)
{
	Now = now;
	Deadline = now + TIMEOUT;
	Start_Account();
}


void FriendsClass::Asking(void)
{
	Deadline = Now + ASK_TIMEOUT;
	Say("SIGNIN");
}


void FriendsClass::Say(std::string_view message)
{
	if (Running() && !Write(message)) State = Phase::STOPPED;
}


void FriendsClass::Fail(std::string_view message)
{
	if (!Running()) return;
	State = Phase::FAILED;
	Write(message);
}


void FriendsClass::Signed_In(std::string const &, bool account)
{
	if (!Local || !account || !Epic) return(Fail("ERROR LOGIN"));
	State = Phase::READY;
	Say("READY");
	if (!Running()) return;
	Reading = true;
	bool const started = Friends.Start(Local, Epic, Now);
	EOS_CustomInvites_AddNotifyCustomInviteReceivedOptions arrivals{EOS_CUSTOMINVITES_ADDNOTIFYCUSTOMINVITERECEIVED_API_LATEST};
	Arrivals = EOS_CustomInvites_AddNotifyCustomInviteReceived(Services.Invites, &arrivals, this, Received);
	if (Services.Presence) {
		EOS_Presence_AddNotifyOnPresenceChangedOptions presence{EOS_PRESENCE_ADDNOTIFYONPRESENCECHANGED_API_LATEST};
		OnPresence = EOS_Presence_AddNotifyOnPresenceChanged(Services.Presence, &presence, this, Presence_Changed);
	}
	if (!started || !Arrivals || (Services.Presence && !OnPresence)) Fail("ERROR SDK");
}


void FriendsClass::Read_List(void)
{
	Reading = true;
	Friends.Read(Now);
}


void FriendsClass::Listed(EOS_EResult result)
{
	if (!Running()) return;
	if (result != Result::EOS_Success) {
		if (!Friends.Is_Known()) return(Fail("ERROR FRIENDS " + std::string(EOS_EResult_ToString(result))));
		// Keep a list that was read before; the next round tries again.
		if (Published.empty()) return(Fail("ERROR LOST"));
		Reading = false;
		return;
	}
	Loading.clear();
	for (auto const & entry : Friends.Players()) Loading.push_back({entry});
	Next = 0;
	Name_Next();
}


bool FriendsClass::Read_Name(FriendType & entry)
{
	entry.Name = Display_Name(Services.Users, Epic, entry.Account);
	return(!entry.Name.empty());
}


void FriendsClass::Name_Next(void)
{
	while (Next < Loading.size() && Naming < MAX_NAMES) {
		FriendType & entry = Loading[Next++];
		if (Read_Name(entry)) continue;
		++Naming;
		EOS_UserInfo_QueryUserInfoOptions query{EOS_USERINFO_QUERYUSERINFO_API_LATEST, Epic, entry.Account};
		EOS_UserInfo_QueryUserInfo(Services.Users, &query, this, Named);
	}
	if (Naming || !Reading) return;
	std::erase_if(Loading, [](FriendType const & entry) {return(entry.Name.empty());});
	PresenceNext = 0;
	PresenceQueries = 0;
	Presence_Next();
}


bool FriendsClass::Read_Presence(FriendType & entry)
{
	entry.Online = false;
	entry.Status.clear();
	if (!Services.Presence) return(true);
	EOS_Presence_CopyPresenceOptions copy{EOS_PRESENCE_COPYPRESENCE_API_LATEST, Epic, entry.Account};
	EOS_Presence_Info * info = nullptr;
	if (EOS_Presence_CopyPresence(Services.Presence, &copy, &info) != Result::EOS_Success || !info) return(false);
	if (info->Status != EOS_Presence_EStatus::EOS_PS_Offline) {
		entry.Online = true;
		entry.Status = Clean_Status(info->RichText);
		if (entry.Status.empty()) {
			switch (info->Status) {
				case EOS_Presence_EStatus::EOS_PS_Away:
				case EOS_Presence_EStatus::EOS_PS_ExtendedAway:
					entry.Status = "Away";
					break;
				case EOS_Presence_EStatus::EOS_PS_DoNotDisturb:
					entry.Status = "Busy";
					break;
				default:
					entry.Status = "Online";
					break;
			}
		}
	}
	EOS_Presence_Info_Release(info);
	return(true);
}


void FriendsClass::Presence_Next(void)
{
	if (Services.Presence) {
		while (PresenceNext < Loading.size() && PresenceQueries < MAX_NAMES) {
			FriendType & entry = Loading[PresenceNext++];
			if (Read_Presence(entry) && PresenceKnown.contains(entry.Account)) continue;
			++PresenceQueries;
			EOS_Presence_QueryPresenceOptions query{EOS_PRESENCE_QUERYPRESENCE_API_LATEST, Epic, entry.Account};
			EOS_Presence_QueryPresence(Services.Presence, &query, this, Presence_Queried);
		}
	}
	if (PresenceQueries || !Reading) return;
	Reading = false;
	std::erase_if(PresenceKnown, [this](EOS_EpicAccountId account) {
		return(std::none_of(Loading.begin(), Loading.end(), [account](FriendType const & entry) {return(entry.Account == account);}));
	});
	List = std::move(Loading);
	Loading.clear();
	Publish_List();
}


void FriendsClass::Publish_List(void)
{
	std::sort(List.begin(), List.end(), [](FriendType const & a, FriendType const & b) {
		if (a.Online != b.Online) return(a.Online);
		if (a.Name != b.Name) return(a.Name < b.Name);
		return(a.Id < b.Id);
	});
	std::string line = "FRIENDS";
	for (auto const & entry : List) {
		std::string item = entry.Id + ":" + To_Hex(entry.Name);
		if (entry.Online || !entry.Status.empty()) {
			item += entry.Online ? ":1:" : ":0:";
			item += To_Hex(entry.Status);
		}
		if (line.size() + 1 + item.size() > MAX_LINE) break;
		line += ' ';
		line += item;
	}
	if (line == Published) return;
	Published = line;
	Say(line);
}


void EOS_CALL FriendsClass::Presence_Queried(EOS_Presence_QueryPresenceCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!self.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode == Result::EOS_Success) {
		self.PresenceKnown.insert(info->TargetUserId);
		for (auto & entry : self.Loading) {
			if (entry.Account == info->TargetUserId) self.Read_Presence(entry);
		}
	}
	if (self.PresenceQueries) --self.PresenceQueries;
	self.Presence_Next();
}


void EOS_CALL FriendsClass::Presence_Changed(EOS_Presence_PresenceChangedCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!self.Running() || info->LocalUserId != self.Epic) return;
	for (auto & entry : self.Loading) {
		if (entry.Account == info->PresenceUserId) self.Read_Presence(entry);
	}
	auto const found = std::find_if(self.List.begin(), self.List.end(), [&](FriendType const & entry) {return(entry.Account == info->PresenceUserId);});
	if (found == self.List.end()) return;
	self.PresenceKnown.insert(info->PresenceUserId);
	self.Read_Presence(*found);
	self.Publish_List();
}


void EOS_CALL FriendsClass::Named(EOS_UserInfo_QueryUserInfoCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!self.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	for (auto & entry : self.Loading) {
		if (entry.Account == info->TargetUserId) self.Read_Name(entry);
	}
	if (self.Naming) --self.Naming;
	self.Name_Next();
}


void FriendsClass::Invite(std::string_view id, std::string_view ticket)
{
	auto const entry = std::find_if(List.begin(), List.end(), [&](FriendType const & item) {return(item.Id == id);});
	if (Recipient || entry == List.end() || !Friends.Is_Friend(entry->Account)) return(Say("UNSENT"));
	std::string const payload(ticket);
	EOS_CustomInvites_SetCustomInviteOptions set{EOS_CUSTOMINVITES_SETCUSTOMINVITE_API_LATEST, Local, payload.c_str()};
	if (EOS_CustomInvites_SetCustomInvite(Services.Invites, &set) != Result::EOS_Success) return(Say("UNSENT"));
	Recipient = entry->Player;
	EOS_CustomInvites_SendCustomInviteOptions send{EOS_CUSTOMINVITES_SENDCUSTOMINVITE_API_LATEST, Local, &Recipient, 1};
	EOS_CustomInvites_SendCustomInvite(Services.Invites, &send, this, Sent);
}


void EOS_CALL FriendsClass::Sent(EOS_CustomInvites_SendCustomInviteCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!self.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	self.Recipient = nullptr;
	self.Say(info->ResultCode == Result::EOS_Success ? "SENT" : "UNSENT");
}


void EOS_CALL FriendsClass::Received(EOS_CustomInvites_OnCustomInviteReceivedCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!self.Running() || info->LocalUserId != self.Local || !info->CustomInviteId || !*info->CustomInviteId) return;
	if (self.Offer.Number && self.Offer.Id == info->CustomInviteId && self.Offer.Sender == info->TargetUserId) return;
	if (!self.Offer.Number && info->TargetUserId && info->Payload && Valid_Ticket(info->Payload)) {
		self.Offer = {info->TargetUserId, info->CustomInviteId, info->Payload, self.Now + OFFER_TIME, ++self.Offers};
		return;
	}
	EOS_CustomInvites_FinalizeInviteOptions refuse{EOS_CUSTOMINVITES_FINALIZEINVITE_API_LATEST,
		info->TargetUserId, info->LocalUserId, info->CustomInviteId, Result::EOS_Canceled};
	EOS_CustomInvites_FinalizeInvite(self.Services.Invites, &refuse);
}


bool FriendsClass::Finish_Offer(bool accept)
{
	EOS_CustomInvites_FinalizeInviteOptions options{EOS_CUSTOMINVITES_FINALIZEINVITE_API_LATEST,
		Offer.Sender, Local, Offer.Id.c_str(), accept ? Result::EOS_Success : Result::EOS_Canceled};
	bool const done = EOS_CustomInvites_FinalizeInvite(Services.Invites, &options) == Result::EOS_Success;
	Offer = {};
	return(accept && done);
}


void FriendsClass::Withdraw_Offer(void)
{
	std::string const number = std::to_string(Offer.Number);
	bool const shown = Offer.Shown;
	Finish_Offer(false);
	if (shown) Say("WITHDRAWN " + number);
}


// Only a current friend may put an invitation in front of the player.
void FriendsClass::Review_Offer(void)
{
	if (!Offer.Number) return;
	if (Now >= Offer.Expires) return(Withdraw_Offer());
	if (Published.empty()) return;
	auto const sender = std::find_if(List.begin(), List.end(), [&](FriendType const & entry) {return(entry.Player == Offer.Sender);});
	if (sender != List.end() && Friends.Is_Friend(sender->Account)) {
		if (Offer.Shown) return;
		Offer.Shown = true;
		return(Say("OFFER " + std::to_string(Offer.Number) + " " + Offer.Ticket));
	}
	if (Reading) return;
	if (Offer.Shown || Offer.Looked) return(Withdraw_Offer());
	Offer.Looked = true;
	Read_List();
}


void FriendsClass::Tick(std::uint64_t now)
{
	if (!Running()) return;
	Now = now;
	if (State == Phase::LOGIN) {
		if (now >= Deadline) Fail("ERROR LOGIN");
		return;
	}
	if (EOS_Auth_GetLoginStatus(Auth, Epic) != EOS_ELoginStatus::EOS_LS_LoggedIn
		|| EOS_Connect_GetLoginStatus(Connect, Local) != EOS_ELoginStatus::EOS_LS_LoggedIn) return(Fail("ERROR LOST"));
	Review_Offer();
	if (Running() && !Reading && Friends.Is_Due(Now)) Read_List();
}


void FriendsClass::Feed(std::string_view bytes)
{
	for (char const ch : bytes) {
		if (!Running()) return;
		if (ch == '\n') {
			Command(Input);
			Input.clear();
		} else if (ch < ' ' || ch > '~' || Input.size() >= MAX_INPUT) {
			Fail("ERROR PROTOCOL");
		} else {
			Input.push_back(ch);
		}
	}
}


void FriendsClass::Command(std::string_view line)
{
	if (line == "STOP") {
		State = Phase::STOPPED;
		return;
	}
	if (State != Phase::READY) return(Fail("ERROR PROTOCOL"));
	auto const space = line.find(' ');
	std::string_view const verb = line.substr(0, space);
	std::string_view const text = space == line.npos ? std::string_view() : line.substr(space + 1);
	if (verb == "INVITE") {
		auto const split = text.find(' ');
		if (split == text.npos || !Valid_Ticket(text.substr(split + 1))) return(Fail("ERROR PROTOCOL"));
		return(Invite(text.substr(0, split), text.substr(split + 1)));
	}
	unsigned number = 0;
	auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	bool const accept = verb == "ACCEPT";
	if ((!accept && verb != "DECLINE") || error != std::errc() || end != text.data() + text.size() || !number) return(Fail("ERROR PROTOCOL"));

	// The invitation can have been withdrawn while the answer was on its way.
	if (accept) Review_Offer();
	bool const current = Offer.Number == number && Offer.Shown;
	bool const joined = current && Finish_Offer(accept);
	if (accept) Say((joined ? "JOIN " : "LOST ") + std::to_string(number));
}
