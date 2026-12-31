#include "account.h"

#include <eos_common.h>

namespace {

constexpr std::uint64_t RENEW_EVERY = 30'000;

}


void AccountLoginClass::Start_Account(void)
{
	if (!Auth) return(Start_Login());
	// A player who asks to sign in may want another account than the remembered one.
	if (Ask == AskType::ALWAYS) return(Open_Portal());
	Authorize(EOS_ELoginCredentialType::EOS_LCT_PersistentAuth);
}


void AccountLoginClass::Forget_Account(void)
{
	if (!Auth) return(Forgotten());
	EOS_Auth_DeletePersistentAuthOptions options{EOS_AUTH_DELETEPERSISTENTAUTH_API_LATEST, nullptr};
	EOS_Auth_DeletePersistentAuth(Auth, &options, this, Deleted_Token);
}


void EOS_CALL AccountLoginClass::Deleted_Token(EOS_Auth_DeletePersistentAuthCallbackInfo const * info)
{
	auto & link = *static_cast<AccountLoginClass *>(info->ClientData);
	if (link.Running() && EOS_EResult_IsOperationComplete(info->ResultCode)) link.Forgotten();
}


void AccountLoginClass::Open_Portal(void)
{
	Asked = true;
	Asking();
	if (Running()) Authorize(EOS_ELoginCredentialType::EOS_LCT_AccountPortal);
}


void AccountLoginClass::Authorize(EOS_ELoginCredentialType type)
{
	EOS_Auth_Credentials credentials{};
	credentials.ApiVersion = EOS_AUTH_CREDENTIALS_API_LATEST;
	credentials.Type = type;
	auto const scope = EOS_EAuthScopeFlags::EOS_AS_BasicProfile | EOS_EAuthScopeFlags::EOS_AS_FriendsList
		| EOS_EAuthScopeFlags::EOS_AS_Presence | EOS_EAuthScopeFlags::EOS_AS_Country;
	EOS_Auth_LoginOptions options{EOS_AUTH_LOGIN_API_LATEST, &credentials, scope};
	EOS_Auth_Login(Auth, &options, this, Authorized);
}


// A link made before Epic sign-in existed still works from this PC.
void AccountLoginClass::Without_Account(EOS_EResult result)
{
	if (Ask == AskType::NEVER && !Friends) return(Start_Login());
	Refused("ERROR SIGNIN " + std::string(EOS_EResult_ToString(result)));
}


// Signs the account's player in to this game.
EOS_EResult AccountLoginClass::Enter(EOS_Connect_OnLoginCallback done)
{
	EOS_Auth_CopyIdTokenOptions copy{EOS_AUTH_COPYIDTOKEN_API_LATEST, Epic};
	EOS_Auth_IdToken * token = nullptr;
	EOS_EResult const result = EOS_Auth_CopyIdToken(Auth, &copy, &token);
	if (result != EOS_EResult::EOS_Success) return(result);
	EOS_Connect_Credentials credentials{EOS_CONNECT_CREDENTIALS_API_LATEST, token->JsonWebToken, EOS_EExternalCredentialType::EOS_ECT_EPIC_ID_TOKEN};
	EOS_Connect_LoginOptions options{EOS_CONNECT_LOGIN_API_LATEST, &credentials, nullptr};
	EOS_Connect_Login(Connect, &options, this, done);
	EOS_Auth_IdToken_Release(token);
	return(result);
}


void EOS_CALL AccountLoginClass::Authorized(EOS_Auth_LoginCallbackInfo const * info)
{
	auto & link = *static_cast<AccountLoginClass *>(info->ClientData);
	if (!link.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	EOS_EResult result = info->ResultCode;
	if (result == EOS_EResult::EOS_Success) {
		link.Epic = info->LocalUserId;
		result = link.Enter(Entered);
	}
	if (result == EOS_EResult::EOS_Success) return;
	if (link.Ask == AskType::NEVER || link.Asked) return(link.Without_Account(result));
	link.Open_Portal();
}


void AccountLoginClass::Renew_Login(void)
{
	if (!Auth) return(Start_Login());
	RenewAt = 0;
}


void AccountLoginClass::Keep_Login(std::uint64_t now)
{
	if (now < RenewAt) return;
	RenewAt = now + RENEW_EVERY;
	Enter(Renewed);
}


void EOS_CALL AccountLoginClass::Renewed(EOS_Connect_LoginCallbackInfo const * info)
{
	if (info->ResultCode == EOS_EResult::EOS_Success) static_cast<AccountLoginClass *>(info->ClientData)->RenewAt = UINT64_MAX;
}


void EOS_CALL AccountLoginClass::Entered(EOS_Connect_LoginCallbackInfo const * info)
{
	auto & link = *static_cast<AccountLoginClass *>(info->ClientData);
	if (!link.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode == EOS_EResult::EOS_Success) {
		link.Account = true;
		return(link.Complete(info->LocalUserId));
	}
	if (info->ResultCode == EOS_EResult::EOS_InvalidUser && info->ContinuanceToken) {
		// Joining the account to this device's player keeps a backup made before.
		if (link.Ask != AskType::NEVER) {
			link.Unlinked = info->ContinuanceToken;
			return(link.Start_Login());
		}
	}
	link.Without_Account(info->ResultCode);
}


void AccountLoginClass::Logged_In(std::string const & name)
{
	if (!Local || !Unlinked) return(Signed_In(name, Account));
	EOS_Connect_LinkAccountOptions options{EOS_CONNECT_LINKACCOUNT_API_LATEST, Local, Unlinked};
	Unlinked = nullptr;
	Name = name;
	EOS_Connect_LinkAccount(Connect, &options, this, Linked);
}


void EOS_CALL AccountLoginClass::Linked(EOS_Connect_LinkAccountCallbackInfo const * info)
{
	auto & link = *static_cast<AccountLoginClass *>(info->ClientData);
	if (!link.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode != EOS_EResult::EOS_Success || info->LocalUserId != link.Local) {
		return(link.Refused("ERROR LINK " + std::string(EOS_EResult_ToString(info->ResultCode))));
	}
	link.Signed_In(link.Name, true);
}
