---
format_id: save-games
title: Save games
summary: Stores versioned OpenTS game state in `.SAV` compound-document files.
kind: binary
extensions:
  - .SAV
role: persistence
source_files:
  - code/autosave.cpp
  - code/classlist.cpp
  - code/conquer.cpp
  - code/desyncdlg.cpp
  - code/event.cpp
  - code/goptions.cpp
  - code/init.cpp
  - code/loaddlg.cpp
  - code/mainloop.cpp
  - code/mpload.cpp
  - code/netdlg.cpp
  - code/runidentity.h
  - code/saveload.cpp
  - code/savemgr.cpp
  - code/savestamps.h
  - code/savestream.cpp
  - code/shelldialogs.cpp
  - code/swizzle.cpp
  - code/savever.cpp
  - code/abstract.cpp
  - code/objtype.cpp
  - code/unittype.cpp
---

The save dialog creates `.SAV` files. Each file is an OLE compound document: the listing details live in the document's own property set, and the game state goes into a single `CONTENTS` stream that is compressed as it is written.

## Where the files are

Saved games keep to a `Saved Games` folder of their own, beside the game or inside the [user directory](/using/game-data/) when one is named, created the first time the game asks for a saved game. Every save, load, listing and deletion names that folder outright: unlike the files the game reads, a saved game is never looked for anywhere else. A client that browses saved games therefore finds them in one place, whichever layout the game was installed in.

The dialog names a new save `SAVE` followed by four hexadecimal digits, drawing again until it finds a name no existing file answers to; saving over a listed game reuses that game's name. A multiplayer save is written under a [numbered name](#numbered-multiplayer-saves) instead, and this list never offers it. The random map generator keeps its saved settings in the same folder, under names of its own; the map a host generates for a match is not one of them, and stays with the game's files so that it can travel to the other machines.

## When the file is written

A campaign or skirmish save requested through the save dialog is written immediately while that dialog has the scenario paused. A multiplayer click instead submits a synchronized `SAVEGAME` command. When that command executes, each peer copies one pending filename and description; duplicate commands before the frame ends share that one request. Two requests by players within 300 frames write one file, and the player who asked second reads `The match was saved moments ago.` The file is written only after the command queue has finished and the end-of-frame deletion pass has retired every object already marked for removal.

The [Create Autosave](/mapping/actions/taction-create-autosave/) trigger action requests an automatic save at that same frame boundary, using the slots and descriptions below. It works even when the timed interval is disabled, including multiplayer games started from the menu. Repeated trigger requests in one frame share one save; a pending multiplayer save keeps its filename, description, and saving-box setting. Playback writes nothing.

Once a connection is destroyed or a synchronized `REMOVEPLAYER` command executes, multiplayer saving is disabled for the rest of that match and any pending request is cancelled. The options dialog disables its Save button in that state. Restarting the mission does not restore the button or accept another request; selecting and starting a new game does.

A save that cannot be written, whether the player asked for it or the game did, says so in the message list.

## Automatic saves

