# PROGRESS.md — Architectural & Interface Log

Append-only log of completed tasks, architectural decisions, public interfaces, and build/verification conventions for downstream agents and contributors.

> **How to use:** Read this file at the start of every session before editing code. At the end of every completed task, append one concise entry under **Task Log** — never rewrite historical entries except to correct factual errors.

---

## Architecture Overview

Planned layout for `civ_sim`, following the C++17 and SDL3 conventions of `fant_game`.

* **`src/game_core/`** — Deterministic simulation of populations, policies, resources and interactions on a shared map. The strict core uses bounded storage, no exceptions or RTTI, and no SDL3, OS or graphics headers.
* **`src/platform_sdl3/`** — SDL3 window, event handling, timing, map rendering and external I/O.
* **`tests/`** — CTest coverage for simulation rules, repeatable scenarios, boundary conditions and headless platform checks.

## Build & Verification Conventions

Run these checks from the repository root.

* `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check-workflow-health.ps1 -Strict`
* `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check-boundary.ps1`

Once the CMake project and sources exist, use the following commands and the PowerShell clang-format and clang-tidy checks in [AGENTS.md](AGENTS.md) Section 2.

* `cmake -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`
* `cmake --build build -j`
* `ctest --test-dir build --output-on-failure --no-tests=error`

---

## Task Log

<!--
### Issue #<N> — <Short descriptive title>
* **Date:** 2026-12-31
* **Changes:**
  * Concise bullet summarizing files added/modified and behavior implemented.
  * Concise bullet summarizing tests and edge cases verified.
* **Public Interfaces / Targets Available:**
  * `module::symbol` or CLI/API/build target introduced for downstream tasks.
-->

### Task 000 — Initialize the civ_sim project workflow
* **Date:** 2026-12-31
* **Changes:**
  * Bootstrapped repository with `AGENTS.md`, `CLAUDE.md`, `PROGRESS.md`, `docs/memory/`, `docs/adr/`, `.agents/skills/`, `.github/` templates, and boundary/health verification scripts.
  * Documented the simulation design in [README.md](README.md) and configured the planned C++17 and SDL3 development workflow. No game targets or public C++ interfaces exist yet.
* **Public Interfaces / Targets Available:**
  * `scripts/check-workflow-health.{ps1,sh}`
  * `scripts/check-boundary.{ps1,sh}`
  * `scripts/setup-github-labels.{ps1,sh}`

### Issue #1 — Headless C++17 game core

* **Date** — 2026-12-31
* **Build** — CMake 3.24+ and Ninja build the static `game_core` target without SDL3. The public include directory is `src/game_core/`. CMake exports `compile_commands.json` for clang-tidy.
* **Interface** — `world.hpp` exposes `game_core::Season`, `WorldDate`, `World` and `[[nodiscard]] World make_world() noexcept`. Each call returns an independent world with zero residents in spring of year one.
* **Verification** — `ctest --test-dir build --output-on-failure --no-tests=error` runs `game_core_build` and `game_core_build_without_tests`. The latter configures a separate Ninja build with `BUILD_TESTING=OFF`.

### Issue #2 — Strict compiler options for the simulation core

* **Date** — 2026-12-31
* **Build** — The private `game_core_strict_options` interface target enables the game warning policy and disables exceptions and RTTI for `game_core`. Configuration checks that the compiler supports the full flag list. Public interfaces are unchanged.
* **Analysis** — Extended `.clang-tidy` with bugprone, CERT, C++ Core Guidelines, HICPP and selected modernization checks. The header filter covers both Windows and Unix paths.
* **Verification** — `ctest --test-dir build -R '^game_core_strict_options$' --output-on-failure --no-tests=error` checks the exported core commands, a separate consumer and isolated invalid flag combinations.

### Issue #3 — Initial world state and independence

