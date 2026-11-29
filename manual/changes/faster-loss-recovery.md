---
title: Resend lost network packets sooner
category: fix
release: 26.11.5
targets: []
---

A network packet that went unanswered was resent after the round-trip time plus a sixth of a second, and a stalled player repeated the frame sync only once a second. A lost packet now waits a quarter more than the round trip (at least 50 ms) before its first resend, each further resend waits twice as long as the last, up to eight times the first, and a stalled player repeats the frame sync every two round trips (between 100 ms and a second). A lost packet that used to cost a visible stutter on a fast connection is recovered sooner. The packets themselves, the input delay and what the game computes are unchanged.
