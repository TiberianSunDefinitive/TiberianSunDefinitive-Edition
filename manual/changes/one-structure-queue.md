---
title: Construction Yards share one structure queue and one defence queue
category: feature
release: 26.11.26
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

With the "Multiple build queues" rule on, a house has one structure queue and one defence queue however many Construction Yards it owns, as before the rule. A Construction Yard no longer takes a queue number and the Structures and Defences tabs show no queue chips. The Structures tab and the Defences tab stay separate and build side by side. Several Construction Yards shorten both queues through `MultipleFactory` by the stock rule, as they do for helipads and as they did before the rule: the time is multiplied by 1 / ((yards - 1) × `MultipleFactory`), and a `MultipleFactory` of 0 gives no bonus. Barracks and war factories keep a queue each.

This changes the simulation under the Definitive rules and takes no new save stamp. A save that holds several structure or defence queues loads: the first queue stays as it is, the in-progress item and the orders of every other queue are cancelled and their money is refunded, and the old yard numbers are cleared. A BUILD_QUEUE event that names a structure queue is refused. The network build id changes with the release, so builds with and without this change do not meet.
