#include "alder_valley.hpp"
#include "grain_shipment.hpp"
#include "winter_inputs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace {

namespace valley = game_core::alder_valley;
using game_core::DeliveryLedger;
using game_core::SeasonState;
using game_core::WinterInputDraft;
using game_core::WinterInputs;
using game_core::WorldRecords;

/** @brief An editable draft paired with independent whole-sack expectations. */
struct WinterCase {
  std::string_view name{};
  WinterInputDraft draft{};
  WinterInputs inputs{};
  DeliveryLedger ledger{};
};

/**
 * @brief Report the first incorrect count, including wide balance totals.
 * @param field Quantity being checked.
 * @param actual Observed sacks.
 * @param expected Fixed expectation or opening balance.
 * @return False with both counts on mismatch.
 */
[[nodiscard]] bool check_count(const std::string_view field,
                               const std::uint64_t actual,
                               const std::uint64_t expected) {
  if (actual != expected) {
    std::cerr << field << " expected " << expected << " sacks, got " << actual
              << '\n';
    return false;
  }
  return true;
}

/**
 * @brief Pin each request independently of the editable scenario draft.
 * @param actual Validated inputs of the current run.
 * @param expected Opening quantities from the example.
 * @return False with a diagnostic if any quantity differs.
 */
[[nodiscard]] bool check_inputs(const WinterInputs &actual,
                                const WinterInputs &expected) {
  return check_count("Harvest", actual.harvest, expected.harvest) &&
         check_count("Local need", actual.local_need, expected.local_need) &&
         check_count("Reserve target", actual.reserve_target,
                     expected.reserve_target) &&
         check_count("Import demand", actual.import_demand,
                     expected.import_demand) &&
         check_count("Ferry capacity", actual.ferry_capacity,
                     expected.ferry_capacity);
}

/**
 * @brief Compare every ledger field and account for both towns' balances.
 * @param actual Settlement returned by the simulation.
 * @param run Fixed expectations and opening quantities for this winter.
 * @return False with a diagnostic for any discrepancy or missing sack.
 */
[[nodiscard]] bool check_ledger(const DeliveryLedger &actual,
                                const WinterCase &run) {
  const auto &expected = run.ledger;
  // Widen before adding. Closing stock already includes the protected reserve.
  const std::uint64_t delivered{actual.delivered};
  const auto grain = delivered + actual.reedbank_stock + actual.local.local_use;
  const auto demand = delivered + actual.ironfell_shortfall;
  return check_count("Local use", actual.local.local_use,
                     expected.local.local_use) &&
         check_count("Local shortfall", actual.local.local_shortfall,
                     expected.local.local_shortfall) &&
         check_count("Reserve kept", actual.local.reserve_kept,
                     expected.local.reserve_kept) &&
         check_count("Opening surplus", actual.local.surplus,
                     expected.local.surplus) &&
         check_count("Closing stock", actual.reedbank_stock,
                     expected.reedbank_stock) &&
         check_count("Delivered", delivered, expected.delivered) &&
         check_count("Ironfell shortfall", actual.ironfell_shortfall,
                     expected.ironfell_shortfall) &&
         check_count("Grain balance", grain, run.inputs.harvest) &&
         check_count("Demand balance", demand, run.inputs.import_demand);
}

/**
 * @brief Verify that the three founding towns retain their sites and owners.
 * @param actual Records of the winter under test.
 * @param fresh Records of an untouched valley for this seed.
 * @return False for any changed record, missing region or occupied ford.
 */
