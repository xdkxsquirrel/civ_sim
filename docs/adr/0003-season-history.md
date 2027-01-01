# ADR-0003 — Commit recent events with the season

* **Status** — Accepted
* **Date** — 2027-01-01
* **Related issue** — [#13](https://github.com/xdkxsquirrel/civ_sim/issues/13)

## Context

Two edits on the same date can produce the same final population as a
single edit. To explain a run, a player needs to see each decision and
the subsequent effect of settlement rules. A rejected season must leave
that evidence intact, even when history is full.

## Decision

Keep a fixed ring of events in [`SeasonState`](../../src/game_core/season.hpp).
Append to the [private copy used for a season](0002-season-update.md).
Each edit records its prior and replacement populations and its position
among that date's commands. One completion records the change from the
post-edit population to the final total. Both use the opening date.

## Alternatives considered

Writing to a shared log during evaluation could evict valid records before
a failure. Keeping only per-season totals would hide overwritten edits and
deliberate assignments of the current value.

## Consequences

The ring holds two full command queues plus two completions, currently
34 records. Once full, each new record replaces the oldest. The first
retained season can therefore be partial. Readers can check `truncated()`
to detect loss, and surviving edits keep their original command indices.
The [season events test](../../tests/test_season_events.cpp) checks this
boundary and verifies rollback on both sides of the first eviction.
