---
title: Topology-aware threading, background asset quotas, and lower-latency D3D12 submission
category: performance
release: 26.12.21
targets: []
---

Picture-preparation worker counts and core placement now follow physical processor topology and
process CPU affinity rather than total logical thread count. On hybrid P+E processors and dual-CCD
AMD processors, frame-critical threads stay on the primary core cluster while background asset
decoders and shader precompilers run at below-normal priority on background cores under separate
fast-streaming and heavy-compression concurrency quotas, preventing long background encodes from
stalling visible assets or oversubscribing 4-core and 6-core processors.

Background asset loading, PSO disk caching, building construction shapes, match-load preloading,
display HDR queries, and Direct3D 12 texture uploads and command-list submission have been tuned to
reduce mid-match hitches, shorten match load times, and trim Direct3D 12 presentation queue
latency. Full-map water surface and depth rebuilds can also run across picture-preparation workers.
The rendered picture, lockstep simulation, saves, replays, and network matches are unchanged.
Diagnostic switches in `[Debug]` (`HybridCores`, `BgQuotaPlay`, `BgQuotaLoad`, `WaterFieldJobs`,
`FlipBeforePost`, `D3D12BatchKicks`) restore individual prior paths for comparison.
