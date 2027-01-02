---
name: dev-environment
description: "Windows, CMake, headless SDL3 checks and isolated simulation data"
type: environment
updated: 2027-01-01
---

## Development and testing

- Use the C++17, CMake and Ninja commands in [AGENTS.md](../../AGENTS.md). Export `build/compile_commands.json` for clang-tidy.
- In Windows PowerShell 5.1, run commands separately and check `$LASTEXITCODE` after each native command. Expand C++ file lists with `Get-ChildItem` before passing them to Clang tools.
- Run simulation tests without SDL3. For SDL3 event and window tests that support a dummy driver, set `SDL_VIDEODRIVER=dummy` on the individual CTest test. Check real rendering separately.
- Use temporary directories for test worlds, saves and replays. Keep test identities fictional and use dedicated ports if a test ever requires a local server.

## Checking SDL3 window presentation

* `window_lifecycle` in `CMakeLists.txt` sets `SDL_VIDEO_DRIVER=dummy`, `SDL_RENDER_DRIVER=software` and `SDL_VIDEO_DUMMY_SAVE_FRAMES=1` for this test only. The dummy driver writes a BMP to the working directory for each presented frame.
* `tests/test_window_lifecycle.cpp` checks each new image's dimensions and pixels in the isolated `window-lifecycle` build subdirectory. It refuses pre-existing frames and consumes each checked image before the next event.

**Why** — A successful pump can legitimately leave the display untouched. The dummy backend supports real resizes but lacks a window manager for minimizing and restoring. Push those two window events through SDL and verify the resulting presentation count.

**How to apply** — Run `ctest --test-dir build/desktop -R '^window_lifecycle$' --output-on-failure --no-tests=error`. For future window tests, give each test its own working directory and keep the capture hints local. Related to [[INDEX]].

## SDL3 bitmap scaling

* At 240 × 180 the 960 × 540 map spans 240 × 135 pixels. A three-unit dot becomes 0.75 pixels wide. SDL3's software renderer truncates rectangle positions and dimensions separately, so the original labels disappeared. At 1440 × 600, adjacent dots left gaps.

**Why** — Even a successful `SDL_RenderFillRects` can paint zero pixels. The letterboxed output can have slightly different horizontal and vertical scales after rounding.

**How to apply** — Use `SDL_GetRenderLogicalPresentationRect` after drawing the map. In `src/platform_sdl3/valley_labels.cpp`, `bitmap_dot` rounds both edges before calculating the width and height. Check the resulting pixels with `ctest --test-dir build/desktop -R '^town_labels$' --output-on-failure --no-tests=error`. Related to [[INDEX]].

## SDL3 poll sentinels and dummy pixel density

* `SDL_PollEvent` appends an `SDL_EVENT_POLL_SENTINEL` to mark the end of one poll cycle. If a bounded event loop returns early (such as `DesktopWindow::pump` returning `WindowStep::Failed` on a rejected click) before draining the sentinel, subsequent `SDL_PushEvent` calls queue behind that sentinel and the next `SDL_PollEvent` returns `false` immediately without reading new events.
* SDL3's `dummy` and `offscreen` video drivers hardcode `pixel_density = 1.0f`, so `SDL_GetWindowSize` and `SDL_GetRenderOutputSize` never differ on headless runs.

**Why** — Leaving a stale sentinel in the queue hides recovery events on the next pump, and relying on the dummy driver alone leaves window-versus-output pixel scaling untested.

**How to apply** — Call `SDL_FlushEvent(SDL_EVENT_POLL_SENTINEL)` at the start of `DesktopWindow::pump` so every batch sees newly queued events. For deterministic high-DPI and SDL conversion-error checks without a physical high-DPI monitor, use `platform_sdl3::detail::set_coordinate_mapper` with a higher-density offscreen software renderer and run `ctest --test-dir build/desktop -R '^location_picker$' --output-on-failure --no-tests=error`. Related to [[INDEX]].

## clang-tidy check selection

- On MSYS2 MinGW64 with clang-tidy 22.1.7, the default configuration reported only `clang-diagnostic-*` and the project command failed with `Error: no checks enabled.`
- The root `.clang-tidy` explicitly enables `clang-analyzer-*`. Keep an active check set when extending the game profile.

**Why** — Treating warnings as errors does not select any analysis checks.

**How to apply** — After configuring the build, run `clang-tidy -p build --list-checks src/game_core/world.cpp` and the static analysis command in [AGENTS.md](../../AGENTS.md).

## CMake compiler checks

**Why** — `check_cxx_compiler_flag` caches its result by variable name. A scratch configure accepted an unsupported option after the same build directory had passed with the previous list.

**How to apply** — Keep `GAME_CORE_CHECKED_OPTIONS` in sync with the probed flags. When changing the policy, verify that an invalid flag fails configuration in both a fresh and a previously configured directory. Related to [[INDEX]].

## Quality check failure modes

* **PowerShell 5.1** — Under strict mode, `Get-Content` returns a scalar for a one-line file. Reading its `.Count` in `scripts/check-boundary.ps1` raised `PropertyNotFoundStrict` for both a clean file and a forbidden include. Use `@(Get-Content ...)` for an indexable collection.
* **clang-tidy 22.1.7** — Removing `command` from an isolated Ninja database produced `Running without flags.` and exit code 0. Validate the database entries and coverage of core sources before analysis.

**Why** — An exit code alone can mask either a broken check or a missing diagnostic.

**How to apply** — Run `ctest --test-dir build -R '^game_core_quality$' --output-on-failure --no-tests=error`. Keep clean controls and require the intended diagnostic for each rejection. Related to [[INDEX]].