* **Date** — 2026-12-31
* **Target** — With `BUILD_TESTING=ON`, `test_world_initial_state` links directly to `game_core` and runs without SDL3. No public interface changes.
* **Behavior** — The test checks zero residents, year one and spring, then verifies that changing one world leaves other worlds independent. It rejects altered field values even with `NDEBUG`.
* **Verification** — `ctest --test-dir build -R '^world_initial_state$' --output-on-failure --no-tests=error`

### Issue #4 — Required headless quality checks

* **Date** — 2026-12-31
* **CI** — Pull requests and pushes to `main` must build the CMake project and run all five core tests. Both boundary scripts reject an empty or missing `src/game_core/`.
* **Target** — `game_core_quality` checks C++ formatting, core compilation database coverage, clang-tidy and platform isolation. Isolated fixtures in the build directory verify that the tools reject specific violations. No public C++ interfaces changed.
* **Verification** — `ctest --test-dir build -R '^game_core_quality$' --output-on-failure --no-tests=error` runs just the quality checks. The full suite includes them automatically.

### Issue #9 — Shared season calendar

* **Date** — 2026-12-31
* **Interface** — `world.hpp` adds `game_core::is_valid_date`, `next_season` and `compare_dates`. The functions take dates by value. `DateOrder` distinguishes `Before`, `Same`, `After` and `Invalid`.
* **Behavior** — Spring follows winter in the next year. Year zero and unknown seasons are invalid. Winter of `UINT32_MAX` is valid but has no successor. `next_season` returns an empty optional for invalid input or overflow.
* **Verification** — `ctest --test-dir build -R '^season_calendar$' --output-on-failure --no-tests=error` checks two years of transitions, date ordering, invalid inputs and the year limit.

### Issue #10 — Reproducible gameplay draws

* **Date** — 2026-12-31
* **Interface** — `game_core::make_world(std::uint32_t seed)` accepts every 32-bit unsigned seed. `World{}` and `make_world()` use 5489. `game_core::next_random(World &)` returns one raw 32-bit draw.
* **Behavior** — Each world stores its original seed and current `std::mt19937` state. Copying resumes the stream independently. Recreating from the seed restarts it. See [ADR-0001](docs/adr/0001-world-random-stream.md).
* **Verification** — `ctest --test-dir build -R '^world_random$' --output-on-failure --no-tests=error` checks known draws, interleaving, copies and replay across the first engine state refresh.

### Issue #11 — Dated command queue

* **Date** — 2027-01-01
* **Interface** — `commands.hpp` adds `game_core::DatedCommand`, `QueueStatus` and a copyable `CommandQueue` with `enqueue`, `size`, `at` and `pop_front`. Population edits require both a date and an amount, including explicit zero.
* **Behavior** — The queue holds 16 edits in date order. Ties retain submission order, including duplicates. Invalid dates, past edits and overflow leave pending edits unchanged. Scheduling never changes the world.
* **Verification** — `ctest --test-dir build -R '^dated_commands$' --output-on-failure --no-tests=error` checks ordering, independent copies, rejection priority, read bounds and slot reuse.

### Issue #12 — Advance one season from a shared opening world

* **Date** — 2027-01-01
* **Interface** — `season.hpp` adds `game_core::SeasonState` (world and pending commands), `StepStatus` and `advance_season(state, settlement_count, rule)`. A pure `SettlementRule` returns an optional signed population change for each of up to four slots (`max_settlements`). Zero slots need no rule.
* **Behavior** — All slots see the same world after due edits. Only a valid final population advances the date and consumes those edits. Failures preserve the entire input for retry. The random stream never advances. See [ADR-0002](docs/adr/0002-season-update.md).
* **Verification** — `cmake --build build --target test_season_update` builds the headless test. `ctest --test-dir build -R '^season_update$' --output-on-failure --no-tests=error` checks ordering, grouping, limits, rollback and retry.

### Issue #13 — Bounded season history

