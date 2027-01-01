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
using game_core::RecordStatus;
using game_core::RegionId;
using game_core::SettlementId;
using game_core::WorldRecords;

// Both orders cover the endpoints and two keys sharing the same low byte.
constexpr auto highest = std::numeric_limits<std::uint16_t>::max();
constexpr std::array<std::uint16_t, 4U> regions{highest, 1U, 257U, 42U};
constexpr std::array<std::uint16_t, 4U> governments{1U, 257U, 42U, highest};
// The fifth key is valid and distinct, even when no slots remain.
constexpr std::uint16_t extra{256U};

/**
 * @brief Ensure two ID types cannot be substituted for one another.
 * @tparam First One identity type.
 * @tparam Second Another identity type.
 * @return True when neither key type implicitly converts to the other.
 */
template <typename First, typename Second>
[[nodiscard]] constexpr bool distinct_ids() noexcept {
  return !std::is_convertible_v<First, Second> &&
         !std::is_convertible_v<Second, First>;
}

/**
 * @brief Check both occupied and absent keys in all three collections.
 * @param records Records in the world under test.
 * @param sites Length of the registered prefix of regions.
 * @param owners Length of the registered prefix of governments.
 * @return False for any lost, changed, unexpected or misplaced record.
 */
[[nodiscard]] bool matches(const WorldRecords &records, const std::size_t sites,
                           const std::size_t owners) noexcept {
  if (records.region_count() != sites ||
      records.civilization_count() != owners ||
      records.settlement_count() != 0U) {
    return false;
  }
  // Reject both unassigned and unknown IDs regardless of occupancy.
  for (const auto key : std::array{std::uint16_t{0U}, extra}) {
    if (records.region({key}) || records.civilization({key}) ||
        records.settlement({key})) {
      return false;
    }
  }
  // Query by key after every change, even for keys held in another collection.
  for (std::size_t i = 0U; i < regions.size(); ++i) {
    const auto site = records.region({regions[i]});
    const auto owner = records.civilization({governments[i]});
    if (site.has_value() != (i < sites) || owner.has_value() != (i < owners) ||
        (site && site->id.value != regions[i]) ||
        (owner && owner->id.value != governments[i]) ||
        records.settlement({regions[i]})) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Check registration and rejection for both record types.
 * @return False if an insertion or rejection changes any unexpected field.
 */
[[nodiscard]] bool check_registration() noexcept {
  WorldRecords records{};
  if (records.add_region({}) != RecordStatus::InvalidId ||
      !matches(records, 0U, 0U) ||
      records.add_civilization({}) != RecordStatus::InvalidId ||
      !matches(records, 0U, 0U)) {
    return false;
  }

  // Alternate insertions through the last free slot of each collection.
  for (std::size_t i = 0U; i < regions.size(); ++i) {
    const RegionId site{regions[i]};
    const CivilizationId owner{governments[i]};
    const auto count = i + 1U;
    if (records.add_region(site) != RecordStatus::Added ||
        !matches(records, count, i) ||
        records.add_civilization(owner) != RecordStatus::Added ||
        !matches(records, count, count)) {
      return false;
    }
    // Even at capacity, zero and repeated keys must report identity errors.
    if (records.add_region({}) != RecordStatus::InvalidId ||
        !matches(records, count, count) ||
        records.add_civilization({}) != RecordStatus::InvalidId ||
        !matches(records, count, count) ||
        records.add_region(site) != RecordStatus::DuplicateId ||
        !matches(records, count, count) ||
        records.add_civilization(owner) != RecordStatus::DuplicateId ||
        !matches(records, count, count)) {
      return false;
    }
  }

  // Neither fifth key may replace the first record or displace the last.
  return records.add_region({extra}) == RecordStatus::Full &&
         matches(records, regions.size(), governments.size()) &&
         records.add_civilization({extra}) == RecordStatus::Full &&
         matches(records, regions.size(), governments.size());
}

/**
 * @brief Reverse insertion order and fill one collection before the other.
 * @return False if capacity is shared or lookup depends on insertion order.
 */
[[nodiscard]] bool check_order() noexcept {
  WorldRecords records{};
  // Begin with a full government list and no regions.
  for (auto it = governments.crbegin(); it != governments.crend(); ++it) {
    if (records.add_civilization({*it}) != RecordStatus::Added) {
      return false;
    }
  }
  if (!matches(records, 0U, governments.size())) {
    return false;
  }
  // A key in the other collection may be reused in this one.
  for (auto it = regions.crbegin(); it != regions.crend(); ++it) {
    if (records.add_region({*it}) != RecordStatus::Added) {
      return false;
    }
  }
  // Full collections must still identify duplicates in every slot.
  for (const auto key : regions) {
    if (records.add_region({key}) != RecordStatus::DuplicateId ||
        !matches(records, regions.size(), governments.size()) ||
        records.add_civilization({key}) != RecordStatus::DuplicateId ||
        !matches(records, regions.size(), governments.size())) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Extend a copied world, then roll the copy through winter.
 * @return False if either world loses records or changes unrelated state.
 */
[[nodiscard]] bool check_copy() noexcept {
  auto original = game_core::make_world(0U);
  // A populated winter and an in-progress stream expose resets to defaults.
  original.date = {1U, game_core::Season::Winter};
  original.population = 1U;
  if (game_core::next_random(original) != 2357136044U ||
      original.records.add_region({regions.front()}) != RecordStatus::Added ||
      original.records.add_civilization({governments.front()}) !=
          RecordStatus::Added) {
    return false;
  }

  game_core::SeasonState copy{original};
  if (copy.world.records.add_region({regions[1U]}) != RecordStatus::Added ||
      copy.world.records.add_civilization({governments[1U]}) !=
          RecordStatus::Added ||
      !matches(copy.world.records, 2U, 2U) ||
      !matches(original.records, 1U, 1U)) {
    return false;
  }
  // A successful step publishes a whole new world with the same records.
  if (game_core::advance_season(copy, 0U, nullptr) !=
          game_core::StepStatus::Advanced ||
      !matches(copy.world.records, 2U, 2U) ||
      !matches(original.records, 1U, 1U) || copy.world.date.year != 2U ||
      copy.world.date.season != game_core::Season::Spring ||
      original.date.year != 1U ||
      original.date.season != game_core::Season::Winter ||
      original.population != 1U || copy.world.population != 1U ||
      original.seed != 0U || copy.world.seed != 0U) {
    return false;
  }
  // Pin the next two MT19937 outputs for seed zero in both independent worlds.
  for (const auto draw : std::array{2546248239U, 3071714933U}) {
    if (game_core::next_random(original) != draw ||
        game_core::next_random(copy.world) != draw) {
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Check stable world identities even when assertions are disabled.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(distinct_ids<RegionId, CivilizationId>());
  static_assert(distinct_ids<RegionId, SettlementId>());
  static_assert(distinct_ids<CivilizationId, SettlementId>());
  static_assert(std::is_same_v<decltype(RegionId::value), std::uint16_t>);
  static_assert(std::is_same_v<decltype(CivilizationId::value), std::uint16_t>);
  static_assert(std::is_same_v<decltype(SettlementId::value), std::uint16_t>);
  static_assert(
      std::is_same_v<decltype(game_core::Settlement::id), SettlementId>);
  static_assert(
      std::is_same_v<decltype(game_core::Settlement::region), RegionId>);
  static_assert(
      std::is_same_v<decltype(game_core::Settlement::owner), CivilizationId>);
  static_assert(WorldRecords::capacity == regions.size());
  static_assert(WorldRecords::capacity == game_core::max_settlements);
  static_assert(std::is_nothrow_copy_constructible_v<WorldRecords>);
  static_assert(noexcept(std::declval<WorldRecords &>().add_region({})));
  static_assert(noexcept(std::declval<WorldRecords &>().add_civilization({})));
  // Pin the const, by-value lookup contracts for downstream scenario code.
  using ReadOnly = const WorldRecords &;
  static_assert(
      std::is_same_v<decltype(std::declval<ReadOnly>().region(RegionId{})),
                     std::optional<game_core::Region>>);
  static_assert(std::is_same_v<decltype(std::declval<ReadOnly>().civilization(
                                   CivilizationId{})),
                               std::optional<game_core::Civilization>>);
  static_assert(std::is_same_v<decltype(std::declval<ReadOnly>().settlement(
                                   SettlementId{})),
                               std::optional<game_core::Settlement>>);

  if (!matches(game_core::make_world().records, 0U, 0U) ||
      !matches(game_core::make_world(0U).records, 0U, 0U)) {
    std::cerr << "A fresh world contains unexpected records\n";
    return EXIT_FAILURE;
  }
  if (!check_registration()) {
    std::cerr << "Record insertion, rejection or capacity failed\n";
    return EXIT_FAILURE;
  }
  if (!check_order()) {
    std::cerr << "Record identity depends on insertion order or other types\n";
    return EXIT_FAILURE;
  }
  if (!check_copy()) {
    std::cerr << "World copy, random stream or season retention failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
