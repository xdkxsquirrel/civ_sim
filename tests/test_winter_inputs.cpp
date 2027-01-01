#include "winter_inputs.hpp"

#include "alder_valley.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>

namespace {

namespace valley = game_core::alder_valley;
using game_core::make_alder_winter;
using game_core::next_random;
using game_core::usual_winter_inputs;
using game_core::WinterInputDraft;
using game_core::WinterScenario;
using game_core::WorldRecords;

// Widen before adding one so the first invalid count cannot wrap to zero.
constexpr std::int64_t maximum{std::numeric_limits<std::uint32_t>::max()};

/**
 * @brief Compare all four sites, their occupants and their governments.
 * @param actual Records attached to the winter requests.
 * @param fresh Records of a valley built directly with the same seed.
 * @return False for changed records or an occupied South Ford.
 */
[[nodiscard]] bool same_records(const WorldRecords &actual,
                                const WorldRecords &fresh) noexcept {
  if (actual.region_count() != fresh.region_count() ||
      actual.civilization_count() != fresh.civilization_count() ||
      actual.settlement_count() != fresh.settlement_count()) {
    return false;
  }
  // Match stable region keys so insertion order cannot hide a moved town.
  for (const auto &site : valley::locations) {
    const auto region = actual.region(site.region);
    const auto reference = fresh.region(site.region);
    if (!region || !reference || region->id.value != reference->id.value) {
      return false;
    }
    const auto town = actual.settlement_in(site.region);
    const auto expected = fresh.settlement_in(site.region);
    // The crossing is the only registered site without a founding town.
    if (site.region.value == valley::south_ford.value) {
      if (town || expected) {
        return false;
      }
      continue;
    }
    if (!town || !expected || town->id.value != expected->id.value ||
        town->region.value != expected->region.value ||
        town->owner.value != expected->owner.value ||
        !actual.civilization(town->owner) ||
        !fresh.civilization(expected->owner)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify all five quantities and the untouched seeded starting state.
 * @param run Result of preparing a winter.
 * @param expected Exact whole sacks requested before any allocation.
 * @param seed Seed used to construct the independent reference valley.
 * @return False on setup failure or any change to the inputs or valley.
 */
[[nodiscard]] bool matches(const std::optional<WinterScenario> &run,
                           const WinterInputDraft &expected,
                           const std::uint32_t seed) noexcept {
  const auto fresh = game_core::make_alder_valley(seed);
  if (!run || !fresh) {
    return false;
  }
  // Compare by name in the wide input range to expose swaps or truncation.
  const auto &inputs = run->inputs;
  if (expected.harvest != inputs.harvest ||
      expected.local_need != inputs.local_need ||
      expected.reserve_target != inputs.reserve_target ||
      expected.import_demand != inputs.import_demand ||
      expected.ferry_capacity != inputs.ferry_capacity) {
    return false;
  }

  // Preparing requests must leave the clock, command queue and history alone.
  const auto &state = run->state;
  if (state.world.seed != seed ||
      state.world.population != fresh->world.population ||
      state.world.date.year != fresh->world.date.year ||
      state.world.date.season != fresh->world.date.season ||
      state.pending.size() != fresh->pending.size() || state.pending.at(0U) ||
      state.history.size() != fresh->history.size() || state.history.at(0U) ||
      state.history.truncated() != fresh->history.truncated() ||
      !same_records(state.world.records, fresh->world.records)) {
    return false;
  }
  if (state.world.random_engine != fresh->world.random_engine) {
    return false;
  }
  // Compare two successive draws on copies to keep both starts reusable.
  auto actual = state.world;
  auto reference = fresh->world;
  for (std::size_t i = 0U; i < 2U; ++i) {
    if (next_random(actual) != next_random(reference)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Recreate the README's three experiments by editing independent drafts.
 * @param seed Common starting stream for all three runs and the replay.
 * @return False if any edit leaks or any starting quantity differs.
 */
[[nodiscard]] bool check_examples(const std::uint32_t seed) noexcept {
  // In A, Reedbank harvests 120, needs 80 and requests a 10-sack reserve.
  // Ironfell asks for 30 and Crosswater's entire route can carry 30.
  constexpr WinterInputDraft usual{120, 80, 10, 30, 30};
  auto a = usual_winter_inputs();
  const auto first = make_alder_winter(seed, a);
  auto b = a;
  b.harvest = 100; // B reduces just the crop by 20 sacks.
  const auto second = make_alder_winter(seed, b);
  auto c = b;
  c.reserve_target = 0; // C releases B's entire reserve.
  const auto third = make_alder_winter(seed, c);

  // Discard the source drafts before checking the owned results and replay.
  a = {};
  b = {};
  c = {};
  return matches(first, usual, seed) &&
         matches(second, {100, 80, 10, 30, 30}, seed) &&
         matches(third, {100, 80, 0, 30, 30}, seed) &&
         matches(make_alder_winter(seed, usual_winter_inputs()), usual, seed);
}

/**
 * @brief Exercise the same signed input limits for each named quantity.
 * @return False if an omitted or invalid value passes or a valid count changes.
 */
[[nodiscard]] bool check_limits() noexcept {
  constexpr std::uint32_t seed{0U}; // Zero is a valid seed as well as a count.
  constexpr WinterInputDraft blank{};
  constexpr WinterInputDraft zero{0, 0, 0, 0, 0};
  if (make_alder_winter(seed, blank) ||
      !matches(make_alder_winter(seed, zero), zero, seed)) {
    return false;
  }
  // Vary one field at a time, leaving four valid entries in place.
  constexpr std::array fields{
      &WinterInputDraft::harvest, &WinterInputDraft::local_need,
      &WinterInputDraft::reserve_target, &WinterInputDraft::import_demand,
      &WinterInputDraft::ferry_capacity};
  // Test both signed extremes as well as the immediate out-of-range counts.
  constexpr std::array<std::optional<std::int64_t>, 5U> rejected{
      std::nullopt, -1, maximum + 1, std::numeric_limits<std::int64_t>::min(),
      std::numeric_limits<std::int64_t>::max()};
  constexpr std::array<std::int64_t, 3U> accepted{0, 1, maximum};
  for (const auto field : fields) {
    if (blank.*field) {
      return false;
    }
    auto draft = usual_winter_inputs();
    for (const auto &value : rejected) {
      draft.*field = value;
      if (make_alder_winter(seed, draft)) {
        return false;
      }
    }
    for (const auto value : accepted) {
      draft.*field = value;
      if (!matches(make_alder_winter(seed, draft), draft, seed)) {
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Preserve unmet requests and compare a corrected draft to a clean run.
 * @return False if setup allocates grain, scales capacity or changes a retry.
 */
[[nodiscard]] bool check_requests() noexcept {
  constexpr auto seed = std::numeric_limits<std::uint32_t>::max();
  // Straddle local need (80) and need plus requested reserve (90).
  for (const auto harvest : std::array{79, 80, 90, 91}) {
    auto draft = usual_winter_inputs();
    draft.harvest = harvest;
    if (!matches(make_alder_winter(seed, draft), draft, seed)) {
      return false;
    }
  }
  // Unequal demand and capacity expose swapped fields and per-leg doubling.
  constexpr WinterInputDraft clean{100, 80, 10, 37, 13};
  auto draft = clean;
  draft.ferry_capacity.reset();
  if (make_alder_winter(seed, draft)) {
    return false;
  }
  draft.ferry_capacity = clean.ferry_capacity;
  const auto retry = make_alder_winter(seed, draft);
  const auto direct = make_alder_winter(seed, clean);
  draft.import_demand = 0;
  return matches(retry, clean, seed) && matches(direct, clean, seed);
}

} // namespace

/**
 * @brief Run the winter checks with or without debug assertions.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(noexcept(usual_winter_inputs()));
  static_assert(noexcept(make_alder_winter(0U, WinterInputDraft{})));
  // Include asymmetric seed bytes to expose accidental narrowing or reordering.
  if (!check_examples(0x12345678U)) {
    std::cerr << "Winter A, B, C or fresh replay changed starting conditions\n";
    return EXIT_FAILURE;
  }
  if (!check_limits()) {
    std::cerr << "Winter quantity missing, zero or range check failed\n";
    return EXIT_FAILURE;
  }
  if (!check_requests()) {
    std::cerr << "Winter requests changed during setup or retry\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
