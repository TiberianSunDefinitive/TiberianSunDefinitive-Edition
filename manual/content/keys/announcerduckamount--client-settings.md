---
key: AnnouncerDuckAmount
scope: client-settings
label: "Duck amount"
see_also: ["system:audio-options"]
when_omitted:
  kind: value
  value: "1"
---

Read from `[Audio]` and clamped to `0` to `1`. While Duck for announcer is on, it sets how far music, effects and ambient sound dip under an EVA or CABAL line: `1` is the full 8 dB (unit voices dip by 3 dB at that setting), `0` dips nothing. The same setting sets the dip while an incoming transmission or a radar movie plays: at `1` the half level of before, at `0.5` about 3 dB, at `0` nothing. With Duck for announcer off nothing dips, whatever this value. The options slider "Duck amount" (Audio) writes it back to `sun.ini`.
