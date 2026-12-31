/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pwebsocket.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <new>
#include <utility>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

namespace P2P {

namespace {

int const TIMEOUT = 60000;				// The note carrier gives up sooner by itself.
std::size_t const MAX_WAITING = 16;		// Messages to send.
int const PARTS_A_CALL = 16;


// What the WinHTTP threads touch. It lives until the last handle that reports to it is gone, which
// can be after the socket itself and even while the program ends. The C runtime's heap may be shut
// by then, so this comes from the one of Windows and owns nothing else.
struct ChannelType
{
	static void * operator new(std::size_t size)
	{
		void * memory = HeapAlloc(GetProcessHeap(), 0, size);
		if (memory == nullptr) throw std::bad_alloc();
		return(memory);
	}
	static void operator delete(void * memory) {HeapFree(GetProcessHeap(), 0, memory);}

	void Release(void) {if (--Users == 0) delete this;}

	std::atomic<int> Users = 1;		// The socket and each handle that reports.
	std::mutex Lock;
	bool IsRequested = false;
	bool HasHeaders = false;
	bool IsReadDone = false;
	bool IsWriteDone = false;
	bool IsFailed = false;
	WINHTTP_WEB_SOCKET_STATUS Read{};

	std::array<char, MAX_SERVER_MESSAGE> Buffer;	// Belongs to WinHTTP while a read is under way.
	std::array<char, MAX_SERVER_MESSAGE> Writing;	// The same for a write.
};


void CALLBACK On_Status(HINTERNET, DWORD_PTR context, DWORD status, LPVOID info, DWORD size) noexcept
{
	if (context == 0) return;
	ChannelType & channel = *reinterpret_cast<ChannelType *>(context);
	if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
		channel.Release();
		return;
	}
	std::lock_guard guard(channel.Lock);
	switch (status) {
		case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
			channel.IsRequested = true;
			break;

		case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
			channel.HasHeaders = true;
			break;

		case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
			if (size >= sizeof(channel.Read)) channel.Read = *static_cast<WINHTTP_WEB_SOCKET_STATUS *>(info);
			channel.IsReadDone = true;
			break;

		case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE:
			channel.IsWriteDone = true;
			break;

		case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
			channel.IsFailed = true;
			break;
	}
}


// WinHTTP may call back on this thread from inside one of its functions, so none of them is called
// while the channel is locked.
class WinHttpSocketClass final : public WebSocketInterface
{
	public:
		explicit WinHttpSocketClass(SocketUrlType const & url);
		~WinHttpSocketClass(void) override {Close(); Channel->Release();}
		WinHttpSocketClass(WinHttpSocketClass const &) = delete;
		WinHttpSocketClass & operator = (WinHttpSocketClass const &) = delete;

		StateType State(void) override;
		std::int64_t Server_Seconds(void) const override {return(Seconds);}
		bool Send(std::string text) override;
		bool Receive(std::string & text) override;

	private:
		bool Connect(SocketUrlType const & url);
		bool Upgrade(void);
		void Read(void);
		void Write(void);
		void Close(void);
		bool Take(bool ChannelType::* flag);

