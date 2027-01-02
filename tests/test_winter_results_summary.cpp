#include "alder_valley.hpp"
#include "winter_session.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>

namespace {

namespace valley = game_core::alder_valley;

using game_core::RegionId;
using game_core::TownWinterRole;
using game_core::TownWinterSummary;
using game_core::WinterEditStatus;
using game_core::WinterPhase;
using game_core::WinterRunStatus;
using game_core::WinterSession;
using game_core::World;
using game_core::WorldRecords;

/** @brief Expected per-town grain summary for one winter run. */
struct SummaryCase {
  std::int64_t harvest{};
  std::int64_t reserve_target{};
  TownWinterSummary reedbank{};
  TownWinterSummary crosswater{};
  TownWinterSummary ironfell{};
  TownWinterSummary south_ford{};
};

/**
 * @brief Compare two TownWinterSummary records across every field.
 * @param actual Summary returned by summarize_town_winter.
 * @param expected Pinned reference summary.
 * @return True only when region, role, all four grain totals and capacity
 * match.
 */
[[nodiscard]] bool same_summary(const TownWinterSummary &actual,
                                const TownWinterSummary &expected) noexcept {
  return actual.region.value == expected.region.value &&
         actual.role == expected.role && actual.eaten == expected.eaten &&
         actual.held == expected.held &&
         actual.delivered == expected.delivered &&
         actual.missing == expected.missing &&
         actual.ferry_capacity == expected.ferry_capacity;
}

/**
 * @brief Run one scenario and check all four sites plus 64-bit conservation.
 * @param tc Harvest/reserve inputs and expected per-town summaries.
 * @return False if run_one_winter, any site summary or conservation fails.
 */
[[nodiscard]] bool verify_case(const SummaryCase &tc) {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session ||
      game_core::set_winter_harvest(*session, tc.harvest) !=
          WinterEditStatus::Applied ||
      game_core::set_winter_reserve_target(*session, tc.reserve_target) !=
          WinterEditStatus::Applied ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed ||
      !session->committed_inputs) {
    return false;
  }
  const auto rb = game_core::summarize_town_winter(*session, valley::reedbank);
  const auto cw =
      game_core::summarize_town_winter(*session, valley::crosswater);
  const auto inf = game_core::summarize_town_winter(*session, valley::ironfell);
  const auto sf =
      game_core::summarize_town_winter(*session, valley::south_ford);
  if (!rb || !cw || !inf || !sf || !same_summary(*rb, tc.reedbank) ||
      !same_summary(*cw, tc.crosswater) || !same_summary(*inf, tc.ironfell) ||
      !same_summary(*sf, tc.south_ford)) {
    std::cerr << "Summary mismatch for harvest " << tc.harvest << " reserve "
              << tc.reserve_target << '\n';
    return false;
  }
  // Check exact 64-bit conservation for Reedbank harvest/need and Ironfell
  // import demand without 32-bit overflow at UINT32_MAX.
  const auto &inputs = *session->committed_inputs;
  const std::uint64_t rb_grain = static_cast<std::uint64_t>(rb->eaten) +
                                 static_cast<std::uint64_t>(rb->held) +
                                 static_cast<std::uint64_t>(rb->delivered);
  const std::uint64_t rb_need = static_cast<std::uint64_t>(rb->eaten) +
                                static_cast<std::uint64_t>(rb->missing);
  const std::uint64_t inf_demand = static_cast<std::uint64_t>(inf->delivered) +
                                   static_cast<std::uint64_t>(inf->missing);
  return rb_grain == static_cast<std::uint64_t>(inputs.harvest) &&
         rb_need == static_cast<std::uint64_t>(inputs.local_need) &&
         inf_demand == static_cast<std::uint64_t>(inputs.import_demand);
}

/**
 * @brief Pin runs A, B, C, poor-harvest famine (50 < 80), zero and UINT32_MAX.
 * @return False if any pinned town summary or balance fails.
 */