* **Date** — 2027-01-01
* **Interface** — `SeasonState::history` owns a `SeasonHistory` with `size()`, `at(index)` and `truncated()`. Reads return an optional `SeasonEvent` by value, oldest first. The 34-record ring flags truncation on the first eviction. See [ADR-0003](docs/adr/0003-season-history.md).
* **Behavior** — `advance_season` records each `EventKind::PopulationSet` with its zero-based command index for that date and one `EventKind::SeasonCompleted` without an index. Both store the opening date and before/after populations. Failed steps leave history unchanged.
* **Verification** — `cmake --build build --target test_season_events` builds the headless test. `ctest --test-dir build -R '^season_events$' --output-on-failure --no-tests=error` checks exact records, wraparound, rollback, retry and replay.

### Issue #19 — Stable world records

* **Date** — 2027-01-01
* **Interface** — `World::records` owns a `WorldRecords` with four slots each for `Region`, `Civilization` and `Settlement`. Use `RegionId`, `CivilizationId` and `SettlementId` for their respective lookups. Reads return optional copies. Each collection exposes a count.
* **Behavior** — `add_region` and `add_civilization` accept keys from 1 through 65,535. Only `RecordStatus::Added` changes the world. Rejections distinguish invalid, duplicate and excess entries in that order. Settlement storage stays empty until placement in #20. See [ADR-0004](docs/adr/0004-world-records.md).
* **Verification** — `cmake --build build --target test_world_records` builds the headless test. `ctest --test-dir build -R '^world_records$' --output-on-failure --no-tests=error` checks sparse IDs, capacity, rejection, copy independence and season rollover.

### Issue #20 — Settlement placement and ownership

* **Date** — 2027-01-01
* **Interface** — `WorldRecords::place_settlement(Settlement)` returns a `PlacementStatus`. Only `Placed` changes the world. `settlement_in(RegionId)` returns an optional copy of the occupant. Confirm `region(id)` exists before interpreting an empty result as a vacant site.
* **Behavior** — Each town needs a unique nonzero ID, a registered region and a registered governing civilization. A civilization may govern several towns. Each region holds at most one town. After validating the ID and references, placement reports `Full` before `OccupiedRegion`.
* **Verification** — `cmake --build build --target test_settlement_placement` builds the headless test. `ctest --test-dir build -R '^settlement_placement$' --output-on-failure --no-tests=error` checks ownership, rejection order, retry, copies and season transitions.

### Issue #21 — Alder Valley starting layout

* **Date** — 2027-01-01
* **Interface** — `game_core::make_alder_valley(std::uint32_t seed)` returns a complete `std::optional<SeasonState>` or `std::nullopt` if setup fails. In `game_core::alder_valley`, `locations` fixes the four region keys and names. `ferry_links` lists the two bidirectional legs through Crosswater.
* **Behavior** — Reedbank, Crosswater and Ironfell start under separate governments. South Ford starts registered and vacant. Read occupancy from each world's records. Setup preserves the initial Spring 1 date, zero population and untouched random stream, with empty commands and history.
* **Verification** — `cmake --build build --target test_alder_valley` builds the headless test. `ctest --test-dir build -R '^alder_valley$' --output-on-failure --no-tests=error` checks the map, ownership, replay, copy independence and a season transition.

### Issue #22 — Alder Valley winter inputs

* **Date** — 2027-01-01
* **Interface** — In `winter_inputs.hpp`, `game_core::usual_winter_inputs()` returns an editable `WinterInputDraft` for run A. `game_core::make_alder_winter(seed, draft)` returns a `WinterScenario` owning its fresh `SeasonState` and validated `WinterInputs`, or `std::nullopt` if validation or valley setup fails.
* **Behavior** — Run A starts with a harvest of 120 sacks, local need of 80, a reserve target of 10, import demand of 30 and one capacity of 30 shared by both ferry legs. Each entry is required and accepts zero through `UINT32_MAX`. Setup preserves requests even when the harvest falls short. Grain allocation starts in M04.
* **Verification** — `cmake --build build --target test_winter_inputs` builds the headless test. `ctest --test-dir build -R '^winter_inputs$' --output-on-failure --no-tests=error` checks runs A–C, field limits, poor harvests, independent drafts, retry and seeded valley state.

