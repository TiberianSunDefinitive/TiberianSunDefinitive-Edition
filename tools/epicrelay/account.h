// Signs a helper in with an Epic account, for backups reached from another PC, for friends and for the list of games.

#pragma once

#include "device.h"

#include <eos_auth.h>

#include <cstdint>


// Whether the player may be sent to a browser: never, when nothing is remembered, or in any case.
enum class AskType {NEVER, IF_NEEDED, ALWAYS};


class AccountLoginClass : public DeviceLoginClass
{
	protected:
		// Without an auth interface only the device signs in.
		AccountLoginClass(EOS_HConnect connect, EOS_HAuth auth, AskType ask) : DeviceLoginClass(connect), Auth(auth), Ask(ask) {}
		// Asks for the friends list too, and never settles for the device alone.
		struct WithFriends {};
		AccountLoginClass(EOS_HConnect connect, EOS_HAuth auth, AskType ask, WithFriends) :
			DeviceLoginClass(connect), Auth(auth), Ask(ask), Friends(true) {}
		~AccountLoginClass(void) = default;

		void Start_Account(void);
		// For a sign-in that is about to end. Keep_Login asks for a new one until it comes, and never ends the helper.
		void Renew_Login(void);
		void Keep_Login(std::uint64_t now);
		// Drops the remembered account. Forgotten follows.
		void Forget_Account(void);
		EOS_HAuth const Auth;
		EOS_EpicAccountId Epic = nullptr;

	private:
		void Without_Account(EOS_EResult result);
		void Authorize(EOS_ELoginCredentialType type);
		EOS_EResult Enter(EOS_Connect_OnLoginCallback done);
		void Open_Portal(void);
		void Logged_In(std::string const & name) override;
		static void EOS_CALL Authorized(EOS_Auth_LoginCallbackInfo const * info);
		static void EOS_CALL Entered(EOS_Connect_LoginCallbackInfo const * info);
		static void EOS_CALL Renewed(EOS_Connect_LoginCallbackInfo const * info);
		static void EOS_CALL Deleted_Token(EOS_Auth_DeletePersistentAuthCallbackInfo const * info);
		static void EOS_CALL Linked(EOS_Connect_LinkAccountCallbackInfo const * info);

		// The player is being asked to sign in, which can take minutes.
		virtual void Asking(void) = 0;
		virtual void Signed_In(std::string const & name, bool account) = 0;
		virtual void Forgotten(void) = 0;
		virtual void Refused(std::string const & error) = 0;

		AskType const Ask;
		bool const Friends = false;
		bool Asked = false;
		bool Account = false;
		std::string Name;
		std::uint64_t RenewAt = UINT64_MAX;
		EOS_ContinuanceToken Unlinked = nullptr;	// The Epic account, while no player of this game owns it.
};