[[nodiscard]] bool check_pinned_summaries() {
  constexpr std::uint32_t max_u32 = std::numeric_limits<std::uint32_t>::max();
  constexpr TownWinterSummary sf_zero{
      valley::south_ford, TownWinterRole::VacantCrossing, 0U, 0U, 0U, 0U, 0U};
  const SummaryCase cases[]{
      // Run A (120/10): Reedbank 80 eaten, 10 held, 30 delivered; Ironfell
      // 30/0.
      {120,
       10,
       {valley::reedbank, TownWinterRole::Exporter, 80U, 10U, 30U, 0U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 30U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 30U, 0U, 0U},
       sf_zero},
      // Run B (100/10): Reedbank holds 10, sends 10; Ironfell missing 20.
      {100,
       10,
       {valley::reedbank, TownWinterRole::Exporter, 80U, 10U, 10U, 0U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 10U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 10U, 20U, 0U},
       sf_zero},
      // Run C (100/0): Reedbank holds 0, sends 20; Ironfell missing 10.
      {100,
       0,
       {valley::reedbank, TownWinterRole::Exporter, 80U, 0U, 20U, 0U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 20U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 20U, 10U, 0U},
       sf_zero},
      // Famine (50 < 80): Reedbank eats 50, misses 30; Ironfell misses 30.
      {50,
       10,
       {valley::reedbank, TownWinterRole::Exporter, 50U, 0U, 0U, 30U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 0U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 0U, 30U, 0U},
       sf_zero},
      // Zero harvest (0/0): Reedbank misses full 80 local need.
      {0,
       0,
       {valley::reedbank, TownWinterRole::Exporter, 0U, 0U, 0U, 80U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 0U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 0U, 30U, 0U},
       sf_zero},
      // UINT32_MAX harvest: 80 eaten, 30 delivered, UINT32_MAX - 110 held.
      {static_cast<std::int64_t>(max_u32),
       10,
       {valley::reedbank, TownWinterRole::Exporter, 80U, max_u32 - 110U, 30U,
        0U, 0U},
       {valley::crosswater, TownWinterRole::FerryPort, 0U, 0U, 30U, 0U, 30U},
       {valley::ironfell, TownWinterRole::Importer, 0U, 0U, 30U, 0U, 0U},
       sf_zero}};
  for (const auto &tc : cases) {
    if (!verify_case(tc)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify paused, unsettled, zero, unknown and unregistered queries fail
 *        closed with std::nullopt.
 * @return False if any invalid summary query succeeds.
 */
[[nodiscard]] bool check_fail_closed_rejections() {
  auto paused = game_core::make_winter_session(World{}.seed);
  if (!paused) {
    return false;
  }
  // Paused sessions must reject every valley site.
  for (const auto &site : valley::locations) {
    if (game_core::summarize_town_winter(*paused, site.region).has_value()) {
      std::cerr << "Paused session returned a town summary\n";
      return false;
    }
  }
  // Completed sessions missing a ledger or committed inputs must reject.
  auto completed = *paused;
  if (game_core::run_one_winter(completed) != WinterRunStatus::Completed) {
    return false;
  }
  WinterSession no_ledger = completed;
  no_ledger.ledger.reset();
  WinterSession no_inputs = completed;
  no_inputs.committed_inputs.reset();
  if (game_core::summarize_town_winter(no_ledger, valley::reedbank)
          .has_value() ||
      game_core::summarize_town_winter(no_inputs, valley::reedbank)
          .has_value()) {
    std::cerr << "Unsettled completed session returned a summary\n";
    return false;
  }
  // Zero and unknown region IDs must fail closed.
  for (const RegionId bad :
       {RegionId{0U}, RegionId{5U}, RegionId{99U}, RegionId{65535U}}) {
    if (game_core::summarize_town_winter(completed, bad).has_value()) {
      std::cerr << "Invalid region ID returned a summary: " << bad.value
                << '\n';
      return false;
    }
  }
  // Unregistered Alder Valley sites and non-valley registered IDs must reject.
  WorldRecords partial{};
  if (partial.add_region(valley::reedbank) != game_core::RecordStatus::Added ||
      partial.add_region(RegionId{7U}) != game_core::RecordStatus::Added) {
    return false;
  }
  completed.state.world.records = partial;
  return game_core::summarize_town_winter(completed, valley::reedbank)
             .has_value() &&
         !game_core::summarize_town_winter(completed, valley::ironfell)
              .has_value() &&
         !game_core::summarize_town_winter(completed, RegionId{7U}).has_value();
}

} // namespace

/**
 * @brief Exercise summarize_town_winter across valid runs and fail-closed
 *        rejections without SDL3.
 * @return EXIT_SUCCESS only when every invariant passes even under NDEBUG.
 */
int main() {
  if (!check_pinned_summaries() || !check_fail_closed_rejections()) {
    std::cerr << "Core winter results summary check failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
