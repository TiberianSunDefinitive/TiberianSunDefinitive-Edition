---
key: IntroMovie
summary: "Intro movie played before the first briefed mission of a campaign."
see_also: ["FinalMovie"]
when_omitted:
  kind: computed
  note: "Plays INTR0.VQA or INTR1.VQA (falling back to INTRO.VQA) when CD is 0 or 1; plays nothing otherwise."
---

Set in a campaign section of `BATTLE.INI`. Accepts a movie name with or without the `.VQA` extension; values of `none`, empty strings or paths containing `/`, `\`, `:` or `..` are ignored. When available, the movie plays for the first briefed mission regardless of `CD`.
