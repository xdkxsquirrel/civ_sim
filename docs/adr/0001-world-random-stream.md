# ADR-0001 — Each world owns its gameplay random stream

* **Status** — Accepted
* **Date** — 2026-12-31
* **Related issue** — [#10](https://github.com/xdkxsquirrel/civ_sim/issues/10)

## Context

[Scenario comparisons](../../README.md#how-a-season-advances) need two operations.
Replaying a scenario starts at the first draw. Copying a running world must
preserve the next draw even if the original keeps advancing.

## Decision

Store the starting seed and a `std::mt19937` engine by value in each
[`World`](../../src/game_core/world.hpp). Seed the engine once at construction.
Use `next_random` for one raw 32-bit gameplay draw. The default seed is 5489,
the standard engine default, and zero is an explicit seed.

## Alternatives considered

A shared engine couples results to the order in which worlds run. Storing
only the seed would require replaying prior draws to resume a copied world.

## Consequences

World copies include the fixed-size engine state. Changing the engine or the
order of draws can change replay results. The [world_random test](../../tests/test_world_random.cpp)
pins known outputs and checks independent copies across a state refresh.
