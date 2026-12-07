---
title: Water reflections cover flat rocky cliff ledges cleanly without bridge or shore seams
category: fix
release: 26.12.4
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, water reflections no longer show a stray tan diamond beside high bridge abutments below sunlit cliff tops while preserving girder shading on mirrored bridge spans, and bridge heads now join seamlessly onto bridge spans without a gap at the abutment seam. Level sprites and aprons standing on solid elevated ground no longer mirror as elevated bridge decks, and cliff-top structures set back behind a plateau fade smoothly with the cliff edge instead of floating detached below it. Water and shore pieces resolve depth ties cleanly against neighbouring dry land without equal-depth seams or muddy boxes under extra cliff art, and elevated water-cliff rock faces no longer leak invalid water opacity. Water directly below flat-topped jutting rocky cliff peninsulas now mirrors the cliff edge smoothly instead of leaving dark empty gaps. It changes only what is drawn.
