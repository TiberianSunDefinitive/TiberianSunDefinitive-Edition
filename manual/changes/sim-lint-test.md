---
title: Add a test that blocks new sources of divergence
category: feature
release: 26.11.5
targets: []
---

A new automated test counts, per source file, the reads of the wall clock, the C library's `rand` and `srand`, and the associative containers keyed on a pointer. These are the usual ways two machines in a lockstep match come to compute different things. The existing uses are recorded in `tests/simlint/baseline.txt`; the test fails when a file gains one, so a new use is either removed or recorded in the same change.
