#include "alder_valley.hpp"
#include "winter_session.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>

namespace {

namespace valley = game_core::alder_valley;

using game_core::ResetInputs;
using game_core::SeasonState;
using game_core::WinterEditStatus;
using game_core::WinterPhase;
using game_core::WinterRunStatus;
using game_core::WinterSession;
using game_core::World;

/**
 * @brief Verify two SeasonState snapshots are bit-identical across every field.
 * @param actual Session state after reset.
 * @param expected Fresh opening Alder Valley baseline for the same seed.
 * @return False if date, population, records, queue, history or RNG differ.
 */
[[nodiscard]] bool same_opening_state(const SeasonState &actual,
                                      const SeasonState &expected) {
  for (const auto &site : valley::locations) {
    const auto town = actual.world.records.settlement_in(site.region);
    const auto base = expected.world.records.settlement_in(site.region);
    if (!actual.world.records.region(site.region) ||
        town.has_value() != base.has_value() ||
        (town && (!actual.world.records.civilization(town->owner) ||
                  town->owner.value != base->owner.value ||
                  town->id.value != base->id.value))) {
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
 * @brief Confirm no site produces a summary after a reset to Paused.
 * @param session Reset winter session.
 * @return True only when all four sites return std::nullopt.
 */
[[nodiscard]] bool all_summaries_empty(const WinterSession &session) noexcept {
  for (const auto &site : valley::locations) {
    if (game_core::summarize_town_winter(session, site.region).has_value()) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Run B, mutate state, reset with KeepDraft and verify exact opening
 *        state across seeds 0, default (5489) and UINT32_MAX.
 * @return False on any carryover, draft corruption or RNG drift.
 */
[[nodiscard]] bool check_keep_draft_across_seeds() {
  const std::uint32_t seeds[]{0U, World{}.seed,
                              std::numeric_limits<std::uint32_t>::max()};
  for (const std::uint32_t seed : seeds) {
    auto session = game_core::make_winter_session(seed);
    const auto baseline = game_core::make_alder_valley(seed);
    if (!session || !baseline ||
        game_core::set_winter_harvest(*session, 100) !=
            WinterEditStatus::Applied ||
        game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
        !session->ledger || session->ledger->delivered != 10U ||
        session->ledger->ironfell_shortfall != 20U) {
      return false;
    }
    // Mutate population and draw from RNG to confirm reset wipes all changes.
    session->state.world.population = 77U;
    (void)game_core::next_random(session->state.world);
    if (!game_core::reset_winter_session(*session, ResetInputs::KeepDraft) ||
        session->phase != WinterPhase::Paused ||
        session->committed_inputs.has_value() || session->ledger.has_value() ||
        !all_summaries_empty(*session) ||
        session->draft.harvest != std::optional<std::int64_t>{100} ||
        session->draft.reserve_target != std::optional<std::int64_t>{10} ||
        session->draft.local_need != std::optional<std::int64_t>{80} ||
        session->draft.import_demand != std::optional<std::int64_t>{30} ||
        session->draft.ferry_capacity != std::optional<std::int64_t>{30} ||
        !same_opening_state(session->state, *baseline)) {
      std::cerr << "KeepDraft reset failed for seed " << seed << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify B -> KeepDraft reset -> C -> RestoreUsual reset -> A yields
 *        exact independent ledgers with zero carryover.
 * @return False if any chained run or RestoreUsual field mismatches.
 */
[[nodiscard]] bool check_restore_usual_and_chain() {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session ||
      game_core::set_winter_harvest(*session, 100) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->ledger || session->ledger->delivered != 10U ||
      session->ledger->ironfell_shortfall != 20U) {
    return false;
  }
  // Reset keeping Run B draft, lower reserve to 0, and run Run C (20/10).
  if (!game_core::reset_winter_session(*session, ResetInputs::KeepDraft) ||
      game_core::set_winter_reserve_target(*session, 0) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->ledger || session->ledger->delivered != 20U ||
      session->ledger->ironfell_shortfall != 10U ||
      session->state.history.size() != 1U) {
    std::cerr << "Chained B -> reset -> C failed\n";
    return false;
  }
  // Restore usual run A defaults (120/80/10/30/30) and run Run A (30/0).
  if (!game_core::reset_winter_session(*session, ResetInputs::RestoreUsual) ||
      session->draft.harvest != std::optional<std::int64_t>{120} ||
      session->draft.local_need != std::optional<std::int64_t>{80} ||
      session->draft.reserve_target != std::optional<std::int64_t>{10} ||
      session->draft.import_demand != std::optional<std::int64_t>{30} ||
      session->draft.ferry_capacity != std::optional<std::int64_t>{30} ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->ledger || session->ledger->delivered != 30U ||
      session->ledger->ironfell_shortfall != 0U ||
      session->state.history.size() != 1U) {
    std::cerr << "RestoreUsual or chained C -> reset -> A failed\n";
    return false;
  }
  return true;
}

/**
 * @brief Verify repeated resets while already Paused stay idempotent and keep
 *        std::nullopt distinct from explicit zero under KeepDraft.
 * @return False if repeated resets alter draft or opening state.
 */
[[nodiscard]] bool check_idempotent_paused_reset() {
  auto session = game_core::make_winter_session(World{}.seed);
  const auto baseline = game_core::make_alder_valley(World{}.seed);
  if (!session || !baseline ||
      game_core::set_winter_harvest(*session, std::nullopt) !=
          WinterEditStatus::Applied ||
      game_core::set_winter_reserve_target(*session, 0) !=
          WinterEditStatus::Applied) {
    return false;
  }
  for (int i = 0; i < 2; ++i) {
    if (!game_core::reset_winter_session(*session, ResetInputs::KeepDraft) ||
        session->phase != WinterPhase::Paused ||
        session->draft.harvest.has_value() ||
        session->draft.reserve_target != std::optional<std::int64_t>{0} ||
        !same_opening_state(session->state, *baseline)) {
      std::cerr << "Paused KeepDraft reset was not idempotent\n";
      return false;
    }
  }
  for (int i = 0; i < 2; ++i) {
    if (!game_core::reset_winter_session(*session, ResetInputs::RestoreUsual) ||
        session->phase != WinterPhase::Paused ||
        session->draft.harvest != std::optional<std::int64_t>{120} ||
        session->draft.reserve_target != std::optional<std::int64_t>{10} ||
        !same_opening_state(session->state, *baseline)) {
      std::cerr << "Paused RestoreUsual reset was not idempotent\n";
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Exercise reset_winter_session across KeepDraft, RestoreUsual, chained
 *        A/B/C runs and idempotent paused resets without SDL3.
 * @return EXIT_SUCCESS only when every invariant passes even under NDEBUG.
 */
int main() {
  if (!check_keep_draft_across_seeds() || !check_restore_usual_and_chain() ||
      !check_idempotent_paused_reset()) {
    std::cerr << "Core winter_reset verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
