/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The link screens never display or log network addresses or player IDs.

#include "always.h"

#include "shellp2p.h"

#include "_keyboar.h"
#include "discordrpc.h"
#include "discordsocial.h"
#include "epicroom.h"
#include "gamemode.h"
#include "keyboard.h"
#include "profile.h"
#include "relaycompare.h"
#include "shellcncnet.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "win.h"
#include "winstub.h"

#include "p2plink.h"
#include "privateplay.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <memory>
#include <string>


namespace {

enum {
	HIT_ACTION = 1,
	HIT_FOOT,			// arg: P2PFootType
	HIT_FIELD,
	HIT_DISCORD,
	HIT_FRIENDS,
	HIT_SEND
};

enum DiscordActionType {
	SHARE_INVITE,
	HIDE_INVITE,
	ALLOW_REQUEST,
	REFUSE_REQUEST,
	OPEN_FRIENDS,
	CLOSE_FRIENDS,
	CONNECT_DISCORD,
	PREV_FRIENDS,
	NEXT_FRIENDS
};

constexpr int FRIEND_ROWS = 5;
constexpr int ROUTE_ROWS = 4;
constexpr ULONGLONG PINGS_EVERY = 3000;	// The link can lose a message, so the pings go out again.

enum P2PActionType {
	DO_COPY,
	DO_PASTE,
	DO_REVIEW_DISCORD,
	DO_PRIVATE_HOST,
	DO_DISCORD_HOST,
	DO_PRIVATE_JOIN,
	DO_PRIVATE_ACCEPT,
	DO_PRIVATE_DECLINE,
	DO_USE_RELAY,
	DO_OPEN_ROOM
};

enum P2PFootType {
	FOOT_STOP,
	FOOT_BACK
};

std::size_t const INVITE_TYPED_MAX = 160;
constexpr std::size_t CLIPBOARD_LIMIT = 4096;

char const * Private_Phase_Text(P2P::PrivateLinkClass const & link)
{
	switch (link.Phase()) {
		case P2P::PrivatePhase::IDLE:		return("Ready");
		case P2P::PrivatePhase::LOGIN:		return("Signing in to Epic" SHELL_ELLIPSIS);
		case P2P::PrivatePhase::CHOOSING:	return("Creating your friend code" SHELL_ELLIPSIS);
		case P2P::PrivatePhase::WAITING:		return("Waiting for a friend");
		case P2P::PrivatePhase::ASKING:		return("Waiting for host approval");
		case P2P::PrivatePhase::APPROVAL:	return("Join request");
		case P2P::PrivatePhase::LINKING:		return("Checking the Epic relay" SHELL_ELLIPSIS);
		case P2P::PrivatePhase::CONNECTED:	return("Connected to your friend");
		case P2P::PrivatePhase::ROOM:		return("Opening the game room" SHELL_ELLIPSIS);
		case P2P::PrivatePhase::FAILED:		return(link.Error_Text());
	}
	return("");
}


// Chat clients may wrap a friend code in whitespace.
std::string Clean_Invite(std::string const & text)
{
	std::string out;
	for (char const ch : text) {
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
		if (out.size() >= INVITE_TYPED_MAX || (!std::isalnum((unsigned char)ch) && ch != '-' && ch != '_')) return(std::string());
		out.push_back(ch);
	}
	if (!out.starts_with("TSJ1") && !out.starts_with("TSJ2C-")) out.clear();
	return(out);
}

}


bool Shell_Copy_Invite(std::string const & text)
{
	if (text.empty() || text.size() >= CLIPBOARD_LIMIT || text.find('\0') != std::string::npos || !OpenClipboard(MainWindow)) {
		return(false);
	}
	bool done = false;
	HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
	if (mem != nullptr) {
		void * dst = GlobalLock(mem);
		if (dst != nullptr) {
			memcpy(dst, text.c_str(), text.size() + 1);
			GlobalUnlock(mem);
			done = EmptyClipboard() && SetClipboardData(CF_TEXT, mem) != nullptr;
		}
		if (!done) {
			GlobalFree(mem);
		}
	}
	CloseClipboard();
	return(done);
}


