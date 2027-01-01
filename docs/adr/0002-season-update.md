# ADR-0002 — Resolve every settlement from one opening world

* **Status** — Accepted
* **Date** — 2027-01-01
* **Related issue** — [#12](https://github.com/xdkxsquirrel/civ_sim/issues/12)

## Context

Players can schedule population edits before a season starts. Every settlement
must see the same edits, and a failed step must be safe to retry.

## Decision

[`advance_season`](../../src/game_core/season.cpp) copies the caller's world
and pending commands. It applies due edits in submission order on that copy,
then passes the same read-only world to every settlement rule. It adds the
signed changes to a 64-bit total and checks the final population once.
Only a successful step replaces the caller's state.

## Alternatives considered

Updating the live world after each rule would let earlier settlements affect
later ones. Checking each intermediate total could reject a valid season when
one settlement's gain offsets another's loss. Undoing failed edits would also
require restoring their original queue order.

## Consequences

One step copies a fixed-size queue and the [world's random stream](0001-world-random-stream.md).
It consumes no draws. Rules must be pure because the step cannot undo external
effects. The caller retains exclusive access to the state during the call.
The [season update tests](../../tests/test_season_update.cpp) cover order,
population limits and retry after a late failure.
