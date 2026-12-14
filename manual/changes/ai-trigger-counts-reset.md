---
title: Computer players start every match without the last match's record
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

In skirmish and network matches, the computer now starts with a clean record of which of its team choices worked. Before, a second match played in the same session inherited how often each choice had been made and had paid off in the matches before it, so how the computer's preferences shifted during that match depended on what had happened earlier. Campaign missions keep their previous behaviour.