		ChannelType * const Channel = new ChannelType;
		HINTERNET Session = nullptr;
		HINTERNET Connection = nullptr;
		HINTERNET Request = nullptr;
		HINTERNET Socket = nullptr;
		StateType Current = StateType::CONNECTING;
		std::int64_t Seconds = 0;
		std::deque<std::string> Waiting;
		bool IsWriting = false;
		std::string Message;
		bool IsTooLong = false;
};


WinHttpSocketClass::WinHttpSocketClass(SocketUrlType const & url)
{
	if (!Connect(url)) Close();
}


bool WinHttpSocketClass::Connect(SocketUrlType const & url)
{
	std::wstring host(url.Host.begin(), url.Host.end());
	std::wstring path(url.Path.begin(), url.Path.end());

	Session = WinHttpOpen(nullptr, url.IsSecure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
	if (Session == nullptr) return(false);
	if (!WinHttpSetTimeouts(Session, TIMEOUT, TIMEOUT, TIMEOUT, TIMEOUT)) return(false);
	if (WinHttpSetStatusCallback(Session, On_Status, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0) == WINHTTP_INVALID_STATUS_CALLBACK) return(false);
	Connection = WinHttpConnect(Session, host.c_str(), url.Port, 0);
	if (Connection == nullptr) return(false);
	Request = WinHttpOpenRequest(Connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, url.IsSecure ? WINHTTP_FLAG_SECURE : 0);
	if (Request == nullptr) return(false);

	DWORD_PTR context = reinterpret_cast<DWORD_PTR>(Channel);
	if (!WinHttpSetOption(Request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) return(false);
	Channel->Users++;

	// No cookies, no Windows sign-in, and no way for a server to send the player elsewhere.
	DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
	return(WinHttpSetOption(Request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))
		&& WinHttpSetOption(Request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)
		&& WinHttpSendRequest(Request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, context));
}


bool WinHttpSocketClass::Take(bool ChannelType::* flag)
{
	std::lock_guard guard(Channel->Lock);
	return(std::exchange((*Channel).*flag, false));
}


WebSocketInterface::StateType WinHttpSocketClass::State(void)
{
	if (Current == StateType::CLOSED) return(Current);
	if (Take(&ChannelType::IsFailed)) {
		Close();
	} else if (Take(&ChannelType::IsRequested)) {
		if (!WinHttpReceiveResponse(Request, nullptr)) Close();
	} else if (Take(&ChannelType::HasHeaders)) {
		if (Upgrade()) {
			Current = StateType::OPEN;
			Read();
		} else {
			Close();
		}
	} else if (Take(&ChannelType::IsWriteDone)) {
		IsWriting = false;
		Write();
	}
	return(Current);
}


bool WinHttpSocketClass::Upgrade(void)
{
	DWORD code = 0;
	DWORD size = sizeof(code);
	if (!WinHttpQueryHeaders(Request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX)) return(false);
	if (code != HTTP_STATUS_SWITCH_PROTOCOLS) return(false);

	SYSTEMTIME date;
	FILETIME time;
	size = sizeof(date);
	if (WinHttpQueryHeaders(Request, WINHTTP_QUERY_DATE | WINHTTP_QUERY_FLAG_SYSTEMTIME, WINHTTP_HEADER_NAME_BY_INDEX, &date, &size, WINHTTP_NO_HEADER_INDEX) && SystemTimeToFileTime(&date, &time)) {
		std::int64_t const SECONDS_1601_TO_1970 = 11644473600;
		Seconds = (static_cast<std::int64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime) / 10000000 - SECONDS_1601_TO_1970;
	}

	Socket = WinHttpWebSocketCompleteUpgrade(Request, reinterpret_cast<DWORD_PTR>(Channel));
	if (Socket == nullptr) return(false);
	Channel->Users++;
	WinHttpCloseHandle(std::exchange(Request, nullptr));
	return(true);
}


void WinHttpSocketClass::Read(void)
{
	if (WinHttpWebSocketReceive(Socket, Channel->Buffer.data(), static_cast<DWORD>(Channel->Buffer.size()), nullptr, nullptr) != NO_ERROR) Close();
}


void WinHttpSocketClass::Write(void)
{
	if (IsWriting || Waiting.empty()) return;
	DWORD size = static_cast<DWORD>(Waiting.front().copy(Channel->Writing.data(), Channel->Writing.size()));
	Waiting.pop_front();
	IsWriting = true;
	if (WinHttpWebSocketSend(Socket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, Channel->Writing.data(), size) != NO_ERROR) Close();
}


bool WinHttpSocketClass::Send(std::string text)
{
	if (State() != StateType::OPEN || Waiting.size() >= MAX_WAITING || text.size() > Channel->Writing.size()) return(false);
	Waiting.push_back(std::move(text));
	Write();
	return(Current == StateType::OPEN);
}


// A read is started only when the one before has been taken, so a server that floods waits.
bool WinHttpSocketClass::Receive(std::string & text)
{
	for (int part = 0; part < PARTS_A_CALL; part++) {
		if (Current != StateType::OPEN || !Take(&ChannelType::IsReadDone)) return(false);
		WINHTTP_WEB_SOCKET_STATUS status = Channel->Read;
		if (status.eBufferType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
			Close();
			return(false);
		}
		bool is_text = status.eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || status.eBufferType == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE;
		bool is_last = status.eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || status.eBufferType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
		IsTooLong = IsTooLong || !is_text || Message.size() + status.dwBytesTransferred > MAX_SERVER_MESSAGE;
		if (!IsTooLong) Message.append(Channel->Buffer.data(), status.dwBytesTransferred);
		Read();
		if (is_last) {
			bool is_whole = !std::exchange(IsTooLong, false);
			text = std::exchange(Message, {});
			if (is_whole) return(true);
		}
	}
	return(false);
}


void WinHttpSocketClass::Close(void)
{
	Current = StateType::CLOSED;
	for (HINTERNET * handle : {&Socket, &Request, &Connection, &Session}) {
		if (*handle != nullptr) WinHttpCloseHandle(std::exchange(*handle, nullptr));
	}
}

}


std::optional<SocketUrlType> Parse_Socket_Url(std::string_view url)
{
	std::string_view const NAME = "abcdefghijklmnopqrstuvwxyz0123456789-.";
	std::string_view const DIGITS = "0123456789";

	SocketUrlType out;
	out.IsSecure = url.starts_with("wss://");
	if (!out.IsSecure && !url.starts_with("ws://")) return(std::nullopt);
	url.remove_prefix(out.IsSecure ? 6 : 5);
	if (url.size() > 255) return(std::nullopt);

	std::size_t slash = std::min(url.find('/'), url.size());
	out.Path = slash < url.size() ? url.substr(slash) : "/";
	if (out.Path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-._~/") != std::string::npos) return(std::nullopt);
	url = url.substr(0, slash);

	std::size_t colon = std::min(url.find(':'), url.size());
	out.Host = url.substr(0, colon);
	if (out.Host.empty() || out.Host.find_first_not_of(NAME) != std::string::npos || out.Host.front() == '.' || out.Host.front() == '-') return(std::nullopt);
	if (!out.IsSecure && (!out.Host.starts_with("127.") || out.Host.find_first_not_of("0123456789.") != std::string::npos)) return(std::nullopt);

	unsigned port = out.IsSecure ? 443 : 80;
	if (colon < url.size()) {
		std::string_view digits = url.substr(colon + 1);
		if (digits.empty() || digits.size() > 5 || digits.find_first_not_of(DIGITS) != std::string_view::npos) return(std::nullopt);
		port = 0;
		for (char digit : digits) {
			port = port * 10 + static_cast<unsigned>(digit - '0');
		}
		if (port == 0 || port > 65535) return(std::nullopt);
	}
	out.Port = static_cast<std::uint16_t>(port);
	return(out);
}


std::unique_ptr<WebSocketInterface> Open_Web_Socket(std::string const & url)
{
	std::optional<SocketUrlType> parts = Parse_Socket_Url(url);
	if (!parts) return(nullptr);
	auto socket = std::make_unique<WinHttpSocketClass>(*parts);
	if (socket->State() == WebSocketInterface::StateType::CLOSED) return(nullptr);
	return(socket);
}

}
