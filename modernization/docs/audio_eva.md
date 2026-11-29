# EVA announcements and sample playback

## "New construction options" (fixed)

Placing a building used to replay "Construction complete" in place of "New construction options". `DSAudio::Play_Sample_Handle` cached the decoded PCM per slot and replayed it whenever the same source pointer arrived again. EVA loads every line into one staging buffer, so a different line at the same address played the old audio. The cache fast path is removed: every sample is now decoded into its slot buffer on each play (under 96 KB per short sample).

"New construction options" now plays once per newly unlocked item:

- `sidebar.cpp` keeps a client-local `SeenUnlocked` set of (type, id) pairs. It is cleared in `SidebarClass::Init_Clear` and filled on every `StripClass::Add`, including during scenario init.
- `StripClass::Add` speaks only when the pair is new, the scenario is not initialising, and the type is not `RTTI_SPECIAL`. Super weapons never trigger it.
- Losing and regaining a prerequisite or power does not re-announce items already seen this match. A loaded save starts with an empty set, so items re-added after a load can announce once.
- `Speak` in `vox.cpp` no longer drops `VOX_NEW_CONSTRUCT` when another line is queued. It sets `PendingNewConstruct`, which `Speak_AI` promotes once the queue is empty. `Stop_Speaking` clears it. The 5 second cooldown stays.

None of this touches simulation state, saves or CRC.

## Voice line restorations (batch 2)

- `VOX_FIRESTORM_DEFENSE_READY` and any other charge-drain superweapon now speak `RechargeVoice=` when `SuperClass::AI` moves the state to READY for the local player. Before, only `Forced_Charge` spoke it.
- Mission timer reminders (`VOX_TIME_20/10/5/4/3/2/1`) fire when `MissionTimer` crosses a minute mark, not only when a redraw lands on the exact tick (`CreditClass::Graphic_Logic`). The first sample after the timer starts, and any drop of more than 30 seconds between samples (a new scenario, a loaded save, a trigger cutting the timer), only primes the comparison.
- `VOX_NEED_MO_CAPACITY` and `VOX_NO_CASH` take turns in `HouseClass::AI` when both are due, so low cash no longer silences the silo warning. They still share `SpeakMaxedDelay`.
- `VOX_CONTROL_EXIT` already plays from `Do_Abort`; the commented-out `EventClass::Execute` EXIT path stays off because the abort path covers it.
- Not restored: taunt lines (chat taunts use `Taunts\*.wav`), resign lines, `VOX_BASE_DEFENSES_OFFLINE`, `VOX_MOBILE_WAR_FACTORY_DEPLOYED` (no unambiguous trigger in code), `VOX_DROP_PODS_READY` CABAL asset (no new recordings), the observer timer claim (observers have no mission timer).

## Announcer ducking (26.11 unreleased)

While `Is_Speaking()` is true (an EVA or CABAL line playing or queued) or the map screen plays a briefing voice, `Announce_Duck_Update` (announceduckgame.cpp) steps the envelope in announceduck.h: -8 dB for music, effects and ambience, -3 dB for ratio-class unit voices, 0.15 s attack, 0.5 s release, and a 0.2 s hold that bridges the gap between queued lines. `DSAudio::Master_Of` applies the gain per sample class (EVA speech and samples marked with `Mark_Announcement` are never ducked); `SpatialAudio::Set_Duck` does the same for the ambient, effects and voice buses. `Ambience::End_Match` resets it. Option: `[Audio] AnnouncerDuck` (default yes), row "Duck for announcer". With the option off the ambient layer keeps its older half-level dip while speaking.
