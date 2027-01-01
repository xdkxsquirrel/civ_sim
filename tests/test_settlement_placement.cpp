#include "season.hpp"
#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

namespace {

using game_core::CivilizationId;
using game_core::PlacementStatus;
using game_core::RecordStatus;
using game_core::RegionId;
using game_core::Settlement;
using game_core::SettlementId;
using game_core::World;
using game_core::WorldRecords;

// Reuse numeric keys across types and distinguish sites with equal low bytes.
constexpr auto highest = std::numeric_limits<std::uint16_t>::max();
constexpr CivilizationId council{1U};
constexpr CivilizationId federation{42U};
constexpr std::array<Settlement, 4U> towns{{
    {{1U}, {257U}, council},
    {{highest}, {1U}, council},
    {{257U}, {highest}, federation},
    {{42U}, {9U}, federation},
}};
// Each of these keys exists in a different collection.
constexpr RegionId unknown_site{federation.value};
constexpr CivilizationId unknown_owner{towns.front().region.value};
constexpr SettlementId extra_id{towns.back().region.value};

/**
 * @brief Check all links of one settlement returned by value.
 * @param actual Result of either lookup.
 * @param expected Town originally submitted for placement.
 * @return False for an absent record or a changed link.
 */
[[nodiscard]] bool matches(const std::optional<Settlement> &actual,
                           const Settlement expected) noexcept {
  return actual && actual->id.value == expected.id.value &&
         actual->region.value == expected.region.value &&
         actual->owner.value == expected.owner.value;
}

/**
 * @brief Verify every registered site, owner and settlement relationship.
 * @param records World records to inspect.
 * @param placed Number of towns expected from the start of the fixture.
 * @return False on a lost, changed or unexpected record.
 */
[[nodiscard]] bool intact(const WorldRecords &records,
                          const std::size_t placed) noexcept {
  // The two governments share four sites, including vacant sites.
  if (records.region_count() != towns.size() ||
      records.civilization_count() != 2U ||
      records.settlement_count() != placed || records.region(unknown_site) ||
      records.civilization(unknown_owner) || records.settlement(extra_id) ||
      records.settlement({}) || records.settlement_in(unknown_site) ||
      records.settlement_in({})) {
    return false;
  }
  // A missing occupant means vacancy only after the region itself resolves.
  for (std::size_t i = 0U; i < towns.size(); ++i) {
    const auto &town = towns[i];
    const auto site = records.region(town.region);
    const auto owner = records.civilization(town.owner);
    if (!site || site->id.value != town.region.value || !owner ||
        owner->id.value != town.owner.value) {
      return false;
    }
    const auto by_id = records.settlement(town.id);
    const auto by_site = records.settlement_in(town.region);
    if (i < placed) {
      if (!matches(by_id, town) || !matches(by_site, town)) {
        return false;
      }
    } else if (by_id || by_site) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Try the same town before and after registering each reference.
 * @return False if placement creates records implicitly or reserves the site.
 */
[[nodiscard]] bool check_references() noexcept {
  WorldRecords records{};
  // Each type can independently use the largest key, even in a sparse world.
  constexpr Settlement town{{highest}, {highest}, {highest}};
  if (records.place_settlement(town) != PlacementStatus::MissingRegion ||
      records.region_count() != 0U || records.civilization_count() != 0U ||
      records.settlement_count() != 0U || records.settlement_in(town.region)) {
    return false;
  }

  // Adding only the site must leave the town unplaced until its owner exists.
  if (records.add_region(town.region) != RecordStatus::Added ||
      records.place_settlement(town) != PlacementStatus::MissingOwner ||
      records.region_count() != 1U || !records.region(town.region) ||
      records.civilization_count() != 0U || records.settlement_count() != 0U ||
      records.settlement(town.id) || records.settlement_in(town.region)) {
    return false;
  }
  return records.add_civilization(town.owner) == RecordStatus::Added &&
         records.place_settlement(town) == PlacementStatus::Placed &&
         records.settlement_count() == 1U &&
         matches(records.settlement(town.id), town) &&
         matches(records.settlement_in(town.region), town);
}

/**
 * @brief Register the valley-sized fixture and leave one site open.
 * @param records Fresh collection to prepare.
 * @return False on a failed setup operation or inconsistent lookup.
 */
[[nodiscard]] bool prepare(WorldRecords &records) noexcept {
  // Register every site first so placement cannot manufacture a missing site.
  for (const auto &town : towns) {
    if (records.add_region(town.region) != RecordStatus::Added) {
      return false;
    }
  }
  if (records.add_civilization(council) != RecordStatus::Added ||
      records.add_civilization(federation) != RecordStatus::Added ||
      !intact(records, 0U)) {
    return false;
  }
  // Two towns share an owner. The third belongs to the other government.
  for (std::size_t i = 0U; i < towns.size() - 1U; ++i) {
    if (records.place_settlement(towns[i]) != PlacementStatus::Placed ||
        !intact(records, i + 1U)) {
      return false;
    }
  }
  return true;
}

/** @brief Invalid placement and the first error it must report. */
struct Rejection {
  Settlement town{};
  PlacementStatus expected{PlacementStatus::InvalidId};
};

/**
 * @brief Exercise competing errors before and at the settlement limit.
 * @param records Prepared world with either one or zero vacancies.
 * @param placed Expected count throughout the checks.
 * @return False if any error is misreported or changes the world.
 */
[[nodiscard]] bool check_rejections(WorldRecords &records,
                                    const std::size_t placed) noexcept {
  constexpr auto first = towns.front();
  constexpr auto last = towns.back();
  // Identity outranks references. Missing references outrank capacity and site.
  constexpr std::array cases{
      Rejection{{{}, last.region, council}, PlacementStatus::InvalidId},
      Rejection{{}, PlacementStatus::InvalidId},
      Rejection{first, PlacementStatus::DuplicateId},
      Rejection{{first.id, last.region, federation},
                PlacementStatus::DuplicateId},
      Rejection{{first.id, unknown_site, unknown_owner},
                PlacementStatus::DuplicateId},
      Rejection{{extra_id, {}, council}, PlacementStatus::MissingRegion},
      Rejection{{extra_id, unknown_site, council},
                PlacementStatus::MissingRegion},
      Rejection{{extra_id, unknown_site, unknown_owner},
                PlacementStatus::MissingRegion},
      Rejection{{extra_id, last.region, {}}, PlacementStatus::MissingOwner},
      Rejection{{extra_id, last.region, unknown_owner},
                PlacementStatus::MissingOwner},
      Rejection{{extra_id, first.region, unknown_owner},
                PlacementStatus::MissingOwner},
  };
  for (const auto &test : cases) {
    if (records.place_settlement(test.town) != test.expected ||
        !intact(records, placed)) {
      return false;
    }
  }
  // The same competing claim reports Full only once all slots are occupied.
  const Settlement rival{extra_id, first.region, federation};
  const auto expected = placed == towns.size()
                            ? PlacementStatus::Full
                            : PlacementStatus::OccupiedRegion;
  return records.place_settlement(rival) == expected && intact(records, placed);
}

/**
 * @brief Correct a missing owner in a copy and compare with direct placement.
 * @return False if a rejection consumes a slot or one world changes another.
 */
[[nodiscard]] bool check_retry() noexcept {
  WorldRecords original{};
  if (!prepare(original)) {
    return false;
  }
  auto retry = original;
  auto direct = original;
  auto proposal = towns.back();
  proposal.owner = unknown_owner;
  if (retry.place_settlement(proposal) != PlacementStatus::MissingOwner ||
      !intact(retry, towns.size() - 1U)) {
    return false;
  }
  // Correct just the owner. The previously rejected ID and site remain free.
  proposal.owner = federation;
  if (retry.place_settlement(proposal) != PlacementStatus::Placed ||
      direct.place_settlement(towns.back()) != PlacementStatus::Placed) {
    return false;
  }
  // Mutating the proposal must not alter either stored town.
  proposal.owner = council;
  return intact(retry, towns.size()) && intact(direct, towns.size()) &&
         intact(original, towns.size() - 1U);
}

/**
 * @brief Inspect ownership from a season rule and fail on the vacant slot.
 * @param opening Read-only world after placement.
 * @param slot Fixture index requested by the test.
 * @return Zero change for a matching town, otherwise no result.
 */
[[nodiscard]] std::optional<std::int32_t>
inspect_town(const World &opening, const std::size_t slot) noexcept {
  if (slot >= towns.size() ||
      !matches(opening.records.settlement_in(towns[slot].region),
               towns[slot])) {
    return std::nullopt;
  }
  return 0;
}

/**
 * @brief Verify independent world copies and season failure and success.
 * @return False if placement affects the clock, residents, stream or ownership.
 */
[[nodiscard]] bool check_world() noexcept {
  game_core::SeasonState state{};
  auto &world = state.world;
  // A populated winter with a partially consumed stream exposes any reset.
  world = game_core::make_world(0U);
  world.population = 1U;
  world.date = {1U, game_core::Season::Winter};
  if (game_core::next_random(world) != 2357136044U || !prepare(world.records)) {
    return false;
  }
  auto copy = world;
  if (copy.records.place_settlement(towns.back()) != PlacementStatus::Placed ||
      !intact(copy.records, towns.size()) ||
      !intact(world.records, towns.size() - 1U)) {
    return false;
  }
  // The fourth slot is vacant in the original, so the first attempt fails.
  const auto failed =
      game_core::advance_season(state, towns.size(), inspect_town);
  if (failed != game_core::StepStatus::SettlementFailed ||
      !intact(world.records, towns.size() - 1U) || world.date.year != 1U ||
      world.date.season != game_core::Season::Winter ||
      state.history.size() != 0U) {
    return false;
  }
  // Resolve the three actual towns and check both worlds after rollover.
  const auto advanced =
      game_core::advance_season(state, towns.size() - 1U, inspect_town);
  if (advanced != game_core::StepStatus::Advanced ||
      !intact(world.records, towns.size() - 1U) ||
      !intact(copy.records, towns.size()) || world.date.year != 2U ||
      world.date.season != game_core::Season::Spring || copy.date.year != 1U ||
      copy.date.season != game_core::Season::Winter || world.population != 1U ||
      copy.population != 1U || world.seed != 0U || copy.seed != 0U) {
    return false;
  }
  // Pin the next two draws of seed zero after successful and failed steps.
  for (const auto draw : std::array{2546248239U, 3071714933U}) {
    if (game_core::next_random(world) != draw ||
        game_core::next_random(copy) != draw) {
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Check placement against the real core, including Release builds.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(WorldRecords::capacity == towns.size());
  static_assert(noexcept(std::declval<WorldRecords &>().place_settlement({})));
  static_assert(
      noexcept(std::declval<const WorldRecords &>().settlement_in({})));
  static_assert(std::is_same_v<decltype(std::declval<const WorldRecords &>()
                                            .settlement_in({})),
                               std::optional<Settlement>>);

  if (!check_references()) {
    std::cerr << "Missing region or owner changed the world\n";
    return EXIT_FAILURE;
  }
  WorldRecords records{};
  if (!prepare(records) || !check_rejections(records, towns.size() - 1U)) {
    std::cerr << "Ownership, region lookup or placement rejection failed\n";
    return EXIT_FAILURE;
  }
  if (records.place_settlement(towns.back()) != PlacementStatus::Placed ||
      !intact(records, towns.size()) ||
      !check_rejections(records, towns.size())) {
    std::cerr << "Final site or full-world rejection failed\n";
    return EXIT_FAILURE;
  }
  if (!check_retry()) {
    std::cerr << "Corrected owner retry or copy independence failed\n";
    return EXIT_FAILURE;
  }
  if (!check_world()) {
    std::cerr << "World state or seasonal ownership failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
