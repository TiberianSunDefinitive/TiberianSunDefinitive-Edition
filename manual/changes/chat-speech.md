---
title: Read chat aloud
category: feature
release: 0.2.0
targets:
- type: system
  id: chat
  effect: changed
- type: system
  id: v2-shell
  effect: changed
---

The ACCESSIBILITY options page has a CHAT SPEECH group. **Read chat aloud** (off by default, `[Accessibility] ChatSpeech`) speaks the chat lines other players send during a match. **Read from** (Everyone, Allies and private, Private only; `ChatSpeechFrom`) limits which lines are read, **Voice** (`ChatVoice`) picks the voice, **Speech rate** (`ChatSpeechRate`, -10 to 10) and **Speech volume** (`ChatSpeechVolume`, 80 percent by default) set how it sounds, and the **TEST** button speaks a sample line. **Read my own messages** (`ChatSpeechOwn`, off) also reads what you send, which in a skirmish is the only chat. **Say sender name** (`ChatSpeechNames`, on) starts each line with "Name says:".

Speech waits while EVA or CABAL speaks, while a movie or transmission plays and while the game window is not in front. Web addresses are read as "link". Taunts and lobby chat are not read. The voice is a Piper voice when the game folder has a `Piper` folder with one, and otherwise one of the Windows voices; when the computer has neither, the rows show NO VOICE.
