#include "friendlist.h"

#include <array>

namespace {

using Result = EOS_EResult;
constexpr auto EPIC = EOS_EExternalAccountType::EOS_EAT_EPIC;
constexpr std::uint64_t LIST_TIME = 120'000;


template <typename Info>
FriendListClass & Owner(Info const * info)
{
	return(*static_cast<FriendListClass *>(info->ClientData));
}

}


FriendListClass::~FriendListClass(void)
{
	if (Changes) EOS_Friends_RemoveNotifyFriendsUpdate(Friends, Changes);
}


bool FriendListClass::Start(EOS_ProductUserId local, EOS_EpicAccountId epic, std::uint64_t now)
{
	Local = local;
	Epic = epic;
	EOS_Friends_AddNotifyFriendsUpdateOptions changes{EOS_FRIENDS_ADDNOTIFYFRIENDSUPDATE_API_LATEST};
	Changes = EOS_Friends_AddNotifyFriendsUpdate(Friends, &changes, this, Updated);
	if (Changes) Read(now);
	return(Changes != EOS_INVALID_NOTIFICATIONID);
}


void EOS_CALL FriendListClass::Updated(EOS_Friends_OnFriendsUpdateInfo const * info)
{
	auto & self = Owner(info);
	if (info->LocalUserId == self.Epic) self.ReadAt = 0;
}


void FriendListClass::Read(std::uint64_t now)
{
	Reading = true;
	ReadAt = now + LIST_TIME;
	if (Known) return(Collect());
	EOS_Friends_QueryFriendsOptions query{EOS_FRIENDS_QUERYFRIENDS_API_LATEST, Epic};
	EOS_Friends_QueryFriends(Friends, &query, this, Listed);
}


void EOS_CALL FriendListClass::Listed(EOS_Friends_QueryFriendsCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode != Result::EOS_Success) return(self.Finish(info->ResultCode));
	self.Known = true;
	self.Collect();
}


bool FriendListClass::Is_Friend(EOS_EpicAccountId account) const
{
	EOS_Friends_GetStatusOptions options{EOS_FRIENDS_GETSTATUS_API_LATEST, Epic, account};
	return(EOS_Friends_GetStatus(Friends, &options) == EOS_EFriendsStatus::EOS_FS_Friends);
}


void FriendListClass::Collect(void)
{
	Loading.clear();
	Next = 0;
	EOS_Friends_GetFriendsCountOptions size{EOS_FRIENDS_GETFRIENDSCOUNT_API_LATEST, Epic};
	std::int32_t const count = EOS_Friends_GetFriendsCount(Friends, &size);
	for (std::int32_t i = 0; i < count; ++i) {
		EOS_Friends_GetFriendAtIndexOptions at{EOS_FRIENDS_GETFRIENDATINDEX_API_LATEST, Epic, i};
		auto const account = EOS_Friends_GetFriendAtIndex(Friends, &at);
		if (!account || !Is_Friend(account)) continue;
		char id[EOS_EPICACCOUNTID_MAX_LENGTH + 1] = {};
		std::int32_t length = sizeof(id);
		if (EOS_EpicAccountId_ToString(account, id, &length) == Result::EOS_Success) Loading.push_back({account, id});
	}
	Map_Next();
}


void FriendListClass::Map_Next(void)
{
	if (Next < Loading.size()) {
		std::array<char const *, EOS_CONNECT_QUERYEXTERNALACCOUNTMAPPINGS_MAX_ACCOUNT_IDS> ids{};
		std::uint32_t count = 0;
		while (Next < Loading.size() && count < ids.size()) ids[count++] = Loading[Next++].Id.c_str();
		EOS_Connect_QueryExternalAccountMappingsOptions query{EOS_CONNECT_QUERYEXTERNALACCOUNTMAPPINGS_API_LATEST, Local, EPIC, ids.data(), count};
		EOS_Connect_QueryExternalAccountMappings(Connect, &query, this, Mapped);
		return;
	}
	for (auto & entry : Loading) {
		EOS_Connect_GetExternalAccountMappingsOptions find{EOS_CONNECT_GETEXTERNALACCOUNTMAPPING_API_LATEST, Local, EPIC, entry.Id.c_str()};
		entry.Player = EOS_Connect_GetExternalAccountMapping(Connect, &find);
	}
	std::erase_if(Loading, [](FriendType const & entry) {return(!entry.Player);});
	List = std::move(Loading);
	Finish(Result::EOS_Success);
}


