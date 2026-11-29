---
title: Chat speech engine, voice and language settings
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

Chat speech now picks its voice by language. **Automatic** means Piper when it is installed and working, and otherwise a Windows voice in the language of the game's text (`[Accessibility] CaptionLanguage`, English by default), preferring a natural voice and then the newer Windows voice set. A voice in another language is used only when you choose it. The game's debug log says which engine and voice are in use whenever that changes.

The ACCESSIBILITY page has a CHAT VOICE group beside the CHAT SPEECH group, on the same screen, with **Engine** (`ChatEngine`: Automatic, Piper, Windows), **Voice** (`ChatVoice`, listed as "Piper: LJ Speech (English, US)" or "Windows: Microsoft David (English, US)"), **Voice language** (`ChatVoiceLanguages`: the game's language only, or all), **Speech rate**, **Speech pitch** (`ChatSpeechPitch`, Windows voices only), **Speech volume** and **TEST**, which speaks a sample sentence in the voice and settings shown. The Voice row's stored names are unchanged. A second Piper voice, `en_US-norman-medium` (male), is installed beside the female one.