[[nodiscard]] bool same_towns(const WorldRecords &actual,
                              const WorldRecords &fresh) noexcept {
  if (actual.region_count() != fresh.region_count() ||
      actual.civilization_count() != fresh.civilization_count() ||
      actual.settlement_count() != fresh.settlement_count()) {
    return false;
  }
  // An absent occupant means a vacancy only at a registered site.
  for (const auto &site : valley::locations) {
    if (!actual.region(site.region) || !fresh.region(site.region)) {
      return false;
    }
    const auto town = actual.settlement_in(site.region);
    const auto original = fresh.settlement_in(site.region);
    if (site.region.value == valley::south_ford.value) {
      if (town || original) {
        return false;
      }
      continue;
    }
    // Resolve owners in each world independently of the storage order.
    if (!town || !original || town->id.value != original->id.value ||
        town->region.value != original->region.value ||
        town->owner.value != original->owner.value ||
        !actual.civilization(town->owner) ||
        !fresh.civilization(original->owner)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Check the opening state against a valley kept outside the runs.
 * @param state Winter state after computing the delivery.
 * @param fresh Untouched reference valley with the same seed.
 * @return False with a diagnostic on any state or random stream change.
 */
[[nodiscard]] bool check_valley(const SeasonState &state,
                                const SeasonState &fresh) {
  if (state.world.date.year != fresh.world.date.year ||
      state.world.date.season != fresh.world.date.season ||
      state.world.population != fresh.world.population) {
    std::cerr << "Starting date or population changed\n";
    return false;
  }
  if (!same_towns(state.world.records, fresh.world.records)) {
    std::cerr << "Town ownership or South Ford vacancy changed\n";
    return false;
  }
  // A delivery calculation must leave the queue and event history empty.
  if (state.pending.size() != fresh.pending.size() || state.pending.at(0U) ||
      state.history.size() != fresh.history.size() || state.history.at(0U) ||
      state.history.truncated() != fresh.history.truncated()) {
    std::cerr << "Pending commands or history changed\n";
    return false;
  }
  if (state.world.seed != fresh.world.seed ||
      state.world.random_engine != fresh.world.random_engine) {
    std::cerr << "Starting seed or random engine changed\n";
    return false;
  }
  // Two draws check both the first value and how the stream advances.
  // Work on copies so the reference remains reusable.
  auto actual = state.world;
  auto reference = fresh.world;
  for (std::size_t i = 0U; i < 2U; ++i) {
    if (game_core::next_random(actual) != game_core::next_random(reference)) {
      std::cerr << "Subsequent random draw differed at index " << i << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Build and settle one independent winter through the public APIs.
 * @param run Draft and expected quantities for the named winter.
 * @param fresh Reference valley that supplies the seed.
 * @return False with the run, seed and failed check on any discrepancy.
 */
[[nodiscard]] bool check_run(const WinterCase &run, const SeasonState &fresh) {
  const auto seed = fresh.world.seed;
  const auto winter = game_core::make_alder_winter(seed, run.draft);
  if (!winter) {
    std::cerr << "Setup failed for " << run.name << " with seed " << seed
              << '\n';
    return false;
  }
  // Check the requested quantities on both sides of the real transfer.
  if (!check_inputs(winter->inputs, run.inputs)) {
    std::cerr << "Opening inputs for " << run.name << " with seed " << seed
              << '\n';
    return false;
  }
  const auto ledger = game_core::settle_grain_shipment(winter->inputs);
  if (!check_ledger(ledger, run) || !check_inputs(winter->inputs, run.inputs) ||
      !check_valley(winter->state, fresh)) {
    std::cerr << "Failed " << run.name << " with seed " << seed << '\n';
    return false;
  }
  return true;
}

/**
 * @brief Replay the README examples and the first exportable sack in two
 * orders.
 * @param seed Common seed for one independent set of winters.
 * @return False if setup, retry, replay or an expected result fails.
 */
[[nodiscard]] bool check_winters(const std::uint32_t seed) {
  const auto fresh = game_core::make_alder_valley(seed);
  if (!fresh || fresh->world.seed != seed) {
    std::cerr << "Could not build the reference valley for seed " << seed
              << '\n';
    return false;
  }
  // README runs A through C share 80 local need, 30 demand and 30 capacity.
  // Independent ledger values pin the effect of each individual edit.
  const WinterCase a{"A",
                     game_core::usual_winter_inputs(),
                     {120U, 80U, 10U, 30U, 30U},
                     {{80U, 0U, 10U, 30U}, 10U, 30U, 0U}};
  auto poor = a.draft;
  poor.harvest = 100;
  const WinterCase b{"B",
                     poor,
                     {100U, 80U, 10U, 30U, 30U},
                     {{80U, 0U, 10U, 10U}, 10U, 10U, 20U}};
  auto released = b.draft;
  released.reserve_target = 0;
  const WinterCase c{"C",
                     released,
                     {100U, 80U, 0U, 30U, 30U},
                     {{80U, 0U, 0U, 20U}, 0U, 20U, 10U}};

  // At 90 sacks residents and the reserve take everything. At 91 one goes out.
  auto at = a.draft;
  at.harvest = 90;
  const WinterCase threshold{"90 sacks",
                             at,
                             {90U, 80U, 10U, 30U, 30U},
                             {{80U, 0U, 10U, 0U}, 10U, 0U, 30U}};
  auto above = a.draft;
  above.harvest = 91;
  const WinterCase first_sack{"91 sacks",
                              above,
                              {91U, 80U, 10U, 30U, 30U},
                              {{80U, 0U, 10U, 1U}, 10U, 1U, 29U}};

  // Reuse the same drafts for A after B and C, then reorder all five.
  const std::array order{&a,         &b,          &c, &a,
                         &threshold, &first_sack, &c, &first_sack,
                         &b,         &threshold,  &a};
  for (const auto *run : order) {
    if (!check_run(*run, *fresh)) {
      return false;
    }
  }
  // A missing reserve must fail before settlement. Correct just that entry.
  auto retry = b.draft;
  retry.reserve_target.reset();
  if (game_core::make_alder_winter(seed, retry)) {
    std::cerr << "B accepted a missing reserve with seed " << seed << '\n';
    return false;
  }
  retry.reserve_target = 0;
  return check_run({"C retry", retry, c.inputs, c.ledger}, *fresh) &&
         check_run(b, *fresh);
}

} // namespace

/**
 * @brief Exercise both seed endpoints even when assertions are disabled.
 * @return EXIT_SUCCESS if all winters agree, otherwise EXIT_FAILURE.
 */
int main() {
  constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
  return check_winters(0U) && check_winters(maximum) ? EXIT_SUCCESS
                                                     : EXIT_FAILURE;
}
