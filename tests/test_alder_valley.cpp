#include "alder_valley.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <string_view>
#include <type_traits>

namespace {

namespace valley = game_core::alder_valley;
using game_core::make_alder_valley;
using game_core::next_random;
using game_core::PlacementStatus;
using game_core::RegionId;
using game_core::SeasonState;
using game_core::Settlement;
using game_core::WorldRecords;

// The first three map keys identify the founding towns. Only the ford is open.
constexpr std::array<std::uint16_t, 3U> founders{1U, 2U, 3U};
constexpr RegionId ford{4U};
constexpr RegionId unknown{5U}; // First key outside the starting map.

/**
 * @brief Check map order and the two bidirectional legs through Crosswater.
 * @return False for any missing, extra, misnamed or incorrectly linked site.
 */
[[nodiscard]] bool check_map() noexcept {
  constexpr std::array<std::string_view, 4U> names{"Reedbank", "Crosswater",
                                                   "Ironfell", "South Ford"};
  if (valley::locations.size() != names.size()) {
    return false;
  }
  // Scenario keys are one-based even though the map array starts at zero.
  for (std::size_t i = 0U; i < names.size(); ++i) {
    const auto &site = valley::locations[i];
    if (site.region.value != i + 1U || site.name != names[i]) {
      return false;
    }
  }

  // Exactly one leg from each outer town to the port excludes shortcuts,
  // duplicate legs, self-links and any connection to South Ford.
  if (valley::ferry_links.size() != 2U) {
    return false;
  }
  constexpr std::uint16_t port{2U};
  for (const auto town : std::array<std::uint16_t, 2U>{1U, 3U}) {
    std::size_t matches{0U};
    for (const auto &link : valley::ferry_links) {
      if ((link.from.value == town && link.to.value == port) ||
          (link.to.value == town && link.from.value == port)) {
        ++matches;
      }
    }
    if (matches != 1U) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Check one founding town through either public lookup.
 * @param town Result of looking up a town by ID or site.
 * @param key Expected numeric key shared by the region, town and owner.
 * @return True only if the town exists and all three fields match.
 */
[[nodiscard]] bool founded(const std::optional<Settlement> &town,
                           const std::uint16_t key) noexcept {
  return town && town->id.value == key && town->region.value == key &&
         town->owner.value == key;
}

/**
 * @brief Verify the original ownership map and the unoccupied crossing.
 * @param records Records of a fresh or advanced valley.
 * @return False for any wrong count, reference or occupancy.
 */
[[nodiscard]] bool check_layout(const WorldRecords &records) noexcept {
  if (records.region_count() != valley::locations.size() ||
      records.civilization_count() != founders.size() ||
      records.settlement_count() != founders.size()) {
    return false;
  }
  // Resolve the actual owners and sites independently of the town records.
  for (const auto key : founders) {
    const auto region = records.region({key});
    const auto owner = records.civilization({key});
    if (!region || region->id.value != key || !owner ||
        owner->id.value != key || !founded(records.settlement({key}), key) ||
        !founded(records.settlement_in({key}), key)) {
      return false;
    }
  }
  // Both lookups lack occupants, but only the ford is a registered region.
  const auto crossing = records.region(ford);
  return crossing && crossing->id.value == ford.value &&
         !records.settlement_in(ford) && !records.settlement({ford.value}) &&
         !records.civilization({ford.value}) && !records.region(unknown) &&
         !records.settlement_in(unknown);
}

/**
 * @brief Check the initial clock, empty history and untouched stream.
 * @param state Candidate returned by the real factory.
 * @param seed Requested seed, including zero.
 * @return False for setup failure, unexpected activity or a different layout.
 */
[[nodiscard]] bool check_start(const std::optional<SeasonState> &state,
                               const std::uint32_t seed) noexcept {
  if (!state || state->world.seed != seed || state->world.population != 0U ||
      state->world.date.year != 1U ||
      state->world.date.season != game_core::Season::Spring ||
      state->pending.size() != 0U || state->pending.at(0U) ||
      state->history.size() != 0U || state->history.at(0U) ||
      state->history.truncated() || !check_layout(state->world.records)) {
    return false;
  }
  // Compare the engine and its next two draws without consuming live state.
  auto world = state->world;
  auto reference = game_core::make_world(seed);
  if (world.random_engine != reference.random_engine) {
    return false;
  }
  for (std::size_t i = 0U; i < 2U; ++i) {
    if (next_random(world) != next_random(reference)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Settle the ford in one copy while the original and a replay stay open.
 * @param seed Starting seed for the two independently constructed valleys.
 * @return False for shared records, consumed draws or a lost seasonal layout.
 */
[[nodiscard]] bool check_scenario(const std::uint32_t seed) noexcept {
  auto original = make_alder_valley(seed);
  if (!check_start(original, seed)) {
    return false;
  }
  auto expanded = *original;
  auto &records = expanded.world.records;
  // Crosswater can settle the ford, but an unknown site must stay unavailable.
  constexpr game_core::CivilizationId port{2U};
  constexpr game_core::SettlementId fourth{4U};
  if (records.place_settlement({fourth, unknown, port}) !=
          PlacementStatus::MissingRegion ||
      !check_layout(records) ||
      records.place_settlement({fourth, ford, port}) !=
          PlacementStatus::Placed) {
    return false;
  }
  const auto occupant = records.settlement_in(ford);
  if (!occupant || occupant->id.value != fourth.value ||
      occupant->region.value != ford.value ||
      occupant->owner.value != port.value ||
      records.settlement_count() != valley::locations.size() ||
      records.civilization_count() != founders.size()) {
    return false;
  }

  // Draw ahead in the expanded copy before checking the other two streams.
  auto reference = game_core::make_world(seed);
  const auto first = next_random(reference);
  const auto second = next_random(reference);
  if (next_random(expanded.world) != first ||
      next_random(expanded.world) != second) {
    return false;
  }
  auto replay = make_alder_valley(seed);
  if (!check_start(original, seed) || !check_start(replay, seed) ||
      next_random(original->world) != first ||
      next_random(replay->world) != first) {
    return false;
  }

  // A season without population rules must preserve the founding layout.
  const auto result = game_core::advance_season(*original, 0U, nullptr);
  return result == game_core::StepStatus::Advanced &&
         original->world.date.season == game_core::Season::Summer &&
         original->world.date.year == 1U &&
         check_layout(original->world.records) &&
         next_random(original->world) == second &&
         next_random(replay->world) == second;
}

} // namespace

/**
 * @brief Run the headless layout and replay checks even under NDEBUG.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(noexcept(make_alder_valley(0U)));
  static_assert(std::is_const_v<decltype(valley::locations)>);
  static_assert(std::is_const_v<decltype(valley::ferry_links)>);
  if (!check_map()) {
    std::cerr
        << "Alder Valley labels, keys or ferry links differ from the map\n";
    return EXIT_FAILURE;
  }
  // Distinct bytes between the two endpoints expose seed byte-order errors.
  constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
  constexpr std::array<std::uint32_t, 3U> seeds{0U, 0x12345678U, maximum};
  for (const auto seed : seeds) {
    if (!check_scenario(seed)) {
      std::cerr << "Alder Valley setup, copy or replay failed for seed " << seed
                << '\n';
      return EXIT_FAILURE;
    }
  }
  return EXIT_SUCCESS;
}