std::string Shell_Paste_Invite(void)
{
	std::string text;
	if (!IsClipboardFormatAvailable(CF_TEXT) || !OpenClipboard(MainWindow)) {
		return(text);
	}
	HANDLE const data = GetClipboardData(CF_TEXT);
	if (data != nullptr) {
		char const * const chars = static_cast<char const *>(GlobalLock(data));
		if (chars != nullptr) {
			SIZE_T const size = std::min<SIZE_T>(GlobalSize(data), CLIPBOARD_LIMIT);
			SIZE_T const length = strnlen(chars, size);
			if (length < size) text.assign(chars, length);
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return(text);
}


namespace {

class P2PScreenClass : public ShellScreenClass
{
	public:
		explicit P2PScreenClass(bool from_discord) :
			RelayInstalled(P2P::Epic_Relay_Available())
		{
			Use_Backdrop(170);
			Use_MenuStudio_Skin();
			Setup.Build = Network_Build_Id();
			Setup.Rules = Rulesets::Lobby_Hash();
			if (from_discord) Load_Discord_Invite();
		}

		~P2PScreenClass(void) override {Withdraw_Discord();}

	protected:
		virtual float Box_Width(void) const override {return(RelayInstalled ? 2000.0f : 1320.0f);}
		virtual float Box_Height(void) const override {return(RelayInstalled ? 1320.0f : 440.0f);}
		virtual int Navigation_Page(void) const override
		{
			if (ShowingFriends) return(3);
			return(PrivateLink ? 2 : DiscordLaunch ? 1 : 0);
		}
		HoloRectType Navigation_Region(void) const override
		{
			if (ShowingFriends && DrawnFriends.W > 0) return DrawnFriends;
			float const top = RelayInstalled ? 116.0f : 80.0f;
			return {60.0f, top, Box_Width() - 120.0f, Box_Height() - 244.0f - top};
		}
		virtual int Abandoned(void) override {return(0);}
		virtual bool Text_Active(void) const override
		{
			return(RelayInstalled && !DiscordLaunch && PrivateLink == nullptr);
		}

		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual int Poll(void) override {return(EpicRoom ? 2 : -1);}

		// The two compare check codes in another program, and neither may lose the other meanwhile.
		virtual bool Runs_Unfocused(void) const override {return(Link_Running() && PrivateLink->Phase() > P2P::PrivatePhase::WAITING);}

	private:
		bool Link_Running(void) const
		{
			return(PrivateLink && PrivateLink->Phase() != P2P::PrivatePhase::FAILED);
		}

		char const * Invite_Error(void) const;
		void Start_Private(bool host, bool discord);
		void Load_Discord_Invite(void);
		void Review_Discord(void);
		void Share_Discord(bool choose_friend);
		void Open_Friends(void);
		void Withdraw_Discord(void);
		void Discord_Click(int id, int arg);
		void Stop(void);
		void Open_Room(void);
		void Say(std::string const & text, bool bad) {Message = text; MessageBad = bad;}

		void Render_Private(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Entry(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Seats(ShellCanvasClass & canvas, float x, float y, float w, P2P::PrivatePhase phase);
		void Render_Discord(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Friends(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Routes(ShellCanvasClass & canvas, float x, float y, float w);
		void Compare_Relays(void);
		CnCNetRelayType const * Best_Relay(void) const;
		void Render_Invite_Box(ShellCanvasClass & canvas, float x, float y, float w, char const * text, bool typing);

		P2P::LinkSetupType Setup;
		bool const RelayInstalled;
		bool DiscordLaunch = false;
		DiscordJoin::JoinStage ShownStage = DiscordJoin::JoinStage::None;
		std::string ShownKey;
		bool PrivateHost = false;
		bool ShareWhenReady = false;
		bool Sharing = false;
		bool ShowingFriends = false;
		HoloRectType DrawnFriends;
		ULONGLONG SendDeadline = 0;
		int FirstFriend = 0;
		std::array<std::string, FRIEND_ROWS> VisibleFriends;
		DiscordJoin::RequestBook::RequestType ShownRequest;
		std::unique_ptr<P2P::PrivateLinkClass> PrivateLink;
		P2P::PrivatePhase SeenPrivate = P2P::PrivatePhase::IDLE;
		std::unique_ptr<FriendRoomClass> Room;		// Asked for, and open once the other game has answered.

		// CnCNet's relays as both players reach them, compared once the two games are linked.
		std::vector<CnCNetRelayType> Relays;
		std::vector<RelayCompare::PingType> MyPings;
		std::vector<RelayCompare::PingType> TheirPings;
		std::vector<RelayCompare::RouteType> Routes;
		bool Surveyed = false;
		bool Compared = false;
		ULONGLONG NextPings = 0;
		std::string Typed;
		std::string FieldError;
		std::string Message;
		bool MessageBad = false;
		std::string Shown;					// What the last Tick saw, so the screen redraws only for a change.
		bool Caret = false;
};


char const * P2PScreenClass::Invite_Error(void) const
{
	if (Typed.empty()) return("Paste a code first.");
	if (Typed.starts_with("TSJ2C-")) return("Use Invite a Friend > Room Code for a CnCNet room.");
	if (P2P::PrivateLinkClass::Valid_Invite(Typed, Setup)) return(nullptr);
	return("Check the friend code, game version and rules.");
}


void P2PScreenClass::Start_Private(bool host, bool discord)
{
	if (PrivateLink != nullptr || !RelayInstalled) return;
	if (DiscordLaunch && (host || !Discord_Invites_Enabled() || !P2P::Epic_Relay_Available())) {
		Typed.clear();
		Say("Discord invites and the Epic relay helper are required.", true);
		return;
	}
	if (discord && !Discord_Invites_Enabled()) return;
	if (!host) {
		if (char const * const error = Invite_Error()) {
			Shell_Play_Sound(SHELL_SFX_ALERT);
			if (DiscordLaunch) Say(error, true);
			else FieldError = error;
			return;
		}
	}
	P2P::LinkSetupType setup = Setup;
	setup.MapPort = false;
	PrivateLink = std::make_unique<P2P::PrivateLinkClass>(setup);
	Say("", false);
	FieldError.clear();
	bool const started = host ? PrivateLink->Host() : PrivateLink->Join(Typed);
	if (started || DiscordLaunch) Typed.clear();
	if (started) {
		PrivateHost = host;
		ShareWhenReady = host && discord;
	} else {
		if (host || DiscordLaunch) Say(PrivateLink->Error_Text(), true);
		else FieldError = PrivateLink->Error_Text();
		Shell_Play_Sound(SHELL_SFX_ALERT);
		PrivateLink.reset();
	}
}


void P2PScreenClass::Load_Discord_Invite(void)
{
	DiscordLaunch = true;
	FieldError.clear();
	Typed = Discord_Joiner().Take_Private_Invite(GetTickCount64());
	if (!Discord_Invites_Enabled() || !RelayInstalled) {
		Typed.clear();
		Say("Discord invites and the Epic relay helper are required.", true);
	} else if (!P2P::PrivateLinkClass::Valid_Invite(Typed, Setup)) {
		Typed.clear();
		Say("This Discord invitation expired or is incompatible. Ask your friend for another.", true);
	} else {
		Say("", false);
	}
}


void P2PScreenClass::Review_Discord(void)
{
	if (!Text_Active() || !Discord_Invites_Enabled()) return;
	Discord_Pump();
	auto & joiner = Discord_Joiner();
	if (joiner.Is_CnCNet() || joiner.Stage() != ShownStage || ShownKey != joiner.Invite_Key()) return;
	if (ShownStage == DiscordJoin::JoinStage::Invitation) {
		if (!Discord_Review_Invite()) Say("Discord could not retrieve the invite. Ask for a new one.", true);
	} else if (ShownStage == DiscordJoin::JoinStage::Offer && joiner.Accept_Offer(GetTickCount64())) {
		Load_Discord_Invite();
	}
}


void P2PScreenClass::Open_Friends(void)
{
	FirstFriend = 0;
	ShowingFriends = true;
	Say("", false);
	if (DiscordSocial::Auth_State().Connected) DiscordSocial::Refresh_Relationships();
}


void P2PScreenClass::Share_Discord(bool choose_friend)
{
	if (!PrivateHost || !PrivateLink || PrivateLink->Phase() != P2P::PrivatePhase::WAITING) return;
	Sharing = Discord_Share_Private(PrivateLink->Invite());
	Say(Sharing ? "" : "Could not share this friend code on Discord.", !Sharing);
	if (Sharing && choose_friend && DiscordSocial::Bridge_Installed()) Open_Friends();
}


void P2PScreenClass::Withdraw_Discord(void)
{
	if (Sharing) Discord_Clear_Party();
	ShareWhenReady = false;
	Sharing = false;
	ShowingFriends = false;
	SendDeadline = 0;
	ShownRequest = {};
}


void P2PScreenClass::Discord_Click(int id, int arg)
{
	if (DiscordLaunch || !PrivateLink || PrivateLink->Phase() != P2P::PrivatePhase::WAITING) return;
	// The shell handles queued clicks before its first tick after switching back to the game.
	PrivateLink->Tick();
	if (PrivateLink->Phase() != P2P::PrivatePhase::WAITING || !Discord_Invites_Enabled()) {
		Withdraw_Discord();
		return;
	}
	Discord_Pump();
	if (!Sharing) {
		if (id == HIT_DISCORD && arg == SHARE_INVITE) Share_Discord(false);
		return;
	}

	if (id == HIT_DISCORD && arg == HIDE_INVITE) {
		Withdraw_Discord();
		Say("Join hidden. Leave the lobby to retire the friend code.", false);
		return;
	}
	if (ShowingFriends) {
		if (id == HIT_SEND) {
			if (SendDeadline || !DiscordSocial::Auth_State().Connected || arg < 0 || arg >= FRIEND_ROWS) return;
			auto const & friends = DiscordSocial::Friends();
			int const index = FirstFriend + arg;
			if (index >= (int)friends.size() || VisibleFriends[arg] != friends[index].UserId) {
				Say("The friends list changed. Select your friend again.", true);
				return;
			}
			if (DiscordSocial::Send_Invite(VisibleFriends[arg], "Join my private OpenTS game through an Epic relay.")) {
				SendDeadline = GetTickCount64() + 30000;
				ShowingFriends = false;
				Say("Sending Discord invite" SHELL_ELLIPSIS, false);
			} else {
				Say("Could not send this invite. Check your Discord connection.", true);
			}
		} else if (arg == CLOSE_FRIENDS) {
			ShowingFriends = false;
		} else if (arg == CONNECT_DISCORD && !DiscordSocial::Auth_State().Connected) {
			DiscordSocial::Auth_Connect();
		} else if (arg == PREV_FRIENDS || arg == NEXT_FRIENDS) {
			int const previous = FirstFriend;
			Wheel(HIT_FRIENDS, 0, arg == PREV_FRIENDS ? FRIEND_ROWS : -FRIEND_ROWS);
			Transition_Tab(previous, FirstFriend);
		}
		return;
	}

	if (id != HIT_DISCORD) return;
	if (arg == OPEN_FRIENDS && !SendDeadline && DiscordSocial::Bridge_Installed()) {
		Open_Friends();
	} else if (arg == ALLOW_REQUEST || arg == REFUSE_REQUEST) {
		DiscordJoin::RequestBook::RequestType request;
		if (!Discord_Requests().Front(request) || request.UserId != ShownRequest.UserId
			|| request.At != ShownRequest.At || request.InviteKey != ShownRequest.InviteKey) return;
		Discord_Answer_Request(arg == ALLOW_REQUEST);
		ShownRequest = {};
		Say(arg == ALLOW_REQUEST ? "Request allowed. Compare check codes before accepting the connection." : "Request refused.", false);
	}
}


void P2PScreenClass::Stop(void)
{
	Withdraw_Discord();
	Room.reset();
	PrivateLink.reset();
	PrivateHost = false;
	FieldError.clear();
	SeenPrivate = P2P::PrivatePhase::IDLE;
	Relays.clear();
	MyPings.clear();
	TheirPings.clear();
	Routes.clear();
	Surveyed = Compared = false;
	NextPings = 0;
}


void P2PScreenClass::Open_Room(void)
{
	Room = std::make_unique<FriendRoomClass>(PrivateHost);
	if (Room->Open(*PrivateLink)) return;
	Room.reset();
	Stop();
	Say("The game room could not be opened. Make a new invitation.", true);
	Shell_Play_Sound(SHELL_SFX_ALERT);
}


void P2PScreenClass::Compare_Relays(void)
{
	bool changed = false;
	if (!Surveyed && CnCNet_Surveyed_Relays(Relays)) {
		Surveyed = changed = true;
		for (CnCNetRelayType const & relay : Relays) {
			auto const address = RelayCompare::Parse_Address(relay.Address);
			if (address) MyPings.push_back({*address, (std::uint16_t)relay.Port, (std::uint16_t)std::min(relay.Ping, 9999)});
		}
	}
	P2P::BytesType data;
	while (PrivateLink->Receive(data)) {
		if (auto pings = RelayCompare::Read_Pings(data)) {
			TheirPings = std::move(*pings);
			Compared = changed = true;
		}
	}
	if (changed) Routes = RelayCompare::Rank(MyPings, TheirPings);
	if (Surveyed && GetTickCount64() >= NextPings) {
		PrivateLink->Send(RelayCompare::Write_Pings(MyPings));
		NextPings = GetTickCount64() + PINGS_EVERY;
	}
}


CnCNetRelayType const * P2PScreenClass::Best_Relay(void) const
{
	if (Routes.empty()) return(nullptr);
	for (CnCNetRelayType const & relay : Relays) {
		auto const address = RelayCompare::Parse_Address(relay.Address);
		if (address && *address == Routes.front().Mine.Address && relay.Port == Routes.front().Mine.Port) return(&relay);
	}
	return(nullptr);
}


// The host opens the game room here. A CnCNet room is hosted from its lobby, with the best relay for the two.
void P2PScreenClass::Render_Routes(ShellCanvasClass & canvas, float x, float y, float w)
{
	int const epic = PrivateLink->Round_Trip();
	bool const waiting = !Surveyed || !Compared;
	CnCNetRelayType const * const best = Best_Relay();
	std::string verdict;
	switch (RelayCompare::Judge(epic, Routes)) {
		case RelayCompare::VerdictType::EPIC:	verdict = "Epic is faster for you two. Play here."; break;
		case RelayCompare::VerdictType::CNCNET:	verdict = "CnCNet is faster for you two. A CnCNet room is the better choice."; break;
		case RelayCompare::VerdictType::EVEN:	verdict = "Epic and CnCNet are about equally fast for you two."; break;
		case RelayCompare::VerdictType::UNKNOWN:
			verdict = waiting ? "Comparing with CnCNet's relays" SHELL_ELLIPSIS : "No CnCNet relay answered both of you.";
			break;
	}
	Fit_Line(canvas, x, y, w, verdict.c_str(), SHELL_FONT_BODY, 31.0f, waiting ? SHELL_SOFT : SHELL_WHITE);

	float const total = x + w - 28.0f;
	float const theirs = total - 300.0f;
	float const mine = theirs - 240.0f;
	float top = y + 66.0f;
	canvas.Text(x + 28.0f, top, "RELAY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(mine, top, "YOU", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(theirs, top, "FRIEND", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(total, top, "ROUND TRIP", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	top += 38.0f;
	auto const row = [&](std::string const & name, int near_ping, int far_ping, int sum, bool first) {
		auto const number = [&](float at, int value, unsigned ink) {
			std::string const text = value >= 0 ? std::to_string(value) + " MS" : std::string(SHELL_EN_DASH);
			Digits(canvas, at, top + 19.0f, text.c_str(), SHELL_FONT_MONO, 24.0f, ink, SHELL_ALIGN_RIGHT);
		};
		if (first) Shell_Quiet_Ground(canvas, x, top, w, 62.0f);
		Fit_Line(canvas, x + 28.0f, top + 15.0f, mine - x - 220.0f, name.c_str(), first ? SHELL_FONT_BODY_BOLD : SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		number(mine, near_ping, SHELL_SOFT);
		number(theirs, far_ping, SHELL_SOFT);
		number(total, sum, sum < 0 ? SHELL_MUTED : sum < 80 ? SHELL_GREEN : sum < 160 ? SHELL_AMBER : SHELL_RED);
		top += 66.0f;
	};
	row("Epic relay (measured)", -1, -1, epic, false);
	Shell_Row_Rule(canvas, x, top, w);
	top += 6.0f;
	for (int index = 0; index < ROUTE_ROWS && index < (int)Routes.size(); index++) {
		auto const & route = Routes[index];
		std::string name = "CnCNet relay";
		for (CnCNetRelayType const & relay : Relays) {
			auto const address = RelayCompare::Parse_Address(relay.Address);
			if (address && *address == route.Mine.Address && relay.Port == route.Mine.Port) {
				name = relay.Name + (relay.Country.empty() ? "" : "  " SHELL_DOT "  " + relay.Country);
			}
		}
		row(name, route.Mine.Ping, route.Theirs, route.Total(), index == 0);
	}
	if (PrivateHost) {
		Button(canvas, x, y + 490.0f, 700.0f, 92.0f, Room ? "OPENING" SHELL_ELLIPSIS : "OPEN GAME ROOM", HIT_ACTION, DO_OPEN_ROOM, true, !Room);
	} else {
		Fit_Line(canvas, x, y + 520.0f, w - 800.0f, "The host opens the game room for both of you.", SHELL_FONT_BODY, 29.0f, SHELL_SOFT);
	}
	if (best) {
		bool const chosen = CnCNet_Is_Chosen_Relay(*best);
		Button(canvas, x + w - 760.0f, y + 490.0f, 760.0f, 92.0f, chosen ? "USED WHEN YOU HOST" : "USE BEST CNCNET RELAY WHEN I HOST",
			HIT_ACTION, DO_USE_RELAY, false, !chosen);
	}
}


void P2PScreenClass::Render_Invite_Box(ShellCanvasClass & canvas, float x, float y, float w, char const * text, bool typing)
{
	char const * const label = "FRIEND CODE";
	canvas.Text(x, y, label, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	float const height = typing ? 136.0f : 80.0f;
	Shell_Entry_Ground(canvas, x, y + 32.0f, w, height, typing, typing && Is_Hover(HIT_FIELD, 0));
	float const tw = Fit_Field(canvas, x + 28.0f, y + 54.0f, w - 64.0f, text, SHELL_FONT_MONO, 26.0f, SHELL_WHITE);
	if (typing) {
		Hit(x, y + 32.0f, w, height, HIT_FIELD, 0);
		if (Caret) {
			canvas.Fill(x + 32.0f + tw, y + 50.0f, 3.0f, 44.0f, Shell_Highlight(canvas));
		}
		if (Typed.empty()) {
			canvas.Text(x + 42.0f, y + 54.0f, "Paste a code (Ctrl+V)", SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
		}
		char const * const error = !FieldError.empty() ? FieldError.c_str() : (Typed.empty() ? nullptr : Invite_Error());
		if (error || !Typed.empty()) {
			unsigned const ink = error ? SHELL_RED : SHELL_GREEN;
			if (error) canvas.Fill(x, y + 32.0f, 5.0f, height, ink);
			Icon(canvas, error ? SHELL_ICON_WARNING : SHELL_ICON_ONLINE, x + 40.0f, y + 131.0f, 15.0f, ink);
			Fit_Line(canvas, x + 72.0f, y + 113.0f, w - 96.0f, error ? error : "Code matches this version and rules.", SHELL_FONT_BODY, 27.0f, ink);
		}
	}
}


void P2PScreenClass::Render_Discord(ShellCanvasClass & canvas, float x, float y, float w)
{
	Shell_Row_Rule(canvas, x, y, w);
	y += 24.0f;
	if (!Sharing) {
		bool const enabled = Discord_Invites_Enabled();
		Button(canvas, x, y, 530.0f, 92.0f, "SHARE ON DISCORD", HIT_DISCORD, SHARE_INVITE, false, enabled);
		Fit_Line(canvas, x + 570.0f, y + 5.0f, w - 570.0f, enabled
			? "Show Join on your Discord profile."
			: "Enable Discord status and invites in Options to share.", SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		Fit_Line(canvas, x + 570.0f, y + 50.0f, w - 570.0f, "Anyone with the invite can request a connection.", SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
		return;
	}

	bool const bridge = DiscordSocial::Bridge_Installed();
	Button(canvas, x, y, 465.0f, 92.0f, "HIDE JOIN", HIT_DISCORD, HIDE_INVITE, false);
	if (bridge) {
		Button(canvas, x + 489.0f, y, 465.0f, 92.0f, "INVITE FRIEND", HIT_DISCORD, OPEN_FRIENDS, true, !SendDeadline);
	}
	float const offset = bridge ? 994.0f : 505.0f;
	Fit_Line(canvas, x + offset, y + 4.0f, w - offset, "Join is visible on Discord.", SHELL_FONT_BODY, 28.0f, SHELL_GREEN);
	Fit_Line(canvas, x + offset, y + 49.0f, w - offset, "Leaving retires all copies of the code.", SHELL_FONT_BODY, 27.0f, SHELL_SOFT);
	ShownRequest = {};
	if (Discord_Requests().Front(ShownRequest)) {
		y += 116.0f;
		Shell_Row_Rule(canvas, x, y, w);
		Fit_Line(canvas, x, y + 43.0f, w - 820.0f, (ShownRequest.Name + " wants to join from Discord.").c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
		Fit_Line(canvas, x, y + 91.0f, w - 820.0f, "Allow shares the invite. You still check the code.", SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
		Button(canvas, x + w - 768.0f, y + 39.0f, 372.0f, 92.0f, "REFUSE", HIT_DISCORD, REFUSE_REQUEST, false);
		Button(canvas, x + w - 372.0f, y + 39.0f, 372.0f, 92.0f, "ALLOW", HIT_DISCORD, ALLOW_REQUEST, true);
	}
}


void P2PScreenClass::Render_Friends(ShellCanvasClass & canvas, float x, float y, float w)
{
	DrawnFriends = {x, y + 60.0f, w, 440.0f};
	Motion_Panel(DrawnFriends.X, DrawnFriends.Y, DrawnFriends.W, DrawnFriends.H);
	canvas.Text(x, y, "INVITE A DISCORD FRIEND", SHELL_FONT_MONO, 26.0f, Shell_Highlight(canvas), SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(x + w, y, "PROFILE SHARING ON", SHELL_FONT_MONO, 24.0f, SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.1f);
	float const buttons = y + 535.0f;
	Button(canvas, x + w - 820.0f, buttons, 416.0f, 88.0f, "HIDE JOIN", HIT_DISCORD, HIDE_INVITE, false);
	Button(canvas, x + w - 380.0f, buttons, 380.0f, 88.0f, "CLOSE", HIT_DISCORD, CLOSE_FRIENDS, false);
	auto const & auth = DiscordSocial::Auth_State();
	if (!auth.Connected) {
		bool const busy = !DiscordSocialLogic::Auth_Connect_Needed(auth);
		Fit_Line(canvas, x, y + 112.0f, w, busy ? "Waiting for Discord sign-in" SHELL_ELLIPSIS
			: "Connect Discord to invite a friend.", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
		Fit_Line(canvas, x, y + 174.0f, w, auth.LastError.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_RED);
		Button(canvas, x, buttons, 524.0f, 88.0f, busy ? "CONNECTING" SHELL_ELLIPSIS : "CONNECT DISCORD", HIT_DISCORD, CONNECT_DISCORD, true, !busy);
		return;
	}

	auto const & friends = DiscordSocial::Friends();
	int const count = (int)friends.size();
	FirstFriend = std::clamp(FirstFriend, 0, std::max(0, count - FRIEND_ROWS));
	VisibleFriends = {};
	Hit(DrawnFriends.X, DrawnFriends.Y, DrawnFriends.W, DrawnFriends.H, HIT_FRIENDS);
	if (!count) {
		canvas.Text(x, y + 112.0f, "No Discord friends loaded.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
	}
	for (int row = 0; row < FRIEND_ROWS && FirstFriend + row < count; ++row) {
		auto const & person = friends[FirstFriend + row];
		VisibleFriends[row] = person.UserId;
		float const top = y + 60.0f + row * 88.0f;
		unsigned const ink = person.InGame ? SHELL_GREEN : (person.Online() ? SHELL_BLUE : SHELL_MUTED);
		Shell_Row_Rule(canvas, x, top, w);
		Icon(canvas, SHELL_ICON_PERSON, x + 14.0f, top + 44.0f, 15.0f, ink);
		char const * const label = person.DisplayName == person.UserId ? "Unnamed Discord friend" : person.DisplayName.c_str();
		Fit_Line(canvas, x + 40.0f, top + 25.0f, w - 620.0f, label, SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
		canvas.Text(x + w - 364.0f, top + 30.0f, person.InGame ? "IN GAME" : (person.Online() ? "ONLINE" : "OFFLINE"), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_RIGHT, 0.12f);
		Button(canvas, x + w - 320.0f, top + 9.0f, 320.0f, 70.0f, "INVITE", HIT_SEND, row, person.Online() || person.InGame);
	}
	if (count > FRIEND_ROWS) {
		Button(canvas, x, buttons, 330.0f, 88.0f, "PREVIOUS", HIT_DISCORD, PREV_FRIENDS, false, FirstFriend > 0);
		Button(canvas, x + 354.0f, buttons, 330.0f, 88.0f, "NEXT", HIT_DISCORD, NEXT_FRIENDS, false, FirstFriend + FRIEND_ROWS < count);
	}
}


void P2PScreenClass::Render_Entry(ShellCanvasClass & canvas, float x, float y, float w)
{
	float const card = (w - 28.0f) / 2.0f;
	bool const share = Discord_Invites_Enabled();
	for (int i = 0; i < 2; ++i) {
		bool const discord = i == 1;
		float const left = x + i * (card + 28.0f);
		unsigned const ink = discord && !share ? SHELL_MUTED : Shell_Highlight(canvas);
		Motion_Panel(left, y, card, 290.0f);
		Shell_Quiet_Ground(canvas, left, y, card, 290.0f);
		canvas.Fill(left, y, card, 4.0f, ink);
		if (discord) {
			Icon(canvas, SHELL_ICON_PERSON, left + 89.0f, y + 78.0f, 30.0f, ink);
			Icon(canvas, SHELL_ICON_PERSON, left + 45.0f, y + 83.0f, 23.0f, ink);
		} else {
			Icon(canvas, SHELL_ICON_HOST, left + 66.0f, y + 78.0f, 40.0f, ink);
		}
		canvas.Text(left + 140.0f, y + 35.0f, discord ? "DISCORD" : "FRIEND CODE", SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE);
		char const * const hint = !discord ? "Copy a one-use code for a friend."
			: (share ? "Adds Join to your Discord profile." : "Enable Discord status and invites in Options.");
		Fit_Line(canvas, left + 140.0f, y + 91.0f, card - 166.0f, hint, SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		Button(canvas, left + 28.0f, y + 158.0f, card - 56.0f, 104.0f, discord ? "HOST VIA DISCORD" : "HOST BY CODE",
			HIT_ACTION, discord ? DO_DISCORD_HOST : DO_PRIVATE_HOST, !discord, !discord || share);
	}
	Icon(canvas, SHELL_ICON_LOCK, x + 18.0f, y + 350.0f, 20.0f, SHELL_AMBER);
	Fit_Line(canvas, x + 62.0f, y + 332.0f, w - 64.0f, "Anyone with an invite can ask to join. You decide who gets in.", SHELL_FONT_BODY, 29.0f, SHELL_SOFT);
	Shell_Row_Rule(canvas, x, y + 425.0f, w);

	y += 492.0f;
	Motion_Panel(x, y, w, 374.0f);
	canvas.Text(x, y, "JOIN A FRIEND", SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE);
	auto const & joiner = Discord_Joiner();
	using Stage = DiscordJoin::JoinStage;
	ShownStage = share && !joiner.Is_CnCNet() ? joiner.Stage() : Stage::None;
	ShownKey = ShownStage == Stage::Invitation ? joiner.Invite_Key() : std::string();
	if (ShownStage == Stage::Invitation || ShownStage == Stage::Offer) {
		Button(canvas, x, y + 278.0f, 840.0f, 96.0f, ShownStage == Stage::Invitation ? "GET DISCORD INVITE" : "REVIEW DISCORD INVITE",
			HIT_ACTION, DO_REVIEW_DISCORD, true);
	} else if (ShownStage == Stage::Resolving || ShownStage == Stage::Refused) {
		Fit_Line(canvas, x, y + 310.0f, w - 628.0f, joiner.Message().c_str(), SHELL_FONT_BODY, 28.0f, ShownStage == Stage::Refused ? SHELL_RED : SHELL_BLUE);
	}
	Render_Invite_Box(canvas, x, y + 80.0f, w - 300.0f, Typed.c_str(), true);
	Button(canvas, x + w - 276.0f, y + 112.0f, 276.0f, 136.0f, "PASTE", HIT_ACTION, DO_PASTE, false);
	bool const valid = Invite_Error() == nullptr;
	Button(canvas, x + w - 590.0f, y + 278.0f, 590.0f, 96.0f, "REQUEST TO JOIN", HIT_ACTION, DO_PRIVATE_JOIN, valid, valid);
}


void P2PScreenClass::Render_Seats(ShellCanvasClass & canvas, float x, float y, float w, P2P::PrivatePhase phase)
{
	using Phase = P2P::PrivatePhase;
	bool const connected = phase == Phase::CONNECTED;
	bool const failed = phase == Phase::FAILED;
	bool const open = PrivateHost && (phase == Phase::LOGIN || phase == Phase::CHOOSING || phase == Phase::WAITING);
	float const seat = (w - 300.0f) / 2.0f;
	float const middle = x + w * 0.5f;
	unsigned const route = failed ? SHELL_RED : (connected ? SHELL_GREEN : SHELL_MUTED);
	canvas.Line(x + seat, y + 101.0f, middle - 52.0f, y + 101.0f, 3.0f, route);
	canvas.Line(middle + 52.0f, y + 101.0f, x + w - seat, y + 101.0f, 3.0f, route);
	Icon(canvas, failed ? SHELL_ICON_OFFLINE : (connected ? SHELL_ICON_ONLINE : SHELL_ICON_LOCK), middle, y + 101.0f, 36.0f, route);
	canvas.Text(middle, y + 154.0f, "EPIC", SHELL_FONT_MONO, 23.0f, route, SHELL_ALIGN_CENTER, 0.15f);
	for (int i = 0; i < 2; ++i) {
		bool const host = i == 0;
		bool const local = host == PrivateHost;
		bool const vacant = !local && open;
		unsigned const ink = local ? Shell_Highlight(canvas) : (vacant ? SHELL_MUTED : SHELL_WHITE);
		float const left = x + i * (seat + 300.0f);
		Motion_Panel(left, y, seat, 202.0f);
		Shell_Quiet_Ground(canvas, left, y, seat, 202.0f);
		canvas.Fill(left, y, 6.0f, 202.0f, ink);
		Icon(canvas, host ? SHELL_ICON_HOST : (vacant ? SHELL_ICON_WAITING : SHELL_ICON_PERSON), left + 80.0f, y + 101.0f, 42.0f, ink);
		char const * const role = host ? (local ? "HOST  " SHELL_DOT "  YOU" : "HOST") : (local ? "GUEST  " SHELL_DOT "  YOU" : "GUEST");
		canvas.Text(left + 164.0f, y + 48.0f, role, SHELL_FONT_MONO, 24.0f, ink, SHELL_ALIGN_LEFT, 0.12f);
		char const * const name = local ? (Profiles.Name().empty() ? "You" : Profiles.Name().c_str())
			: (vacant ? "Open seat" : (phase == Phase::APPROVAL ? "Request pending" : "Friend"));
		Fit_Line(canvas, left + 164.0f, y + 94.0f, seat - 200.0f, name, SHELL_FONT_BODY_BOLD, 42.0f, SHELL_WHITE);
	}
}


void P2PScreenClass::Render_Private(ShellCanvasClass & canvas, float x, float y, float w)
{
	using Phase = P2P::PrivatePhase;
	if (!PrivateLink && !DiscordLaunch) return(Render_Entry(canvas, x, y, w));
	if (ShowingFriends) return(Render_Friends(canvas, x, y, w));

	Phase const phase = PrivateLink ? PrivateLink->Phase() : Phase::IDLE;
	Render_Seats(canvas, x, y, w, phase);
	y += 250.0f;
	auto const body = Navigation_Region();
	Motion_Panel(x, y, w, body.Y + body.H - y);
	if (!PrivateLink) {
		if (!Typed.empty()) {
			Icon(canvas, SHELL_ICON_PERSON, x + 36.0f, y + 97.0f, 32.0f, SHELL_BLUE);
			Fit_Line(canvas, x + 114.0f, y + 48.0f, w - 114.0f, "Discord invitation", SHELL_FONT_BODY_BOLD, 36.0f, SHELL_WHITE);
			Fit_Line(canvas, x + 114.0f, y + 112.0f, w - 114.0f, "Joining signs you in to Epic and shares your player ID with the host.", SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
			Button(canvas, x + 114.0f, y + 248.0f, 620.0f, 104.0f, "REQUEST TO JOIN", HIT_ACTION, DO_PRIVATE_JOIN, true);
		}
		return;
	}

	bool const failed = phase == Phase::FAILED;
	bool const connected = phase == Phase::CONNECTED;
	unsigned const ink = failed ? SHELL_RED : (connected ? SHELL_GREEN : SHELL_WHITE);
	int const icon = failed ? SHELL_ICON_OFFLINE : (connected ? SHELL_ICON_ONLINE : (phase == Phase::APPROVAL ? SHELL_ICON_PERSON : SHELL_ICON_BUSY));
	Icon(canvas, icon, x + 28.0f, y + 24.0f, 26.0f, ink);
	Fit_Line(canvas, x + 90.0f, y, w - 92.0f, Private_Phase_Text(*PrivateLink), SHELL_FONT_BODY_BOLD, 36.0f, ink);
	y += 100.0f;
	if (phase == Phase::WAITING) {
		Render_Invite_Box(canvas, x, y, w - 300.0f, PrivateLink->Invite().c_str(), false);
		Button(canvas, x + w - 276.0f, y + 32.0f, 276.0f, 80.0f, "COPY", HIT_ACTION, DO_COPY, true, !PrivateLink->Invite().empty());
		Render_Discord(canvas, x, y + 148.0f, w);
	} else if (phase == Phase::ASKING || phase == Phase::APPROVAL) {
		bool const host = phase == Phase::APPROVAL;
		Fit_Line(canvas, x, y, w, host ? "Ask your friend for their check code. Accept only if all eight characters match."
			: "Send this check code to the host in a trusted chat.", SHELL_FONT_BODY, 31.0f, SHELL_SOFT);
		std::string const & code = PrivateLink->Confirmation();
		for (int i = 0; i < 8 && i < (int)code.size(); ++i) {
			float const left = x + w * 0.5f - 552.0f + 134.0f * i + (i >= 4 ? 48.0f : 0.0f);
			Shell_Quiet_Ground(canvas, left, y + 105.0f, 118.0f, 150.0f);
			char const digit[] = {code[i], '\0'};
			canvas.Text(left + 59.0f, y + 133.0f, digit, SHELL_FONT_MONO, 74.0f, Shell_Highlight(canvas), SHELL_ALIGN_CENTER);
		}
		if (host) {
			// Approval stays below every action on the waiting and Discord screens.
			Button(canvas, x + w - 1112.0f, y + 440.0f, 410.0f, 96.0f, "DECLINE", HIT_ACTION, DO_PRIVATE_DECLINE, false);
			Button(canvas, x + w - 678.0f, y + 440.0f, 678.0f, 96.0f, "CODES MATCH - ACCEPT", HIT_ACTION, DO_PRIVATE_ACCEPT, true, code.size() == 8);
		}
	} else if (connected) {
		Render_Routes(canvas, x, y - 30.0f, w);
	}
}


void P2PScreenClass::Render(ShellCanvasClass & canvas)
{
	DrawnFriends = {};
	float const w = Box_Width();
	float const h = Box_Height();
	Panel(canvas, 0.0f, 0.0f, w, h);
	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
	canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
	float const x = 60.0f;
	float const cw = w - 120.0f;
	bool const running = Link_Running();

	Panel_Head(canvas, 0, 0, w, "P2P", "EPIC PRIVATE GAME", trim);
	if (!RelayInstalled) {
		Motion_Panel(x, 92, cw, 144);
		Icon(canvas, SHELL_ICON_WARNING, x + 42, 164, 34, SHELL_AMBER);
		Fit_Line(canvas, x + 108, 144, cw - 108, "Both players need Epic\\epicrelay.exe to play over Epic.", SHELL_FONT_BODY, 32, SHELL_WHITE);
		Button(canvas, 80.0f, h - 152, 440, 104, "BACK", HIT_FOOT, FOOT_BACK, false);
		return;
	}
	canvas.Text(x + cw, 24, "TWO PLAYERS", SHELL_FONT_MONO, 24, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.1f);
	Render_Private(canvas, x, 132, cw);

	float const foot_y = h - 48.0f - 104.0f;
	Shell_Row_Rule(canvas, x, foot_y - 28.0f, cw);
	if (!Message.empty()) {
		Fit_Line(canvas, x, foot_y - 86.0f, cw, Message.c_str(), SHELL_FONT_BODY, 28.0f, MessageBad ? SHELL_RED : SHELL_GREEN);
	}
	float const bw = 440.0f;
	if (!PrivateLink) {
		Fit_Line(canvas, x + cw, foot_y + 8, cw - bw - 48, "Epic and invite servers see your IP address.",
			SHELL_FONT_BODY, 27, SHELL_SOFT, SHELL_ALIGN_RIGHT);
		Fit_Line(canvas, x + cw, foot_y + 54, cw - bw - 48, "The other player receives your persistent Epic ID.",
			SHELL_FONT_BODY, 27, SHELL_SOFT, SHELL_ALIGN_RIGHT);
	}
	Button(canvas, 80.0f, foot_y, bw, 104, running ? "LEAVE" : "BACK", HIT_FOOT, PrivateLink ? FOOT_STOP : FOOT_BACK, false);
}


int P2PScreenClass::Click(int id, int arg, int direction)
{
	switch (id) {
		case HIT_DISCORD:
		case HIT_SEND:
			if (direction > 0) Discord_Click(id, arg);
			return(-1);

		case HIT_ACTION:
			switch (arg) {
				case DO_COPY:
					if (PrivateLink != nullptr && PrivateLink->Phase() == P2P::PrivatePhase::WAITING) {
						bool const copied = Shell_Copy_Invite(PrivateLink->Invite());
						Say(copied ? "Friend code copied." : "Could not copy to the clipboard.", !copied);
					} else {
						Say("Could not copy to the clipboard.", true);
					}
					break;
				case DO_PASTE:
					if (!Text_Active()) break;
					Typed = Clean_Invite(Shell_Paste_Invite());
					FieldError = Typed.empty() ? "No code on the clipboard." : "";
					Say("", false);
					break;
				case DO_REVIEW_DISCORD:
					if (direction > 0) Review_Discord();
					break;
				case DO_USE_RELAY:
					if (direction <= 0 || !PrivateLink || PrivateLink->Phase() != P2P::PrivatePhase::CONNECTED) break;
					if (CnCNetRelayType const * const relay = Best_Relay()) {
						CnCNet_Choose_Relay(*relay);
						Say("Your CnCNet rooms now use " + relay->Name + ".", false);
					}
					break;
				case DO_OPEN_ROOM:
					if (direction > 0 && PrivateHost && !Room && PrivateLink && PrivateLink->Phase() == P2P::PrivatePhase::CONNECTED) Open_Room();
					break;
				case DO_PRIVATE_HOST:
				case DO_DISCORD_HOST:
				case DO_PRIVATE_JOIN:
					if (direction > 0) Start_Private(arg != DO_PRIVATE_JOIN, arg == DO_DISCORD_HOST);
					break;
				case DO_PRIVATE_ACCEPT:
				case DO_PRIVATE_DECLINE:
					if (direction <= 0 || PrivateLink == nullptr || PrivateLink->Phase() != P2P::PrivatePhase::APPROVAL) break;
					if (arg == DO_PRIVATE_DECLINE) {
						Stop();
						Say("Request declined. Create a new lobby to try again.", false);
					} else if (PrivateLink->Confirmation().size() == 8 && !PrivateLink->Accept()) {
						Say(PrivateLink->Error_Text(), true);
					}
					break;
			}
			return(-1);

		case HIT_FOOT:
			switch (arg) {
				case FOOT_BACK:
					return(0);
				case FOOT_STOP:
					if (DiscordLaunch) return(0);
					Stop();
					Say("", false);
					return(-1);
			}
			return(-1);
	}
	return(-1);
}


int P2PScreenClass::Key(int code, int key)
{
	if (code == VK_ESCAPE) {
		if (ShowingFriends) {
			ShowingFriends = false;
			return(-1);
		}
		if (PrivateLink) return(Click(HIT_FOOT, FOOT_STOP, 1));
		return(0);
	}
	if (!Text_Active()) {
		return(-1);
	}
	if (code == 'V' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
		Shell_Play_Sound(SHELL_SFX_SELECT);
		return(Click(HIT_ACTION, DO_PASTE, 0));
	}
	switch (code) {
		case VK_RETURN:
			return(Click(HIT_ACTION, DO_PRIVATE_JOIN, 1));
		case VK_BACK:
			if (!Typed.empty()) Typed.pop_back();
			FieldError.clear();
			Say("", false);
			return(-1);
	}
	char const ch = Keyboard->To_ASCII((KeyNumType)key);
	if ((std::isalnum((unsigned char)ch) || ch == '-' || ch == '_') && Typed.size() < INVITE_TYPED_MAX) {
		Typed.push_back(ch);
		FieldError.clear();
		Say("", false);
	}
	return(-1);
}


void P2PScreenClass::Wheel(int id, int, int steps)
{
	if (!ShowingFriends || (id != HIT_FRIENDS && id != HIT_SEND)) return;
	FirstFriend = std::clamp(FirstFriend - steps, 0, std::max(0, (int)DiscordSocial::Friends().size() - FRIEND_ROWS));
}


bool P2PScreenClass::Tick(DWORD now)
{
	std::string shown;
	bool discord_changed = false;
	if (Text_Active() && Discord_Invites_Enabled()) {
		Discord_Pump();
		auto const & joiner = Discord_Joiner();
		auto const stage = joiner.Is_CnCNet() ? DiscordJoin::JoinStage::None : joiner.Stage();
		discord_changed = stage != ShownStage || (stage == DiscordJoin::JoinStage::Invitation && joiner.Invite_Key() != ShownKey);
	}
	if (PrivateLink != nullptr) {
		PrivateLink->Tick();
		P2P::PrivatePhase const phase = PrivateLink->Phase();
		if (Sharing && (phase != P2P::PrivatePhase::WAITING || !Discord_Invites_Enabled())) {
			Withdraw_Discord();
			discord_changed = true;
		}
		if (Sharing) {
			Discord_Pump();
			DiscordJoin::RequestBook::RequestType front;
			Discord_Requests().Front(front);
			discord_changed = !ShowingFriends && (front.UserId != ShownRequest.UserId
				|| front.At != ShownRequest.At || front.InviteKey != ShownRequest.InviteKey);
			if (ShowingFriends && (DiscordSocial::Consume_Auth_Dirty() || DiscordSocial::Consume_Friends_Dirty())) discord_changed = true;
			if (SendDeadline && !DiscordSocial::Last_Notice().empty()) {
				SendDeadline = 0;
				Say(DiscordSocial::Last_Notice(), DiscordSocial::Last_Notice() != "Discord invite sent");
				discord_changed = true;
			} else if (SendDeadline && GetTickCount64() >= SendDeadline) {
				SendDeadline = 0;
				Say("Discord did not confirm delivery. Check with your friend before trying again.", true);
				discord_changed = true;
			}
		}
		if (phase != SeenPrivate) {
			Say("", false);
			if (phase == P2P::PrivatePhase::CONNECTED) CnCNet_Survey_Relays();
			if (phase == P2P::PrivatePhase::WAITING && ShareWhenReady) {
				ShareWhenReady = false;
				Share_Discord(true);
			} else if (phase == P2P::PrivatePhase::CONNECTED || phase == P2P::PrivatePhase::APPROVAL) {
				Shell_Play_Sound(SHELL_SFX_BEACON);
			} else if (phase == P2P::PrivatePhase::FAILED) {
				Shell_Play_Sound(SHELL_SFX_ALERT);
				if (!PrivateHost && !DiscordLaunch) {
					std::string const error = PrivateLink->Error_Text();
					Stop();
					FieldError = error;
					return(true);
				}
			}
			SeenPrivate = phase;
		}
		if (phase == P2P::PrivatePhase::ROOM && Room) {
			Room->Take(std::move(PrivateLink));
			EpicRoom = std::move(Room);
			return(true);
		}
		if (phase == P2P::PrivatePhase::CONNECTED && !PrivateHost && !Room && !PrivateLink->Room_Key().empty()) {
			Open_Room();
			if (!PrivateLink) return(true);
		}
		shown += "private/" + std::to_string((int)phase);
		if (phase == P2P::PrivatePhase::CONNECTED) {
			Compare_Relays();
			shown += "/" + std::to_string(PrivateLink->Round_Trip()) + "/" + std::to_string(Surveyed + Compared * 2 + (Room ? 4 : 0));
			for (auto const & route : Routes) shown += "/" + std::to_string(route.Total());
		}
	}
	bool changed = discord_changed || shown != Shown;
	Shown = shown;

	// The caret blinks in the invite field, and the ellipses of running steps stay fresh.
	bool const caret = (now / 500) % 2 == 0;
	if (caret != Caret) {
		Caret = caret;
		changed = changed || Text_Active() || Link_Running();
	}
	return(changed);
}

}


int Shell_P2P_Screen(bool from_discord)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		if (from_discord) Discord_Joiner().Take_Private_Invite(GetTickCount64());
		return(-1);
	}
	P2PScreenClass screen(from_discord);
	return(screen.Run());
}


void Shell_P2P_Holo_Shoot(void (*shoot)(void *, char const *), void * context)
{
	P2PScreenClass screen(false);
	screen.Begin();
	screen.Shot_Modal_Frame();
	shoot(context, "mp_peer");
	screen.Shot_Key('X');
	screen.Shot_Modal_Frame();
	shoot(context, "mp_error");
	screen.End();
}
