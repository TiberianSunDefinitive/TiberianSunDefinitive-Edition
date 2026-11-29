/// <summary>
/// The record of sound file requests a background test run writes when its launch file sets
/// [Benchmark] AudioLog=yes. Each line of the debug log reads "AUDIOREQ family name found|missing",
/// looked up the way the game itself opens the file. A game that is played writes nothing.
/// </summary>
#ifndef AUDIOLOG_H
#define AUDIOLOG_H

void Audio_Log_Request(char const * family, char const * name);
void Audio_Log_All(void);
void Taunt_Log_Requests(void);
void Speech_Log_Requests(void);
namespace UnitChatter {
	void Log_Requests(void);
}

#endif
