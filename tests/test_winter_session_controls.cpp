#include "alder_valley.hpp"
#include "winter_session.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>

namespace {

using game_core::SeasonState;
using game_core::WinterEditStatus;
using game_core::WinterPhase;
using game_core::WinterSession;
using game_core::World;

/**
 * @brief Compare two SeasonState snapshots for exact simulation equality.
 * @param actual Session state to check.
 * @param expected Fresh Alder Valley baseline for the same seed.
 * @return False if date, population, records, queue, history or RNG differ.
 */
[[nodiscard]] bool same_state(const SeasonState &actual,
                              const SeasonState &expected) {
  for (const auto &site : game_core::alder_valley::locations) {
    const auto town = actual.world.records.settlement_in(site.region);
    const auto baseline = expected.world.records.settlement_in(site.region);
    if (!actual.world.records.region(site.region) ||
        town.has_value() != baseline.has_value() ||
        (town && (!actual.world.records.civilization(town->owner) ||
                  town->owner.value != baseline->owner.value ||
                  town->id.value != baseline->id.value))) {
      return false;
    }
  }
  World actual_rng = actual.world;
  World expected_rng = expected.world;
  return actual.world.records.region_count() ==
             expected.world.records.region_count() &&
         actual.world.records.civilization_count() ==
             expected.world.records.civilization_count() &&
         actual.world.records.settlement_count() ==
             expected.world.records.settlement_count() &&
         actual.world.population == expected.world.population &&
         actual.world.seed == expected.world.seed &&
         actual.world.random_engine == expected.world.random_engine &&
         game_core::compare_dates(actual.world.date, expected.world.date) ==
             game_core::DateOrder::Same &&
         game_core::next_random(actual_rng) ==
             game_core::next_random(expected_rng) &&
         game_core::next_random(actual_rng) ==
             game_core::next_random(expected_rng) &&
         actual.pending.size() == expected.pending.size() &&
         actual.history.size() == expected.history.size() &&
         actual.history.truncated() == expected.history.truncated();
}

/**
 * @brief Confirm fixed non-editable winter draft fields remain at run A values.
 * @param session Active winter session.
 * @return False if local need, import demand or ferry capacity drifted.
 */
[[nodiscard]] bool fixed_draft_fields_intact(const WinterSession &session) {
  return session.draft.local_need == std::optional<std::int64_t>{80} &&
         session.draft.import_demand == std::optional<std::int64_t>{30} &&
         session.draft.ferry_capacity == std::optional<std::int64_t>{30} &&
         !session.committed_inputs.has_value() && !session.ledger.has_value();
}

/**
 * @brief Verify make_winter_session across seed extremes and default seed.
 * @return False if defaults, phase, seed or opening valley diverge.
 */
[[nodiscard]] bool check_session_defaults() {
  const std::uint32_t seeds[]{0U, World{}.seed,
                              std::numeric_limits<std::uint32_t>::max()};
  for (const std::uint32_t seed : seeds) {
    const auto session = game_core::make_winter_session(seed);
    const auto baseline = game_core::make_alder_valley(seed);
    if (!session || !baseline || session->opening_seed != seed ||
        session->phase != WinterPhase::Paused ||
        session->draft.harvest != std::optional<std::int64_t>{120} ||
        session->draft.reserve_target != std::optional<std::int64_t>{10} ||
        !fixed_draft_fields_intact(*session) ||
        !same_state(session->state, *baseline)) {
      std::cerr << "Invalid initial WinterSession for seed " << seed << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify valid edits, explicit zero, std::nullopt clearing and out-of-
 *        range rejection for harvest and reserve target.
 * @return False on any boundary, missing-vs-zero or rollback failure.
 */
[[nodiscard]] bool check_paused_edits() {
  auto session = game_core::make_winter_session(World{}.seed);
  const auto baseline = game_core::make_alder_valley(World{}.seed);
  if (!session || !baseline) {
    return false;
  }
  constexpr auto max_u32 =
      static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
  constexpr auto min_i64 = std::numeric_limits<std::int64_t>::min();
  constexpr auto max_i64 = std::numeric_limits<std::int64_t>::max();
  // Exercise runs A/B/C, exact thresholds 90/91, zero, UINT32_MAX and clear.
  for (const std::optional<std::int64_t> val :
       {std::optional<std::int64_t>{100}, std::optional<std::int64_t>{90},
        std::optional<std::int64_t>{91}, std::optional<std::int64_t>{0},
        std::optional<std::int64_t>{max_u32}, std::optional<std::int64_t>{}}) {
    if (game_core::set_winter_harvest(*session, val) !=
            WinterEditStatus::Applied ||
        session->draft.harvest != val ||
        game_core::set_winter_reserve_target(*session, val) !=
            WinterEditStatus::Applied ||
        session->draft.reserve_target != val) {
      std::cerr << "Valid paused winter edit was rejected\n";
      return false;
    }
  }
  // Confirm explicit zero stays distinct from std::nullopt.
  if (game_core::set_winter_harvest(*session, 0) != WinterEditStatus::Applied ||
      !session->draft.harvest.has_value() || *session->draft.harvest != 0 ||
      session->draft.reserve_target.has_value()) {
    std::cerr << "Explicit zero and std::nullopt were conflated\n";
    return false;
  }
  // Restore known values and verify out-of-range edits leave them untouched.
  if (game_core::set_winter_harvest(*session, 100) !=
          WinterEditStatus::Applied ||
      game_core::set_winter_reserve_target(*session, 10) !=
          WinterEditStatus::Applied) {
    return false;
  }
  for (const std::int64_t bad :
       {std::int64_t{-1}, min_i64, max_u32 + 1, max_i64}) {
    if (game_core::set_winter_harvest(*session, bad) !=
            WinterEditStatus::OutOfRange ||
        session->draft.harvest != std::optional<std::int64_t>{100} ||
        game_core::set_winter_reserve_target(*session, bad) !=
            WinterEditStatus::OutOfRange ||
        session->draft.reserve_target != std::optional<std::int64_t>{10}) {
      std::cerr << "Out-of-range edit was not rejected cleanly: " << bad
                << '\n';
      return false;
    }
  }
  return fixed_draft_fields_intact(*session) &&
         same_state(session->state, *baseline);
}

/**
 * @brief Verify completed sessions reject every edit and copies stay isolated.
 * @return False if a completed session mutates or copies share state.
 */
[[nodiscard]] bool check_phase_lock_and_copies() {
  auto first = game_core::make_winter_session(World{}.seed);
  if (!first) {
    return false;
  }
  auto second = *first;
  if (game_core::set_winter_harvest(second, 100) != WinterEditStatus::Applied ||
      game_core::set_winter_reserve_target(second, 0) !=
          WinterEditStatus::Applied ||
      first->draft.harvest != std::optional<std::int64_t>{120} ||
      first->draft.reserve_target != std::optional<std::int64_t>{10}) {
    std::cerr << "WinterSession copy isolation failed\n";
    return false;
  }
  // Once Completed, every edit (valid, nullopt or out-of-range) must report
  // NotPaused without mutating the draft.
  second.phase = WinterPhase::Completed;
  for (const std::optional<std::int64_t> attempt :
       {std::optional<std::int64_t>{120}, std::optional<std::int64_t>{0},
        std::optional<std::int64_t>{}, std::optional<std::int64_t>{-5}}) {
    if (game_core::set_winter_harvest(second, attempt) !=
            WinterEditStatus::NotPaused ||
        second.draft.harvest != std::optional<std::int64_t>{100} ||
        game_core::set_winter_reserve_target(second, attempt) !=
            WinterEditStatus::NotPaused ||
        second.draft.reserve_target != std::optional<std::int64_t>{0}) {
      std::cerr << "Completed session accepted an edit or returned wrong "
                   "status\n";
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Exercise WinterSession initialization, paused edits and phase lock.
 * @return EXIT_SUCCESS when every core contract passes even under NDEBUG.
 */
int main() {
  if (!check_session_defaults() || !check_paused_edits() ||
      !check_phase_lock_and_copies()) {
    std::cerr << "Core winter session controls check failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
