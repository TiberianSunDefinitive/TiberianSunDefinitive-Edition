#include "device.h"


bool DeviceLoginClass::Normalize_Id(std::string & text)
{
	if (text.size() != 32 || text.find_first_not_of('0') == std::string::npos) return(false);
	for (char & ch : text) {
		if (ch >= 'A' && ch <= 'F') ch = static_cast<char>(ch - 'A' + 'a');
		if (!(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'f')) return(false);
	}
	return(true);
}


std::string Id_Text(EOS_ProductUserId id)
{
	char buffer[EOS_PRODUCTUSERID_MAX_LENGTH + 1]{};
	int32_t length = sizeof(buffer);
	if (!id || EOS_ProductUserId_ToString(id, buffer, &length) != EOS_EResult::EOS_Success) return(std::string());
	std::string text = buffer;
	return(DeviceLoginClass::Normalize_Id(text) ? text : std::string());
}


void DeviceLoginClass::Start_Login(void)
{
	EOS_Connect_CreateDeviceIdOptions device{EOS_CONNECT_CREATEDEVICEID_API_LATEST, "Windows"};
	EOS_Connect_CreateDeviceId(Connect, &device, this, Device);
}


void EOS_CALL DeviceLoginClass::Device(EOS_Connect_CreateDeviceIdCallbackInfo const * info)
{
	auto & link = *static_cast<DeviceLoginClass *>(info->ClientData);
	if (!link.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode != EOS_EResult::EOS_Success && info->ResultCode != EOS_EResult::EOS_DuplicateNotAllowed) {
		link.Complete(nullptr);
		return;
	}
	EOS_Connect_Credentials credentials{};
	credentials.ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST;
	credentials.Type = EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN;
	EOS_Connect_UserLoginInfo user{};
	user.ApiVersion = EOS_CONNECT_USERLOGININFO_API_LATEST;
	user.DisplayName = "Player";
	EOS_Connect_LoginOptions options{EOS_CONNECT_LOGIN_API_LATEST, &credentials, &user};
	EOS_Connect_Login(link.Connect, &options, &link, Login);
}


void EOS_CALL DeviceLoginClass::Login(EOS_Connect_LoginCallbackInfo const * info)
{
	auto & link = *static_cast<DeviceLoginClass *>(info->ClientData);
	if (!link.Running() || !EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode == EOS_EResult::EOS_InvalidUser && info->ContinuanceToken) {
		EOS_Connect_CreateUserOptions options{EOS_CONNECT_CREATEUSER_API_LATEST, info->ContinuanceToken};
		EOS_Connect_CreateUser(link.Connect, &options, &link, Created);
	} else {
		link.Complete(info->ResultCode == EOS_EResult::EOS_Success ? info->LocalUserId : nullptr);
	}
}


void EOS_CALL DeviceLoginClass::Created(EOS_Connect_CreateUserCallbackInfo const * info)
{
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	auto & link = *static_cast<DeviceLoginClass *>(info->ClientData);
	link.Complete(info->ResultCode == EOS_EResult::EOS_Success ? info->LocalUserId : nullptr);
}


void DeviceLoginClass::Complete(EOS_ProductUserId id)
{
	if (!Running() || Local) return;
	std::string const name = Id_Text(id);
	if (!name.empty()) Local = id;
	Logged_In(name);
}
