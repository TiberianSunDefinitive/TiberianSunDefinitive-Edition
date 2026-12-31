// Both helpers sign in as the local device, independently of any game profile.

#pragma once

#include <eos_sdk.h>

#include <string>


// A player's product user ID as the pipe carries it, or nothing for one that is not valid.
std::string Id_Text(EOS_ProductUserId id);


class DeviceLoginClass
{
	public:
		DeviceLoginClass(DeviceLoginClass const &) = delete;
		DeviceLoginClass & operator=(DeviceLoginClass const &) = delete;
		virtual bool Running(void) const = 0;
		static bool Normalize_Id(std::string & text);

	protected:
		explicit DeviceLoginClass(EOS_HConnect connect) : Connect(connect) {}
		~DeviceLoginClass(void) = default;

		void Start_Login(void);
		void Complete(EOS_ProductUserId id);
		EOS_HConnect const Connect;
		EOS_ProductUserId Local = nullptr;

	private:
		static void EOS_CALL Device(EOS_Connect_CreateDeviceIdCallbackInfo const * info);
		static void EOS_CALL Login(EOS_Connect_LoginCallbackInfo const * info);
		static void EOS_CALL Created(EOS_Connect_CreateUserCallbackInfo const * info);
		virtual void Logged_In(std::string const & name) = 0;
};
