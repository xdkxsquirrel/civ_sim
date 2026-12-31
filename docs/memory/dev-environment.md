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