### Issue #27 — Reedbank local grain allocation

* **Date** — 2027-01-01
* **Interface** — In `grain_shipment.hpp`, `game_core::allocate_local_grain(const WinterInputs &)` returns a `LocalAllocation` with `local_use`, `local_shortfall`, `reserve_kept` and `surplus` in whole sacks.
* **Behavior** — Residents eat first. Reedbank fills its reserve from the remaining harvest and leaves any surplus available for trade. Neither import demand nor ferry capacity affects this step. All five input quantities stay unchanged.
* **Verification** — `cmake --build build --target test_local_allocation` builds the headless test. `ctest --test-dir build -R '^local_allocation$' --output-on-failure --no-tests=error` checks the need and reserve thresholds, count limits, grain balance, replay and missing versus zero reserve targets.

### Issue #28 — Grain export limit

* **Date** — 2027-01-01
* **Interface** — In `grain_shipment.hpp`, `game_core::plan_grain_export(const WinterInputs &)` returns an `ExportPlan`. Its `local` field owns Reedbank's full allocation before shipping. Its `shipment` field gives the proposed cargo in whole sacks.
* **Behavior** — The smallest of Reedbank's surplus, Ironfell's demand and Crosswater's shared ferry capacity limits the shipment. Zero is valid for each limit. Planning leaves the requests and grain balances unchanged.
* **Verification** — `cmake --build build --target test_export_limit` builds the headless test. `ctest --test-dir build -R '^export_limit$' --output-on-failure --no-tests=error` checks each limit, ties, the first surplus sack, replay, count extremes and invalid capacity drafts.

### Issue #29 — Grain delivery ledger

* **Date** — 2027-01-01
* **Interface** — In `grain_shipment.hpp`, `game_core::settle_grain_shipment(const WinterInputs &)` returns a `DeliveryLedger` with the opening `local` allocation, closing `reedbank_stock`, sacks `delivered` and `ironfell_shortfall`.
* **Behavior** — One export plan determines both the debit from Reedbank and the credit to Ironfell. Closing stock includes the reserve and unsent surplus. Repeating the calculation leaves inputs and previous results unchanged.
* **Verification** — `cmake --build build --target test_delivery_ledger` builds the headless test. `ctest --test-dir build -R '^delivery_ledger$' --output-on-failure --no-tests=error` checks grain and demand balances, partial and zero shipments, count limits, missing inputs and interleaved replay.

### Issue #30 — Alder Valley winter shipment replay

* **Date** — 2027-01-01
* **Target** — The headless `winter_shipments` test runs editable drafts through `make_alder_winter` and `settle_grain_shipment` on fresh valleys at both seed limits.
* **Behavior** — README runs A, B and C deliver 30, 10 and 20 sacks, leaving Ironfell short by 0, 20 and 10. Raising the harvest from 90 to 91 sends the first sack. Reordered runs and a retry after a missing reserve check that inputs and starting state stay independent.
* **Verification** — `cmake --build build --target test_winter_shipments` builds the test. `ctest --test-dir build -R '^winter_shipments$' --output-on-failure --no-tests=error` checks every request, ledger field, grain and demand balance, and the untouched valley state.

### Issue #35 — Opt-in SDL3 desktop target

* **Date** — 2027-01-01
* **Build** — `cmake -S . -B build/desktop -G Ninja -DCIV_SIM_BUILD_DESKTOP=ON` enables `platform_sdl3` and `civ_sim`. The default build remains headless. The desktop build prefers installed SDL3 and falls back to release 3.4.22. See [ADR-0005](docs/adr/0005-desktop-build.md) for offline options.
* **Interface** — `platform_sdl3::run_desktop(int argc, char **argv)` checks the linked SDL3 version and builds Alder Valley with the default seed. Both plain startup and `--check-runtime` currently exit without opening a window.
* **Verification** — `cmake --build build/desktop -j` and `ctest --test-dir build/desktop -R '^desktop_target$' --output-on-failure --no-tests=error` check startup, target isolation, builds with and without tests, and the offline failure diagnostic.

