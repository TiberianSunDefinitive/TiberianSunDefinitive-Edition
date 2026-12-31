// The games of other players at Epic, and the one this player is in. Epic keeps the list and who is in which game.

#pragma once

#include "friendlist.h"
#include "relay.h"

#include <eos_lobby.h>
#include <eos_presence.h>

#include <deque>
#include <list>
#include <map>
#include <memory>
#include <set>

class LobbyClass final : public LobbyInterface
{
	public:
		struct ServicesType
		{
			EOS_HConnect Connect;
			EOS_HLobby Lobby;
			EOS_HFriends Friends;
			EOS_HUserInfo Users;
			EOS_HPresence Presence = nullptr;
		};

		LobbyClass(ServicesType const & services, RelayClass::WriteType write);
		~LobbyClass(void);
		LobbyClass(LobbyClass const &) = delete;
		LobbyClass & operator=(LobbyClass const &) = delete;

		bool Begin(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t now) override;
		void Tick(std::uint64_t now) override;
		bool Command(std::string_view line) override;
		void Leave(void) override;
		void End(std::uint64_t at) override;
		// Epic has confirmed that the player is in no game any more.
		bool Is_Out(void) const;

	private:
		enum class StepType {WAITING, ENTERING, INSIDE, LEAVING, OUTSIDE};

		// What a search has found. Joining needs its handles, which go with the last one who uses the list.
		struct ListType
		{
			struct GameType
			{
				std::string Owner;
				EOS_HLobbyDetails Details;
			};

			ListType(void) = default;
			~ListType(void);
			ListType(ListType const &) = delete;
			ListType & operator=(ListType const &) = delete;

			EOS_HLobbySearch Search = nullptr;
			std::map<std::string, GameType, std::less<>> Games;
		};

		struct MemberType
		{
			EOS_ProductUserId Player = nullptr;
			std::string Id;
			std::string Key;			// Empty until he has stored it at Epic. The game does not know him before.
			EOS_EpicAccountId Account = nullptr;
			std::string Name;
			int NameTries = 0;			// How often his name may still be asked for.
			std::uint64_t NameAt = 0;
			bool Out = false;			// The host wants him out.
			std::uint64_t Since = 0;	// When he came, or was last put out.
		};

		// One game from the wish to be in it until Epic has confirmed that the player is out. Epic's answers name the stay they
		// are for, so one that comes late finds that it is not the current one any more.
		struct StayType
		{
			LobbyClass & Self;
			std::string Key;
			StepType Step = StepType::WAITING;
			bool Hosting = false;
			std::string Id;
			std::string Owner;
			std::uint32_t Seats = 0;
			std::string Text;
			std::shared_ptr<ListType const> List;	// Where a game to join comes from.
			std::vector<MemberType> Members;
			bool Fresh = true;			// There is something to store at Epic: a player's own key, and the owner's news.
			bool Storing = false;
			bool Keyed = false;			// The player's own key is stored.
			std::uint64_t NextTry = 0;	// For storing and leaving, and while waiting the end of it.
		};

		void Say(std::string_view line);
		std::uint64_t Retry_At(EOS_EResult result) const;

		void Search(void);
		void Finish_Search(EOS_EResult result);
		bool List_Game(ListType & list, EOS_HLobbyDetails details);
		bool Is_Friend(EOS_ProductUserId player) const;
		bool Has_Friend_In_Lobby(std::string_view id) const;
		void On_Friends(EOS_EResult result);
		void Query_Presence(void);
		bool Read_Friend_Presence(EOS_EpicAccountId account);
		void Want_Presence(std::string rich, std::string lobby);
		void Push_Presence(void);

		bool Host(std::string_view line);
		bool Join(std::string_view line);
		bool Tell(std::string_view line);
		void Kick(std::string_view id);
		StayType & New_Stay(std::string_view key);
		void Enter(StayType & stay);
		void Store(StayType & stay);
		void Compare(StayType & stay);
		void Go_Out(void);
		void Leave_Epic(StayType & stay);
		void Close(std::string_view why);

		void Ask_Names(void);
		void Ask_Name(EOS_EpicAccountId account);

		static void EOS_CALL Found(EOS_LobbySearch_FindCallbackInfo const * info);
		template <typename Info> static void EOS_CALL Entered(Info const * info);
		template <typename Info> static void EOS_CALL Left(Info const * info);
		static void EOS_CALL Stored(EOS_Lobby_UpdateLobbyCallbackInfo const * info);
		static void EOS_CALL Kicked(EOS_Lobby_KickMemberCallbackInfo const *) {}
		static void EOS_CALL Changed(EOS_Lobby_LobbyMemberUpdateReceivedCallbackInfo const * info);
		static void EOS_CALL Moved(EOS_Lobby_LobbyMemberStatusReceivedCallbackInfo const * info);
		static void EOS_CALL Mapped(EOS_Connect_QueryProductUserIdMappingsCallbackInfo const * info);
		static void EOS_CALL Named(EOS_UserInfo_QueryUserInfoCallbackInfo const * info);
		static void EOS_CALL Presence_Queried(EOS_Presence_QueryPresenceCallbackInfo const * info);
		static void EOS_CALL Presence_Changed(EOS_Presence_PresenceChangedCallbackInfo const * info);
		static void EOS_CALL Presence_Set(EOS_Presence_SetPresenceCallbackInfo const * info);

		ServicesType const Services;
		FriendListClass Friends;
		RelayClass::WriteType const Write;
		MemberType Me;
		std::string Region;
		EOS_NotificationId OnChanged = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnMoved = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnPresence = EOS_INVALID_NOTIFICATIONID;
		std::uint64_t Now = 0;
		bool Silent = false;
		std::uint64_t EndAt = 0;		// When a silent lobby leaves its game.

		bool Asked = false;				// For the list, and not yet answered.
		std::shared_ptr<ListType> Searching;
		std::shared_ptr<ListType const> List = std::make_shared<ListType>();
		std::uint64_t NextSearch = 0;
		std::uint64_t FriendsBy = 0;	// The first search waits until then for the player's friends.

		std::map<EOS_EpicAccountId, std::string> FriendLobbies;
		std::set<EOS_EpicAccountId> PresenceKnown;
		std::deque<EOS_EpicAccountId> PresenceQueue;
		std::size_t PresenceQueries = 0;
		std::string WantedRich;
		std::string WantedLobby;
		std::string ShownRich;
		std::string ShownLobby;
		std::string PendingRich;
		std::string PendingLobby;
		bool PresenceSent = false;
		bool PresenceBusy = false;
		std::uint64_t PresenceAt = 0;

		std::list<StayType> Stays;
		StayType * Current = nullptr;
		std::uint64_t CompareAt = 0;
};
