#include "alder_valley.hpp"
#include "winter_session.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>

namespace {

using game_core::DeliveryLedger;
using game_core::EventKind;
using game_core::Season;
using game_core::SeasonState;
using game_core::WinterEditStatus;
using game_core::WinterInputs;
using game_core::WinterPhase;
using game_core::WinterRunStatus;
using game_core::WinterSession;
using game_core::World;
using game_core::WorldDate;

/** @brief Pinned winter scenario input pair and expected delivery outcomes. */
struct RunCase {
  std::int64_t harvest{};
  std::int64_t reserve_target{};
  std::uint32_t expected_delivered{};
  std::uint32_t expected_shortfall{};
};

/**
 * @brief Verify Alder Valley records and RNG stream match an opening baseline.
 * @param actual World to validate.
 * @param baseline Fresh opening valley world for the same seed.
 * @return False if any region, town, government or RNG draw diverged.
 */
[[nodiscard]] bool same_valley_and_rng(const World &actual,
                                       const World &baseline) {
  for (const auto &site : game_core::alder_valley::locations) {
    const auto town = actual.records.settlement_in(site.region);
    const auto base = baseline.records.settlement_in(site.region);
    if (!actual.records.region(site.region) ||
        town.has_value() != base.has_value() ||
        (town && (!actual.records.civilization(town->owner) ||
                  town->owner.value != base->owner.value ||
                  town->id.value != base->id.value))) {
      return false;
    }
  }
  World actual_rng = actual;
  World baseline_rng = baseline;
  return actual.records.region_count() == baseline.records.region_count() &&
         actual.records.civilization_count() ==
             baseline.records.civilization_count() &&
         actual.records.settlement_count() ==
             baseline.records.settlement_count() &&
         actual.population == baseline.population &&
         actual.seed == baseline.seed &&
         actual.random_engine == baseline.random_engine &&
         game_core::next_random(actual_rng) ==
             game_core::next_random(baseline_rng) &&
         game_core::next_random(actual_rng) ==
             game_core::next_random(baseline_rng);
}

/**
 * @brief Compare two DeliveryLedger values field by field.
 * @param actual Ledger published by run_one_winter.
 * @param expected Canonical ledger from settle_grain_shipment.
 * @return True only when every allocation and closing balance matches.
 */
[[nodiscard]] bool same_ledger(const DeliveryLedger &actual,
                               const DeliveryLedger &expected) noexcept {
  return actual.local.local_use == expected.local.local_use &&
         actual.local.local_shortfall == expected.local.local_shortfall &&
         actual.local.reserve_kept == expected.local.reserve_kept &&
         actual.local.surplus == expected.local.surplus &&
         actual.reedbank_stock == expected.reedbank_stock &&
         actual.delivered == expected.delivered &&
         actual.ironfell_shortfall == expected.ironfell_shortfall;
}

/**
 * @brief Verify 64-bit grain, local-need and import-demand conservation.
 * @param inputs Committed validated winter quantities.
 * @param ledger Completed delivery ledger.
 * @return True only when every whole-sack balance holds without overflow.
 */
[[nodiscard]] bool balanced_ledger(const WinterInputs &inputs,
                                   const DeliveryLedger &ledger) noexcept {
  const std::uint64_t reedbank_total =
      static_cast<std::uint64_t>(ledger.local.local_use) +
      static_cast<std::uint64_t>(ledger.reedbank_stock) +
      static_cast<std::uint64_t>(ledger.delivered);
  const std::uint64_t need_total =
      static_cast<std::uint64_t>(ledger.local.local_use) +
      static_cast<std::uint64_t>(ledger.local.local_shortfall);
  const std::uint64_t demand_total =
      static_cast<std::uint64_t>(ledger.delivered) +
      static_cast<std::uint64_t>(ledger.ironfell_shortfall);
  return reedbank_total == static_cast<std::uint64_t>(inputs.harvest) &&
         need_total == static_cast<std::uint64_t>(inputs.local_need) &&
         demand_total == static_cast<std::uint64_t>(inputs.import_demand);
}

/**
 * @brief Confirm two SeasonState snapshots are completely identical.
 * @param actual Observed state after a rejected call.
 * @param expected Snapshot captured before the rejected call.
 * @return False if date, records, RNG, pending queue or history changed.
 */
[[nodiscard]] bool same_state(const SeasonState &actual,
                              const SeasonState &expected) {
  if (actual.world.date.year != expected.world.date.year ||
      actual.world.date.season != expected.world.date.season ||
      actual.pending.size() != expected.pending.size() ||
      actual.history.size() != expected.history.size() ||
      actual.history.truncated() != expected.history.truncated() ||
      !same_valley_and_rng(actual.world, expected.world)) {
    return false;
  }
  for (std::size_t i = 0U; i < expected.history.size(); ++i) {
    const auto a = actual.history.at(i);
    const auto b = expected.history.at(i);
    if (!a || !b || a->kind != b->kind || a->before != b->before ||
        a->after != b->after || a->command_index != b->command_index ||
        a->date.year != b->date.year || a->date.season != b->date.season) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Confirm post-winter season transition, history, RNG and records.
 * @param session Completed winter session.
 * @param baseline Fresh opening valley for the same seed.
 * @return False if date, history entry, RNG or valley records diverge.
 */
[[nodiscard]] bool verify_completed_state(const WinterSession &session,
                                          const SeasonState &baseline) {
  constexpr WorldDate opening_date{1U, Season::Spring};
  constexpr WorldDate summer_date{1U, Season::Summer};
  const auto event = session.state.history.at(0U);
  return session.phase == WinterPhase::Completed &&
         game_core::compare_dates(session.state.world.date, summer_date) ==
             game_core::DateOrder::Same &&
         session.state.pending.size() == 0U &&
         session.state.history.size() == 1U &&
         !session.state.history.truncated() && event.has_value() &&
         event->kind == EventKind::SeasonCompleted &&
         game_core::compare_dates(event->date, opening_date) ==
             game_core::DateOrder::Same &&
         event->before == 0U && event->after == 0U &&
         !event->command_index.has_value() &&
         same_valley_and_rng(session.state.world, baseline.world);
}

/**
 * @brief Pin runs A, B, C, thresholds 90/91, zero and UINT32_MAX across seeds.
 * @return False if any ledger, conservation check, history or RNG fails.
 */
[[nodiscard]] bool check_pinned_runs() {
  constexpr auto max_u32 =
      static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
  // Runs A (120/10), B (100/10), C (100/0), thresholds 90/91, 0 and UINT32_MAX.
  const RunCase cases[]{{120, 10, 30U, 0U},    {100, 10, 10U, 20U},
                        {100, 0, 20U, 10U},    {90, 10, 0U, 30U},
                        {91, 10, 1U, 29U},     {0, 0, 0U, 30U},
                        {max_u32, 10, 30U, 0U}};
  const std::uint32_t seeds[]{0U, World{}.seed,
                              std::numeric_limits<std::uint32_t>::max()};
  for (const std::uint32_t seed : seeds) {
    const auto baseline = game_core::make_alder_valley(seed);
    if (!baseline) {
      return false;
    }
    for (const auto &tc : cases) {
      auto session = game_core::make_winter_session(seed);
      if (!session ||
          game_core::set_winter_harvest(*session, tc.harvest) !=
              WinterEditStatus::Applied ||
          game_core::set_winter_reserve_target(*session, tc.reserve_target) !=
              WinterEditStatus::Applied ||
          game_core::run_one_winter(*session) != WinterRunStatus::Completed) {
        std::cerr << "Pinned run failed to execute for harvest " << tc.harvest
                  << '\n';
        return false;
      }
      if (!session->committed_inputs || !session->ledger) {
        return false;
      }
      const auto &inputs = *session->committed_inputs;
      const auto canonical = game_core::settle_grain_shipment(inputs);
      if (inputs.harvest != static_cast<std::uint32_t>(tc.harvest) ||
          inputs.reserve_target !=
              static_cast<std::uint32_t>(tc.reserve_target) ||
          inputs.local_need != 80U || inputs.import_demand != 30U ||
          inputs.ferry_capacity != 30U ||
          !same_ledger(*session->ledger, canonical) ||
          session->ledger->delivered != tc.expected_delivered ||
          session->ledger->ironfell_shortfall != tc.expected_shortfall ||
          !balanced_ledger(inputs, *session->ledger) ||
          !verify_completed_state(*session, *baseline)) {
        std::cerr << "Pinned ledger or state mismatch for harvest "
                  << tc.harvest << " reserve " << tc.reserve_target << '\n';
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Verify missing harvest/reserve and invalid drafts fail closed with
 *        zero mutation and succeed on retry after supplying explicit 0.
 * @return False on any missing-input acceptance, partial write or retry error.
 */
[[nodiscard]] bool check_invalid_inputs_and_retry() {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session) {
    return false;
  }
  const SeasonState opening = session->state;
  // Clear harvest, verify InvalidInputs leaves session untouched, retry with 0.
  if (game_core::set_winter_harvest(*session, std::nullopt) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*session) != WinterRunStatus::InvalidInputs ||
      session->phase != WinterPhase::Paused ||
      session->committed_inputs.has_value() || session->ledger.has_value() ||
      session->draft.harvest.has_value() ||
      !same_state(session->state, opening) ||
      game_core::set_winter_harvest(*session, 0) != WinterEditStatus::Applied ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->ledger || session->ledger->delivered != 0U ||
      session->ledger->ironfell_shortfall != 30U ||
      session->ledger->local.local_shortfall != 80U) {
    std::cerr << "Missing-harvest fail-closed or zero-retry check failed\n";
    return false;
  }
  // Clear reserve on harvest 100, verify InvalidInputs, retry with explicit 0.
  auto run_c = game_core::make_winter_session(World{}.seed);
  if (!run_c ||
      game_core::set_winter_harvest(*run_c, 100) != WinterEditStatus::Applied ||
      game_core::set_winter_reserve_target(*run_c, std::nullopt) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*run_c) != WinterRunStatus::InvalidInputs ||
      run_c->phase != WinterPhase::Paused || run_c->ledger.has_value() ||
      !same_state(run_c->state, opening) ||
      game_core::set_winter_reserve_target(*run_c, 0) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*run_c) != WinterRunStatus::Completed ||
      !run_c->ledger || run_c->ledger->delivered != 20U ||
      run_c->ledger->ironfell_shortfall != 10U) {
    std::cerr << "Missing-reserve fail-closed or Run C retry failed\n";
    return false;
  }
  // Direct out-of-range draft mutation must still fail through
  // make_alder_winter.
  auto bad = game_core::make_winter_session(World{}.seed);
  if (!bad) {
    return false;
  }
  bad->draft.harvest = std::int64_t{-1};
  if (game_core::run_one_winter(*bad) != WinterRunStatus::InvalidInputs ||
      bad->phase != WinterPhase::Paused || bad->ledger.has_value() ||
      !same_state(bad->state, opening)) {
    std::cerr << "Negative draft bypass was not rejected\n";
    return false;
  }
  bad->draft.harvest = std::int64_t{120};
  bad->draft.ferry_capacity = std::nullopt;
  return game_core::run_one_winter(*bad) == WinterRunStatus::InvalidInputs &&
         bad->phase == WinterPhase::Paused && !bad->ledger.has_value() &&
         same_state(bad->state, opening);
}

/**
 * @brief Verify idempotent second run and transactional SeasonFailed rollback.
 * @return False on double advancement, ledger mutation or partial commit.
 */
[[nodiscard]] bool check_already_completed_and_season_failed() {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->committed_inputs || !session->ledger) {
    return false;
  }
  const SeasonState after_first = session->state;
  const DeliveryLedger first_ledger = *session->ledger;
  const WinterInputs first_inputs = *session->committed_inputs;
  // Even with a cleared draft, Completed must report AlreadyCompleted first.
  session->draft.harvest = std::nullopt;
  if (game_core::run_one_winter(*session) !=
          WinterRunStatus::AlreadyCompleted ||
      session->phase != WinterPhase::Completed || !session->ledger ||
      !same_ledger(*session->ledger, first_ledger) ||
      !session->committed_inputs ||
      session->committed_inputs->harvest != first_inputs.harvest ||
      !same_state(session->state, after_first)) {
    std::cerr << "Second run_one_winter mutated completed session\n";
    return false;
  }
  // Corrupted opening dates (year 0 and UINT32_MAX Winter) must fail closed.
  const WorldDate bad_dates[]{
      {0U, Season::Spring},
      {std::numeric_limits<std::uint32_t>::max(), Season::Winter}};
  for (const WorldDate bad_date : bad_dates) {
    auto broken = game_core::make_winter_session(World{}.seed);
    if (!broken) {
      return false;
    }
    broken->state.world.date = bad_date;
    const SeasonState before = broken->state;
    if (game_core::run_one_winter(*broken) != WinterRunStatus::SeasonFailed ||
        broken->phase != WinterPhase::Paused ||
        broken->committed_inputs.has_value() || broken->ledger.has_value() ||
        !same_state(broken->state, before)) {
      std::cerr << "SeasonFailed rollback failed for year " << bad_date.year
                << '\n';
      return false;
    }
    // Restoring Spring Year 1 allows the same paused session to succeed.
    broken->state.world.date = WorldDate{1U, Season::Spring};
    if (game_core::run_one_winter(*broken) != WinterRunStatus::Completed) {
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Exercise transactional run_one_winter across valid, missing and
 *        failure paths without SDL3.
 * @return EXIT_SUCCESS only when every invariant passes even under NDEBUG.
 */
int main() {
  if (!check_pinned_runs() || !check_invalid_inputs_and_retry() ||
      !check_already_completed_and_season_failed()) {
    std::cerr << "Core run_one_winter verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