### Issue #36 — SDL3 window lifecycle

* **Date** — 2027-01-01
* **Interface** — In `desktop.hpp`, `platform_sdl3::DesktopWindow` owns video, one resizable window and its renderer. Call `open(width, height)`, `pump(const game_core::World &)` and `close()` on the main thread. A pump returns `WindowStep::Running`, `Closed` or `Failed`.
* **Behavior** — `civ_sim` opens a 960 × 540 window, clears the drawable on demand and waits for events between updates. Resize, restore and exposure request a redraw. Minimized windows defer drawing. `civ_sim --check-runtime` stays display-free.
* **Verification** — `cmake --build build/desktop --target test_window_lifecycle` and `ctest --test-dir build/desktop -R '^window_lifecycle$' --output-on-failure --no-tests=error` verify presented frames, event handling, cleanup and retries after startup failures.

### Issue #37 — Alder Valley map

* **Date** — 2027-01-01
* **Interface** — `src/platform_sdl3/valley_view.hpp` exposes `platform_sdl3::draw_valley(SDL_Renderer &, const game_core::World &)` and the immutable `valley_layout`. Each `SiteMarker` pairs a region ID with its bounds on the 960 × 540 logical canvas. SDL keeps that coordinate space active for overlays and picking.
* **Behavior** — The window draws the river, both ferry legs, three town emblems and the vacant South Ford. Occupancy comes from the supplied world. Missing regions fail before presentation. Letterboxing preserves the layout across resizes.
* **Verification** — `cmake --build build/desktop --target test_valley_map test_window_lifecycle` and `ctest --test-dir build/desktop -R '^(valley_map|window_lifecycle)$' --output-on-failure --no-tests=error` check rendered pixels, independent copies, replay and the actual window frames.

### Issue #38 — Place names and selection brackets

* **Date** — 2027-01-01
* **Interface** — In `src/platform_sdl3/valley_labels.hpp`, call `platform_sdl3::draw_labels(renderer, world, selected)` after `draw_valley` with the same snapshot. An optional `game_core::RegionId` marks one registered site. The window starts with `std::nullopt`.
* **Behavior** — The embedded 5 × 7 bitmap font labels all four sites, including vacant South Ford. Gold corner brackets leave the marker visible. Invalid keys, missing sites or unsupported glyphs fail before the overlay draws. The caller presents only a successful frame.
* **Verification** — `cmake --build build/desktop --target test_town_labels test_window_lifecycle` and `ctest --test-dir build/desktop -R '^(town_labels|window_lifecycle)$' --output-on-failure --no-tests=error` check complete names at four output sizes, selection, rejection, replay and window presentation.

### Issue #39 — Location picker and resized click selection

* **Date** — 2027-01-01
* **Build** — `platform_sdl3` now links `game_core` publicly so consumers including `desktop.hpp` resolve `game_core::RegionId` without leaking SDL3 into `game_core`. Desktop tests add `test_location_picker` / `location_picker` in an isolated `location-picker` scratch directory.
* **Interface** — In `src/platform_sdl3/desktop.hpp`, `platform_sdl3::pick_location(float logical_x, float logical_y) noexcept` tests half-open marker bounds in `valley_layout` and returns an optional `game_core::RegionId`. `DesktopWindow::selected_region() const noexcept` exposes per-window selection. `platform_sdl3::detail::set_coordinate_mapper` provides a test hook defaulting to `SDL_RenderCoordinatesFromWindow`.
* **Behavior** — `DesktopWindow::open` configures 960 × 540 letterbox presentation and clears selection. Primary clicks convert once via `SDL_RenderCoordinatesFromWindow`, validate matched keys against `world.records.region`, preserve selection across resizes and repeat clicks, clear on empty map clicks, ignore letterbox bars, releases, non-primary buttons, foreign windows and minimized/empty windows, and report conversion or absent-region errors via `WindowStep::Failed` without committing a false selection.
* **Verification** — `cmake --build build/desktop --target test_location_picker` and `ctest --test-dir build/desktop -R '^location_picker$' --output-on-failure --no-tests=error` verify exact half-open bounds, starting/wide/tall resizes, rendered highlights, high-DPI coordinate scaling, error rejection, reopen clearing and untouched simulation state.

