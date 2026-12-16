---
title: Send quick replies from the Chat button and edit them in the options
category: feature
release: 26.12.17
targets:
- type: system
  id: chat
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

The command bar's Chat button opens an arch of eleven quick replies: Yes, No, Thanks, Sorry, Wait, On my way, Need help, Attack now, Fall back, Good luck and Good game, each with an icon. Hold the button, move to a reply and let go, or click the button and then a reply. The keys 1 to 9 and 0 send the first ten while the arch is open. A reply is sent as an ordinary chat line. This works in a skirmish and in a network match; in a campaign, a replay or as an observer the button opens the chat panel as before.

In the middle of the arch, Allies and All choose who gets the replies. Until you choose, they go to your allies when another person is among them and to everyone otherwise; the choice lasts for the match. Type... opens the message line and Log opens the chat panel. Enter opens the message line as before.

The words and icon of each reply can be changed in the options (Game, Interface, Quick replies): click a reply's words to type, up to 22 characters, click its icon for the next one, right-click for the one before, and use Back to defaults to restore all eleven. They are kept on this computer in `SUN.INI` under `[QuickReplies]` as `n=icon,words`, for example `6=go,On my way`; an entry with no words gets its default back.
