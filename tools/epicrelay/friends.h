// Epic friends and the CnCNet room invitations sent between them.

#pragma once

#include "account.h"
#include "friendlist.h"

#include <eos_custominvites.h>
#include <eos_presence.h>

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>


class FriendsClass final : public AccountLoginClass
{
	public:
		using WriteType = bool (*)(std::string_view);
		struct ServicesType
		{
			EOS_HFriends Friends;
			EOS_HUserInfo Users;
			EOS_HCustomInvites Invites;
			EOS_HPresence Presence = nullptr;
		};

		FriendsClass(EOS_HConnect connect, EOS_HAuth auth, ServicesType const & services, WriteType write, AskType ask);
		~FriendsClass(void);
		void Start(std::uint64_t now);
		void Tick(std::uint64_t now);
		void Feed(std::string_view bytes);
		bool Running(void) const override {return(State != Phase::STOPPED && State != Phase::FAILED);}
		bool Failed(void) const {return(State == Phase::FAILED);}

	private:
		enum class Phase {LOGIN, READY, STOPPED, FAILED};

		struct FriendType : FriendListClass::FriendType
		{
			std::string Name;
			bool Online = false;
			std::string Status;
		};

		// One received invitation at a time; the player answers it in the game.
		struct OfferType
		{
			EOS_ProductUserId Sender = nullptr;
			std::string Id;
			std::string Ticket;
			std::uint64_t Expires = 0;
			unsigned Number = 0;
			bool Shown = false;
			bool Looked = false;		// The list was read again for an unknown sender.
		};

		void Asking(void) override;
		void Signed_In(std::string const & name, bool account) override;
		void Forgotten(void) override {}
		void Refused(std::string const & error) override {Fail(error);}
		void Fail(std::string_view message);
		void Say(std::string_view message);
		void Command(std::string_view line);
		void Read_List(void);
		void Listed(EOS_EResult result);
		void Name_Next(void);
		bool Read_Name(FriendType & entry);
		void Presence_Next(void);
		bool Read_Presence(FriendType & entry);
		void Publish_List(void);
		void Invite(std::string_view id, std::string_view ticket);
		void Review_Offer(void);
		bool Finish_Offer(bool accept);
		void Withdraw_Offer(void);

		static void EOS_CALL Named(EOS_UserInfo_QueryUserInfoCallbackInfo const * info);
		static void EOS_CALL Presence_Queried(EOS_Presence_QueryPresenceCallbackInfo const * info);
		static void EOS_CALL Presence_Changed(EOS_Presence_PresenceChangedCallbackInfo const * info);
		static void EOS_CALL Sent(EOS_CustomInvites_SendCustomInviteCallbackInfo const * info);
		static void EOS_CALL Received(EOS_CustomInvites_OnCustomInviteReceivedCallbackInfo const * info);

		ServicesType const Services;
		FriendListClass Friends;
		WriteType const Write;
		Phase State = Phase::LOGIN;
		std::uint64_t Now = 0;
		std::uint64_t Deadline = 0;
		std::string Input;
		EOS_NotificationId Arrivals = EOS_INVALID_NOTIFICATIONID;
		EOS_NotificationId OnPresence = EOS_INVALID_NOTIFICATIONID;

		std::vector<FriendType> List;
		std::vector<FriendType> Loading;	// Replaces List once complete.
		std::set<EOS_EpicAccountId> PresenceKnown;
		std::string Published;
		std::size_t Next = 0;
		std::size_t Naming = 0;
		std::size_t PresenceNext = 0;
		std::size_t PresenceQueries = 0;
		bool Reading = false;
		EOS_ProductUserId Recipient = nullptr;	// Set while an invitation is being sent.
		OfferType Offer;
		unsigned Offers = 0;
};
