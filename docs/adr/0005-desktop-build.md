# ADR-0005 — Keep SDL3 behind an opt-in desktop target

* **Status** — Accepted
* **Date** — 2027-01-01
* **Related issue** — [#35](https://github.com/xdkxsquirrel/civ_sim/issues/35)

## Context

The desktop game needs SDL3, while simulation tests and headless CI must
continue to work without a display, an SDL installation or network access.
Developers also need to build the game without compiling the test suite.

## Decision

`CIV_SIM_BUILD_DESKTOP` defaults to `OFF` and is independent of `BUILD_TESTING`.
When enabled, `civ_sim` owns SDL's entry point and calls `platform_sdl3`.
The adapter links to the existing `game_core` and exposes SDL3 to the executable.
The core's build and public interface stay independent of the platform.

Prefer an installed SDL3 package. Fall back to the same pinned release as
`fant_game` for a reproducible source build. An offline build can supply
`SDL3_DIR` for a package or `FETCHCONTENT_SOURCE_DIR_SDL3` for local sources.

## Alternatives considered

Unconditional SDL discovery would give the headless build a new prerequisite.
Requiring a preinstalled package for desktop builds would leave every developer
responsible for building or installing SDL3 first.

## Consequences

The first desktop build may download and compile SDL3. A missing offline
dependency fails configuration explicitly. The [desktop test](../../tests/check_desktop_target.cmake)
checks both build modes, the core dependency boundary and the display-free
runtime check. The headless job continues to exercise the default build.
