---
title: Piper TTS detected in the 64-bit build
category: fix
release: 0.2.38
targets:
- type: system
  id: chat
  effect: changed
---

The 64-bit build now checks the native system directory (`System32`) rather than the 32-bit `Sysnative` alias when verifying the Visual C++ runtime DLLs required by Piper. Previously, the missing `Sysnative` path caused `Automatic` voice selection to skip the bundled 64-bit Piper voices and fall back to Windows voices.
