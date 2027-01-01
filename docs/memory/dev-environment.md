---
name: dev-environment
description: "Windows, CMake, headless SDL3 checks and isolated simulation data"
type: environment
updated: 2026-12-31
---

## Development and testing

- Use the C++17, CMake and Ninja commands in [AGENTS.md](../../AGENTS.md). Export `build/compile_commands.json` for clang-tidy.
- In Windows PowerShell 5.1, run commands separately and check `$LASTEXITCODE` after each native command. Expand C++ file lists with `Get-ChildItem` before passing them to Clang tools.
- Run simulation tests without SDL3. For SDL3 event and window tests that support a dummy driver, set `SDL_VIDEODRIVER=dummy` on the individual CTest test. Check real rendering separately.
- Use temporary directories for test worlds, saves and replays. Keep test identities fictional and use dedicated ports if a test ever requires a local server.

## clang-tidy check selection

- On MSYS2 MinGW64 with clang-tidy 22.1.7, the default configuration reported only `clang-diagnostic-*` and the project command failed with `Error: no checks enabled.`
- The root `.clang-tidy` explicitly enables `clang-analyzer-*`. Keep an active check set when extending the game profile.

**Why** — Treating warnings as errors does not select any analysis checks.

**How to apply** — After configuring the build, run `clang-tidy -p build --list-checks src/game_core/world.cpp` and the static analysis command in [AGENTS.md](../../AGENTS.md). Related to [[INDEX]].
