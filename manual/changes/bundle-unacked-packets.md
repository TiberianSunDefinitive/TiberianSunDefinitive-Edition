---
title: Carry unanswered network packets in the next one
category: fix
release: 26.11.6
targets: []
---

A network packet is held back until every packet before it has arrived, so one lost packet could delay everything behind it for a full retry. A packet that has not been acknowledged yet now travels again inside the next datagram the game sends to that player, up to three at a time and only while they fit, so the next datagram that arrives repairs the gap. The extra copies are not counted as resends and the packets themselves are unchanged. Builds with and without this cannot join the same match.
