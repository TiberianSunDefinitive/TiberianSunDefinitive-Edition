---
title: Online commander record
summary: One local profile can link to an Epic account and back up its saved games, campaign ranks, achievements and lifetime totals.
category: interface-controls
keys: []
related:
  - type: system
    id: achievements
  - type: system
    id: player-statistics
  - type: system
    id: private-play
---

One profile on this PC can link to an Epic Games account. Its saved games, campaign ranks, unlocked achievements and five lifetime totals are then backed up to Epic Cloud. Linking requires the optional Epic profile helper.

## Link a profile

In **Player Profiles**, select **Link Epic** on the active profile, then **Sign In**. For a new profile, choose the **Epic** type instead of **Local**. Your web browser opens for you to sign in to Epic. Return to the game when you are done. If you cancel before the link is made, the profile stays local.

Linking makes the first backup and turns on **Cloud backup**. The game stays signed in, so later backups need no browser. Only one profile can link on each PC.

A profile linked before Epic sign-in was added shows **Sign In** instead. Its backup can only be restored on the same PC until you sign in. Signing in keeps the existing backup.

## Back up

**Cloud backup**, in the **Epic Online Services** group under **Options > Online**, turns the automatic backup on or off. The line below it shows the last backup, a failure, or how many files did not fit.

While it is on, the game sends new progress and saves when you are in the menus: after it starts, after a match and after the saves change. It never runs during a match. A backup cut short by a match continues the next time you are in the menus. After a failure it tries again in ten minutes or when a save changes.

**Back Up Now** in the saved games list, opened from the main menu, sends everything at once. It works with **Cloud backup** off too. It also adds any missing medals and better ranks from the cloud to this profile. A restored mission adds no win, completion time or resume point.

A note in the menus shows when a backup is running, finished or failed. If you quit during a backup, the game finishes it first and then closes. Select **Quit Now** to close at once or **Stay** to return to the menu. Your saves stay on this PC either way.

## Restore saves

Open the saved games list from the main menu and select **Restore Saves**. It lists the saves in Epic Cloud that are missing on this PC or older here. Pick the ones you want and select **Restore**. An entry that replaces an older copy on this PC says so.

Nothing is restored unless you pick it, so a save you delete stays deleted here. Its cloud copy stays until the space is needed. Each restored file must match its SHA-256 hash. One that does not is skipped and leaves the file on this PC alone.

## What the cloud keeps

The backup covers saves (`.SAV`) and random-map seeds (`.SED`). Files are packed without loss, and only new or changed ones are sent. The backup uses at most 375 MB and 950 files. When it is full, newer saves replace the oldest copies. A cloud copy is dropped only while this PC holds the same file.

Map previews (`.PRV`) are not backed up. A restored save without one still loads, and the game draws its preview again at that point.

The cloud keeps the higher rated difficulty for each completed stock campaign mission, unlocked achievements from the standard catalog and the highest recorded value of five totals across all game types. These are games played, victories, units killed, GDI victories and Nod victories. The local Statistics screen and match history do not change.

The game sends this progress, the saves with their titles and a random profile identifier to Epic. The profile name, custom missions, partial achievement counters and match history are not sent as part of the record. Nothing is sent to other players.

## Move to a new PC

1. Install the game with the Epic profile helper and its launch settings.
2. In **Player Profiles**, select **Link Epic** and sign in to the same Epic account. The profile name does not matter.
3. Open the saved games list from the main menu, select **Restore Saves** and pick the saves you want.

Linking brings back campaign ranks and achievements. The local Statistics screen starts again. Quick saves and autosaves have the same file names on every PC. Before a backup replaces one from another PC, the game copies that save to this PC under a name that starts with `CLOUD_`, so both stay in the list.

The same steps apply after you reinstall Windows or lose the profile folder. A profile that is still linked on this PC cannot be replaced this way, and it cannot switch to another Epic account.
