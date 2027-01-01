# ADR-0004 — Give each world its own typed record IDs

* **Status** — Accepted
* **Date** — 2027-01-01
* **Related issue** — [#19](https://github.com/xdkxsquirrel/civ_sim/issues/19)

## Context

The four [Alder Valley locations](../../README.md#one-world-three-civilizations)
need stable identities as towns and governments are added. Two worlds can
build the same scenario in different orders or diverge after a copy.

## Decision

Each [world](../../src/game_core/world.hpp) owns separate fixed arrays of
regions, civilizations and settlements. Each array has four slots for the
initial valley. The three ID types each accept keys from 1 through 65,535.
Zero marks an unused slot. Lookups match the full key within its collection
and return a copy. An ID must be resolved in the intended world.

## Alternatives considered

Slot numbers would tie identity to insertion order. Pointers into the
original world would keep a copied scenario linked to its source. A table
indexed by every possible key would reserve thousands of unused entries.

## Consequences

A lookup or count examines at most four records. Copying a world also
copies its records, so the [season update](0002-season-update.md) preserves
them automatically. The [world records test](../../tests/test_world_records.cpp)
checks independent copies and the agreement between record capacity and
the season's settlement limit. Revisit the scan cost if that budget grows.