void EOS_CALL FriendListClass::Mapped(EOS_Connect_QueryExternalAccountMappingsCallbackInfo const * info)
{
	auto & self = Owner(info);
	if (!EOS_EResult_IsOperationComplete(info->ResultCode)) return;
	if (info->ResultCode != Result::EOS_Success) return(self.Finish(info->ResultCode));
	self.Map_Next();
}


void FriendListClass::Finish(EOS_EResult result)
{
	Reading = false;
	Done(result);
}


std::string Display_Name(EOS_HUserInfo users, EOS_EpicAccountId epic, EOS_EpicAccountId account)
{
	EOS_UserInfo_CopyUserInfoOptions options{EOS_USERINFO_COPYUSERINFO_API_LATEST, epic, account};
	EOS_UserInfo * info = nullptr;
	if (EOS_UserInfo_CopyUserInfo(users, &options, &info) != Result::EOS_Success || !info) return(std::string());
	char const * const name = info->DisplayNameSanitized ? info->DisplayNameSanitized : info->DisplayName;
	std::string const text = name ? name : "";
	EOS_UserInfo_Release(info);
	return(text);
}


std::string User_Country(EOS_HUserInfo users, EOS_EpicAccountId epic, EOS_EpicAccountId account)
{
	EOS_UserInfo_CopyUserInfoOptions options{EOS_USERINFO_COPYUSERINFO_API_LATEST, epic, account};
	EOS_UserInfo * info = nullptr;
	if (EOS_UserInfo_CopyUserInfo(users, &options, &info) != Result::EOS_Success || !info) return(std::string());
	std::string const text = info->Country ? info->Country : "";
	EOS_UserInfo_Release(info);
	return(text);
}


// Collapses an ISO 3166-1 alpha-2 country code to a broad region so lobbies do not broadcast exact countries.
std::string Country_Region(std::string_view country)
{
	if (country.size() != 2) return(std::string());
	char code[2];
	for (int i = 0; i < 2; ++i) {
		char ch = country[i];
		if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
		if (ch < 'A' || ch > 'Z') return(std::string());
		code[i] = ch;
	}
	std::string_view const iso(code, 2);
	auto const in = [iso](std::string_view list) {
		for (std::size_t i = 0; i + 2 <= list.size(); i += 3) {
			if (list.substr(i, 2) == iso) return(true);
		}
		return(false);
	};
	if (in("US CA MX PR BM GL PM GT BZ HN SV NI CR PA CU JM HT DO BS BB TT AG DM GD KN LC VC AI AW BQ CW KY GP MQ MS SX TC VG VI BL MF")) return("NA");
	if (in("BR AR CL CO PE VE EC BO PY UY GY SR GF FK")) return("SA");
	if (in("GB UK IE FR DE NL BE LU ES PT AD IT SM VA MT CH LI AT PL CZ SK HU RO BG GR CY HR SI BA RS ME MK AL XK DK NO SE FI IS FO AX EE LV LT UA BY MD RU GE AM AZ TR MC GI IM JE GG SJ")) return("EU");
	if (in("IL PS JO LB SY IQ IR SA AE QA KW BH OM YE")) return("ME");
	if (in("ZA EG MA DZ TN LY NG KE GH ET TZ UG SN CI CM AO MZ ZM ZW BW NA MU RE YT MG SD SS RW BI CD CG GA GQ CF TD NE ML BF BJ TG SL LR GN GW GM CV MR SO DJ ER KM SC SZ LS MW ST EH")) return("AF");
	if (in("AU NZ JP KR CN TW HK MO SG MY TH VN ID PH IN PK BD LK NP BT MV MM KH LA BN TL MN KZ UZ TM KG TJ AF KP PG FJ NC PF GU AS MP WS TO VU SB FM MH PW KI NR TV CK NU WF TK PN")) return("APAC");
	return(std::string());
}


bool Valid_Region(std::string_view region)
{
	return(region == "NA" || region == "SA" || region == "EU" || region == "ME" || region == "AF" || region == "APAC");
}


std::string To_Hex(std::string_view text)
{
	constexpr std::string_view HEX = "0123456789abcdef";
	std::string hex;
	hex.reserve(text.size() * 2);
	for (unsigned char const ch : text) {
		hex += HEX[ch >> 4];
		hex += HEX[ch & 15];
	}
	return(hex);
}