### Issue #45 — Paused winter harvest and reserve controls

* **Date** — 2027-01-01
* **Build** — Added `src/game_core/winter_session.cpp` to `game_core` and `src/platform_sdl3/winter_hud.cpp` to `platform_sdl3`. Added headless `test_winter_session_controls` / `winter_session_controls` and desktop `test_winter_controls` / `winter_controls` (in an isolated `winter-controls` directory).
* **Interface** — `src/game_core/winter_session.hpp` exposes `WinterPhase`, `WinterEditStatus`, `WinterSession`, `make_winter_session(seed)`, `set_winter_harvest` and `set_winter_reserve_target`. `src/platform_sdl3/winter_hud.hpp` exposes `WinterControlField`, `winter_hud_layout`, `draw_hud_text`, `draw_winter_controls`, `handle_winter_hud_click` and `handle_winter_hud_key`. `DesktopWindow` adds `pump(game_core::WinterSession &)` and `focused_control() const noexcept` while keeping `pump(const game_core::World &)` unchanged.
* **Behavior** — `make_winter_session` opens paused in Spring Year 1 with run A defaults (`120`, `80`, `10`, `30`, `30`). Edits succeed only while `Paused`, keep `std::nullopt` distinct from explicit `0` and reject negative or `> UINT32_MAX` counts fail-closed. The top HUD bar (`y in [21, 84)`) stays clear of all valley markers, brackets and labels, supports `-10`/`+10` steppers and focused digit/Backspace/Escape input across resizes without disturbing map selection, and leaves `SeasonState` untouched.
* **Verification** — `ctest --test-dir build -R '^winter_session_controls$' --output-on-failure --no-tests=error` and `ctest --test-dir build/desktop -R '^winter_controls$' --output-on-failure --no-tests=error` verify paused edits, phase locking, exact rendered pixels, resizes and state independence.

### Issue #46 — Submit paused edits and run one winter shipment

* **Date** — 2027-01-02
* **Build** — Registered headless `test_run_one_winter` / `run_one_winter` (linking only `game_core`) and desktop `test_winter_run_button` / `winter_run_button` (in an isolated `winter-run-button` directory with `TIMEOUT 15`).
* **Interface** — `src/game_core/winter_session.hpp` adds `WinterRunStatus` (`Completed`, `AlreadyCompleted`, `InvalidInputs`, `SeasonFailed`) and transactional `run_one_winter(WinterSession &) noexcept`. `src/platform_sdl3/winter_hud.hpp` adds `WinterHudClickResult`, `WinterHudLayout::run_button` (`{678, 44, 128, 30}`), and `input_error` parameters on HUD draw/click/key handlers. `DesktopWindow` adds `has_input_error() const noexcept`.
* **Behavior** — `run_one_winter` checks `WinterPhase::Paused`, validates via `make_alder_winter`, settles via `settle_grain_shipment`, advances one season via `advance_season(..., 0U, nullptr)`, and commits `state`, `committed_inputs`, `ledger` and `WinterPhase::Completed` atomically without touching the random stream or town records. Clicking **Run Winter** shows inline terracotta `"Fix missing input"` on `InvalidInputs` (cleared on edit or valid run), locks controls and stays idempotent on repeat clicks while preserving `selected_region()`, and reports `SeasonFailed` through `WindowStep::Failed`.
* **Verification** — `ctest --test-dir build -R '^run_one_winter$' --output-on-failure --no-tests=error` and `ctest --test-dir build/desktop -R '^winter_run_button$' --output-on-failure --no-tests=error` verify pinned runs A–C, thresholds `90`/`91`, missing-input recovery, idempotency, resizes (`960 × 540`, `1440 × 600`, `640 × 640`) and `SeasonFailed` rollback.

