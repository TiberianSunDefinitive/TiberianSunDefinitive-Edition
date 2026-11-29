/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The XWIS lobby client's line format and sign-in state machine. XWIS is a Westwood Online
// compatible service: IRC style lines. The original client reached it through wolapi.dll, so the
// command words behind that DLL are not in this tree. Everything here that is not plain IRC
// syntax is listed in Wire_Steps() with how well it is established; the manual page for the
// XWIS lobby repeats it. No Windows or game headers, so it is unit tested alone.

#pragma once

#include <string>
#include <vector>


namespace Xwis {

// The original login dialog limited a nickname to 9 characters and a password to 8
// (wonline.cpp CB_LIMITTEXT 9, EM_LIMITTEXT 8; wolapi.h User.name[10]).
int const NICK_MAX = 9;
int const PASSWORD_MAX = 8;

// An IRC line is at most 512 bytes with its CRLF.
int const LINE_MAX = 510;

// The original asked wolapi for a connection with a 20 second timeout (RequestConnection(server, 20, ...)).
unsigned const SIGNIN_TIMEOUT_MS = 20000;

// The prefix wolapi.h and wonline.cpp show for lobby channels (LOB_PREFIX "Lob_18_").
char const * const LOBBY_PREFIX = "Lob_18_";


struct LineType
{
	std::string Prefix;
	std::string Command;
	std::vector<std::string> Params;
};

// Splits one line, without its line ending, into prefix, command and parameters. A line with no
// command is refused.
bool Parse_Line(std::string const & text, LineType & line);

// Builds a line without its line ending. A last parameter holding a space, a colon, or nothing is
// sent after a colon. Returns an empty string for a line that would break the framing: a command
// or a non-final parameter with a space, any control character but 0x01, or more than LINE_MAX bytes.
std::string Format_Line(std::string const & command, std::vector<std::string> const & params);

// The nickname in a ":nick!user@host" prefix.
std::string Prefix_Nick(std::string const & prefix);

bool Same_Nick(std::string const & a, std::string const & b);
bool Is_Valid_Nick(std::string const & nick);
bool Is_Valid_Password(std::string const & password);

// Overwrites the text, then empties it. The compiler may not drop this.
void Wipe(std::string & text);

// Only an http or https address may be opened from the Create account step.
bool Is_Web_Address(std::string const & address);


enum ErrorType {
	XE_NONE,
	XE_NOT_CONFIGURED,		// No server host or port is set.
	XE_LOOKUP,				// The host name did not resolve.
	XE_UNREACHABLE,			// The connection was refused or the network is down.
	XE_TIMEOUT,				// The service did not answer in time.
	XE_DROPPED,				// The service closed the connection.
	XE_NICK_IN_USE,
	XE_NICK_INVALID,
	XE_BAD_PASSWORD,
	XE_NICK_UNKNOWN,		// No such account.
	XE_BANNED,
	XE_DISABLED,
	XE_SERIAL_BANNED,
	XE_SERIAL_DUPLICATE,
	XE_SERIAL_UNKNOWN,
	XE_SERIAL_MISMATCH,
	XE_MUST_PATCH,			// The service wants a newer version of the game.
	XE_PROTOCOL,			// A reply this client does not understand.
	XE_REFUSED,				// Refused with a code this client has no plain message for.
	XE_COUNT
};

// A plain sentence for the player. Never carries a nickname or a password.
char const * Error_Message(ErrorType error);

// How the screen groups an error: what the player can do about it.
enum ErrorAdviceType {
	XA_NONE,
	XA_RETRY,			// Try again later.
	XA_CHECK_SETTINGS,	// The server address is wrong or missing.
	XA_FIX_LOGIN,		// Change the nickname or password.
	XA_CREATE_ACCOUNT,	// There is no such account.
	XA_CONTACT_SERVICE,	// Only the service can help: banned, disabled, serial, version.
};
ErrorAdviceType Error_Advice(ErrorType error);

// Standard IRC numerics only (RFC 1459 and 2812). The Westwood specific refusals (disabled,
// serial, version) have no numeric established offline; see Wire_Steps().
ErrorType Error_From_Numeric(int numeric);


// How much of a wire form the project can vouch for.
enum WireStatusType {
	WIRE_STANDARD_IRC,	// Plain IRC syntax, as the owner describes the service and wolapi's raw IRC calls show.
	WIRE_EVIDENCED,		// Visible in the old client's data or code.
	WIRE_PLACEHOLDER,	// Needs a capture from the real service; the form below is only a stand-in.
	WIRE_UNKNOWN,		// Not built: nothing offline says what it looks like.
};

struct WireStepType
{
	char const * Step;
	WireStatusType Status;
	char const * Note;
};
std::vector<WireStepType> const & Wire_Steps(void);
bool Is_Unfinished(WireStatusType status);


enum StateType {
	XS_IDLE,
	XS_CONNECTING,		// Opening the connection.
	XS_AUTHENTICATING,	// The sign-in lines are out; waiting for the welcome.
	XS_SIGNED_IN,
	XS_FAILED,
	XS_SIGNED_OUT,
};

// The sign-in steps. It sees only lines and events and answers with lines to send, so the same
// machine runs under the socket client and under the tests. The password lives here only until
// the line that carries it has been made.
class SignInMachine
{
	public:
		SignInMachine(void) {}
		~SignInMachine(void) {Wipe(Password);}

		void Begin(std::string const & nick, std::string const & password, unsigned now);
		StateType State(void) const {return(State_);}
		ErrorType Error(void) const {return(Error_);}
		std::string const & Nick(void) const {return(Nick_);}

		// What the service last said about a refusal, for the detail line. May be empty.
		std::string const & Server_Text(void) const {return(ServerText);}

		bool Has_Password(void) const {return(!Password.empty());}

		// The connection is open: the registration lines to send, in order.
		std::vector<std::string> On_Connected(unsigned now);
		void On_Connect_Failed(ErrorType error);

		// One line from the service. Returns lines to send in reply (a PONG).
		std::vector<std::string> On_Line(LineType const & line, unsigned now);

		// The service closed the connection or the socket failed.
		void On_Closed(void);
		void On_Tick(unsigned now);
		void Cancel(void);
		std::vector<std::string> Sign_Out(void);

	private:
		void Fail(ErrorType error, std::string const & text);

		StateType State_ = XS_IDLE;
		ErrorType Error_ = XE_NONE;
		std::string Nick_;
		std::string Password;
		std::string ServerText;
		unsigned Started = 0;
};

}
