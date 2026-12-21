---
title: Added IronCurtainRechargeTime global rule
category: feature
release: 26.12.18
targets:
- type: key
  id: IronCurtainRechargeTime
  effect: added
---

Adds `[General] IronCurtainRechargeTime=` in minutes (default `9900` frames / `11` minutes). A value of `0` yields instant recharge; negative and non-finite inputs leave the prior value untouched.