### Issue #47 — Per-town winter results summary and panel

* **Date** — 2027-01-02
* **Build** — Added `src/platform_sdl3/winter_results.cpp` to `platform_sdl3`. Registered headless `test_winter_results_summary` / `winter_results_summary` (linking only `game_core`) and desktop `test_results_panel` / `results_panel` (in an isolated `results-panel` directory with `TIMEOUT 15`).
* **Interface** — `src/game_core/winter_session.hpp` adds `TownWinterRole` (`Exporter`, `FerryPort`, `Importer`, `VacantCrossing`), `TownWinterSummary` (`region`, `role`, `eaten`, `held`, `delivered`, `missing`, `ferry_capacity`) and `summarize_town_winter(const WinterSession &, RegionId) noexcept`. `src/platform_sdl3/winter_results.hpp` exposes `results_panel_bounds(RegionId) noexcept`, `winter_results_contains(...) noexcept` and `draw_winter_results(SDL_Renderer &, const WinterSession &, std::optional<RegionId>)`.
* **Behavior** — `summarize_town_winter` maps settled `DeliveryLedger` and `WinterInputs` totals strictly by typed `RegionId` and returns `std::nullopt` when paused, unsettled, zero, unknown or unregistered. `draw_winter_results` hides the panel while paused or unselected, fails closed before drawing on invalid selections, anchors a `258 × 128` panel beside each site inside `[12, 948) × [90, 528)` clear of the HUD bar and all four markers, brackets and nameplates, avoids highlight gold (`0xffd549`), and preserves `selected_region()` when clicked.
* **Verification** — `ctest --test-dir build -R '^winter_results_summary$' --output-on-failure --no-tests=error` and `ctest --test-dir build/desktop -R '^results_panel$' --output-on-failure --no-tests=error` verify runs A–C, famine (`50 < 80`), `UINT32_MAX` conservation, rendered bitmap labels/digits across `960 × 540`, `1440 × 600` and `640 × 640`, non-overlap, click preservation and fail-closed pixel immutability.

### Issue #48 — Preharvest winter reset and Try Again button

* **Date** — 2027-01-02
* **Build** — Registered headless `test_winter_reset` / `winter_reset` (linking only `game_core`) and desktop `test_winter_try_again` / `winter_try_again` (in an isolated `winter-try-again` directory with `TIMEOUT 15`).
* **Interface** — `src/game_core/winter_session.hpp` adds `ResetInputs` (`KeepDraft`, `RestoreUsual`) and `reset_winter_session(WinterSession &, ResetInputs) noexcept`. `src/platform_sdl3/winter_hud.hpp` adds `WinterHudClickResult::ResetFailed` and `WinterHudLayout::try_again_button` (`{812, 44, 116, 30}`).
* **Behavior** — `reset_winter_session` rebuilds a fresh opening Spring Year 1 Alder Valley from `opening_seed` (zero population, original records, empty queue/history, untouched RNG), returns to `WinterPhase::Paused`, clears `committed_inputs` and `ledger`, and keeps or restores `draft` according to `ResetInputs`. Clicking **Try Again** invokes `reset_winter_session(..., ResetInputs::KeepDraft)`, clears focus and stale input errors, preserves `selected_region()` with intact gold brackets while removing the results panel, unlocks Harvest/Reserve and **Run Winter**, stays idempotent while cleanly paused, and reports failures via `WindowStep::Failed`.
* **Verification** — `ctest --test-dir build -R '^winter_reset$' --output-on-failure --no-tests=error` and `ctest --test-dir build/desktop -R '^winter_try_again$' --output-on-failure --no-tests=error` verify zero-carryover B -> C -> A chains across seeds (`0`, `5489`, `UINT32_MAX`), panel teardown, bracket preservation, error clearing, ignored inputs and resizes (`960 × 540`, `1440 × 600`, `640 × 640`).
