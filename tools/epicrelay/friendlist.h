// The friends of an Epic account who have signed in to this game, for invitations and for the list of games.

#pragma once

#include <eos_connect.h>
#include <eos_friends.h>
#include <eos_userinfo.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class FriendListClass
{
	public:
		struct FriendType
		{
			EOS_EpicAccountId Account = nullptr;
			std::string Id;
			EOS_ProductUserId Player = nullptr;
		};

		// Done hears how each reading went. After a failed one the list is still the one before.
		FriendListClass(EOS_HConnect connect, EOS_HFriends friends, std::function<void(EOS_EResult)> done) :
			Connect(connect), Friends(friends), Done(std::move(done)) {}
		~FriendListClass(void);
		FriendListClass(FriendListClass const &) = delete;
		FriendListClass & operator=(FriendListClass const &) = delete;

		bool Start(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t now);
		// The list is due after a change at Epic, and now and then, as a friend may start playing.
		bool Is_Due(std::uint64_t now) const {return(!Reading && now >= ReadAt);}
		void Read(std::uint64_t now);

		bool Is_Known(void) const {return(Known);}	// Epic has given the account's friends, and keeps them up to date.
		bool Is_Friend(EOS_EpicAccountId account) const;
		std::vector<FriendType> const & Players(void) const {return(List);}

	private:
		void Collect(void);
		void Map_Next(void);
		void Finish(EOS_EResult result);

		static void EOS_CALL Listed(EOS_Friends_QueryFriendsCallbackInfo const * info);
		static void EOS_CALL Updated(EOS_Friends_OnFriendsUpdateInfo const * info);
		static void EOS_CALL Mapped(EOS_Connect_QueryExternalAccountMappingsCallbackInfo const * info);

		EOS_HConnect const Connect;
		EOS_HFriends const Friends;
		std::function<void(EOS_EResult)> const Done;
		EOS_ProductUserId Local = nullptr;
		EOS_EpicAccountId Epic = nullptr;
		EOS_NotificationId Changes = EOS_INVALID_NOTIFICATIONID;
		std::vector<FriendType> List;
		std::vector<FriendType> Loading;	// Replaces List once complete.
		std::size_t Next = 0;
		std::uint64_t ReadAt = 0;
		bool Reading = false;
		bool Known = false;
};

// The name and country of an account that EOS_UserInfo_QueryUserInfo has brought, or nothing.
std::string Display_Name(EOS_HUserInfo users, EOS_EpicAccountId epic, EOS_EpicAccountId account);
std::string User_Country(EOS_HUserInfo users, EOS_EpicAccountId epic, EOS_EpicAccountId account);
std::string Country_Region(std::string_view country);
bool Valid_Region(std::string_view region);
std::string To_Hex(std::string_view text);