The game also saves on its own at a fixed interval. A campaign or a skirmish counts real time: the minutes [`AutoSaveMinutes`](/keys/autosaveminutes/) names when it was started from the menu, and the frames its launch file names, at 900 to the minute, when it was [client-launched](/formats/spawn-ini/#automatic-saves). A game against other machines counts frames. When the interval runs out, `Auto-saving...` is posted to the message list and the save is written at the next frame boundary, after the notice has been drawn, through the same request the synchronized multiplayer save uses. The interval starts over from any completed save, whoever asked for it, and from a load or a mission restart, so a resumed or restarted game waits a full interval before its first.

A campaign writes `AUTOSAVE1.SAV`, `AUTOSAVE2.SAV` and so on in turn, five files unless [`AutoSaveCount`](/keys/autosavecount/) names another number, and then starts over. A skirmish writes `AUTOSAVE_SKIRMISH1.SAV` and its successors the same way, and a battle of the [World Domination Tour](/systems/world-domination/) `AUTOSAVE_WDT1.SAV` and its successors; each ring turns by itself. Each is described as `Auto-Save`, its slot number and the scenario's description, so a listing tells it apart from a save the player named. Every save records the slot that follows the last one written in the campaign's and in the skirmish's ring, and a loaded game continues from what its save records, while the tour's ring starts over at its first file. The rings keep their positions for as long as the game runs, so a new game started from the menu carries on where the last automatic save left off rather than overwriting it, and a client-launched game starts where its launch file says.

Timed saves in a game against other machines run only when a launch file set the interval, because every machine must write the same frame and a match arranged from the menu leaves each machine with settings of its own. Changing the options row "Auto-save" during such a match leaves its interval alone and counts from the next game. Each machine then writes the next [numbered save](#numbered-multiplayer-saves), described as `Multiplayer Game (Auto-Save)`, through the pending request and without the saving box a manual save shows. Once multiplayer saving is disabled for the match, automatic saves stop with it.

## Quick saves

The [`QuickSave`](/commands/quicksave/) command writes a campaign to `QUICKSAVE.SAV`, a skirmish to `QUICKSAVE_SKIRMISH.SAV` and a battle of the World Domination Tour to `QUICKSAVE_WDT.SAV`, replacing the previous file of that kind, so a skirmish never writes over a campaign. The save is written at the frame boundary after the key was pressed, once the frame has retired its dead objects, behind the saving box a menu save shows; the message list then reports `Mission Saved` or that the game could not be saved. Each file is described as `Quick Save` and the scenario's description, and the load dialog lists it like any other save. A quick save starts the automatic-save interval over like any completed save.

[`QuickLoad`](/commands/quickload/) restores the file for the kind of game being played, and only when that file was written in the running match; a quick save left by another match or an earlier launch is refused. Starting a scenario (a new mission, a restart, a skirmish) or loading any save other than the quick save begins a new match, while loading the quick save keeps the match it belongs to. It then reads the file's property set and refuses, with a line in the message list, when the file is missing or its stamp is not accepted; otherwise the load runs when the frame ends, in the place the options menu runs, and the mission clock resumes in the restored game. When the file cannot be read to its end, the same error box as in the load dialog appears and the match is over.

Both commands are refused in a game against other machines, during playback, while a scripted sequence has locked input, and once the game is being won or lost. By default Quick Save is bound to F2 and Quick Load to F4, each only when neither the key nor the command is already bound.

## Numbered multiplayer saves

A game against other machines writes every save, timed or from the options menu, as `SVGM_nnn.NET`, numbered from `SVGM_000.NET` at the first number no file holds, so a match's saves count up in step on every machine. When a new match starts the game deletes the numbered files a previous match left, along with that match's launch-file copy, and a client-launched match writes a fresh copy of its launch file beside its first save as `spawnSG.ini`, which the CnCNet client reads to resume the match. A resumed match keeps its files and carries the numbering on. The client used to do both itself when a save named `SAVEGAME.NET` appeared and it renamed the file; that name is no longer written.

## Loading during a match

In a game against other machines the master can load one of the match's saved games while it is being played, from the options menu or from the [out-of-sync dialog](/systems/out-of-sync-recovery/). The list offers the match's numbered saves; a file made in another kind of game is skipped, and only a save in the format the game writes itself is loaded. Reading a file's header costs a disk open, so only the newest thirty-two files by write time are read, which keeps the other machines from waiting on a long scan. Picking one asks every machine to load the save of that number from its own folder five seconds later. Each machine discards what it received and sent for the running match, reads the save, matches the seats it holds to the saved houses by name, rebuilds its connections, and synchronizes at the save's frame as a resumed save does, where files that do not match are refused. A player who has left since the save was written fights on under the computer, and multiplayer saving is allowed again once the loaded game runs, since it seats exactly the machines present. No save is written while a load is pending, and a machine whose load fails signs off and leaves the match.

## What the file holds

The property set carries the description shown in the list, the player's name and house, the campaign and scenario numbers, the game type, three timestamps, the name of the program that wrote the save, and two version stamps — the save format's own version and the build version of the game that wrote it. A campaign or skirmish save also names its [playthrough](#saves-of-one-playthrough).

The `CONTENTS` stream is a fixed sequence of records — the scenario, the environment, the rules, the map, the loose global values, and every list of type definitions and runtime objects — written and read back in the same order. Each list stores its own length ahead of its members, and each member writes out the members its class declares, in the order that class lists them. What a save holds is therefore a field-by-field record of each object rather than a copy of the bytes it occupied in memory. Type definitions travel with the save, so a save carries the rules types it was made with rather than looking them up again on load. Artwork does not travel with it: once a restored type's members have been read, its shape and voxel pointers are released and fetched from the archives again, so a save loaded against a changed set of files gets the current artwork. One piece does not come back. A UnitType drawn from shapes is given a [voxel turret](/formats/vxl-hva/) when the rules are read, by a routine no restore calls; the restore takes the ordinary voxel path instead, which releases that turret along with the body model it could not find. Its voxel barrel is fetched back, and the barrel is what the shape path draws.

## Saves of one playthrough

Starting a mission or a skirmish from the main menu begins a playthrough. Restarts and the following missions of the campaign belong to it, and a save that is loaded from the main menu goes on in its own. Every campaign or skirmish save carries the number of the playthrough it was made in.

From the start of the mission until the main menu returns, the save, load and delete lists show only the saves of the playthrough being played. The main menu lists the saves of all of them. A save made by 26.12.19 or an earlier release has no number, so only the main menu lists it; loaded from there, it begins a playthrough of its own.

## What is checked

The stamp of the save format decides whether a file is offered at all. The load
dialog reads the property set of every `.SAV` in the saved-games folder and
lists the saves of every OpenTS release from 0.1.0 up to the running one. A save
in an earlier format than the game writes has `(old)` in front of its
description, and what that format does not hold takes its default. A file with
any other stamp is skipped, a save of the original Tiberian Sun or of a newer
format among them. A save that a
[launch file](/formats/spawn-ini/#resuming-a-saved-game) resumes, or that is
loaded during a match against other machines, has to be in the format the game
writes itself.
Development snapshots between two releases can share a stamp although their
layouts differ. A listed save that was not made in a campaign is marked with a
leading `*`.

A reference from one object to another is stored as the address the target had
when the game was saved, and the load maps it to the target's new address. Saves
of the current format store each address in eight bytes on every build; earlier
formats, written only by 32-bit builds, store four, and a 64-bit build reads
those as well. A 32-bit build refuses a 64-bit build's save, whose addresses do
not fit in four bytes.

The rules are not compared. A save made under one set of rules and loaded under another is not detected, and the type definitions stored in the file are simply restored over the ones the rules built.

Reading `CONTENTS` clears the running scenario first. The load then succeeds only when all of these hold:

- the name of the map's file neither starts with a slash nor holds a colon;
- the add-on the scenario declares is installed, and the theater is one of the game's;
- every record can be read to its end and is of the class its place in the stream calls for;
- every reference leads to an object in the file, and to one of the right kind;
- the file names the player's house.

A failed load says `Error loading game!`, and the list stays open so that another save can be picked. After a file that could not be read to its end, closing the list without a choice ends the match and returns to the main menu. A file that is refused by its property set, before the reading begins, leaves the running match as it was.
