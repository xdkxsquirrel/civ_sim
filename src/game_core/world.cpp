#include "world.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace game_core {
namespace {

// The calendar defines chronology independently of the enum's representation.
constexpr std::array season_order{Season::Spring, Season::Summer,
                                  Season::Autumn, Season::Winter};

/**
 * @brief Locate a valid date within its year.
 * @param date Date whose season should be located.
 * @return The season iterator, or the end iterator for any invalid date.
 */
[[nodiscard]] auto season_position(const WorldDate date) noexcept {
  // Reject year zero even if the season itself is recognized.
  if (date.year == 0U) {
    return season_order.cend();
  }
  return std::find(season_order.cbegin(), season_order.cend(), date.season);
}

/**
 * @brief Resolve a sparse key within a single fixed collection.
 * @tparam Record Record type that determines the accepted key type.
 * @param entries Slots belonging to one world.
 * @param id Key to match independently of insertion order.
 * @return A matching record by value or no value for an unassigned key.
 */
template <typename Record>
[[nodiscard]] std::optional<Record>
find_record(const std::array<Record, WorldRecords::capacity> &entries,
            const decltype(Record::id) id) noexcept {
  // An empty slot must never resolve as a record with ID zero.
  if (id.value == 0U) {
    return std::nullopt;
  }
  // A valid key can exceed the array bounds, so search by stored identity.
  for (const auto &entry : entries) {
    if (entry.id.value == id.value) {
      return entry;
    }
  }
  return std::nullopt;
}

/**
 * @brief Insert a new record only after validating its identity.
 * @tparam Record Region or civilization to register.
 * @param entries Destination slots, unchanged on rejection.
 * @param record Complete record to store by value.
 * @return Added or the first ID or capacity error.
 */
template <typename Record>
[[nodiscard]] RecordStatus
add_record(std::array<Record, WorldRecords::capacity> &entries,
           const Record record) noexcept {
  // Invalid and duplicate keys retain their meaning in a full collection.
  if (record.id.value == 0U) {
    return RecordStatus::InvalidId;
  }
  if (find_record(entries, record.id)) {
    return RecordStatus::DuplicateId;
  }
  // The first unassigned slot is the only write on success.
  for (auto &entry : entries) {
    if (entry.id.value == 0U) {
      entry = record;
      return RecordStatus::Added;
    }
  }
  return RecordStatus::Full;
}

/**
 * @brief Count occupied slots without a second mutable source of truth.
 * @tparam Record Kind of record stored in each slot.
 * @param entries Fixed collection to inspect.
 * @return The number of assigned keys, bounded by the collection capacity.
 */
template <typename Record>
[[nodiscard]] std::size_t record_count(
    const std::array<Record, WorldRecords::capacity> &entries) noexcept {
  std::size_t count{0U};
  // Only registered entries contribute to the count.
  for (const auto &entry : entries) {
    if (entry.id.value != 0U) {
      ++count;
    }
  }
  return count;
}

} // namespace

/**
 * @brief Validate a date independently of whether it can advance.
 * @param date Calendar value to check.
 * @return True if the year and named season are both valid.
 */
bool is_valid_date(const WorldDate date) noexcept {
  return season_position(date) != season_order.cend();
}

/**
 * @brief Advance a copy of a calendar date by one season.
 * @param date Opening date of the season.
 * @return The following date, or no value for invalid input or overflow.
 */
std::optional<WorldDate> next_season(const WorldDate date) noexcept {
  // The first playable spring belongs to year one.
  if (date.year == 0U) {
    return std::nullopt;
  }

  // Only winter crosses a year boundary. Name each transition explicitly.
  switch (date.season) {
  case Season::Spring:
    return WorldDate{date.year, Season::Summer};
  case Season::Summer:
    return WorldDate{date.year, Season::Autumn};
  case Season::Autumn:
    return WorldDate{date.year, Season::Winter};
  case Season::Winter:
    // The last winter is valid but has no representable successor.
    if (date.year == std::numeric_limits<std::uint32_t>::max()) {
      return std::nullopt;
    }
    return WorldDate{date.year + 1U, Season::Spring};
  }
  // A stored season may contain a value outside the named enumerators.
  return std::nullopt;
}

/**
 * @brief Order dates by year and then by calendar position.
 * @param lhs Date to compare.
 * @param rhs Reference date.
 * @return The relative order, or Invalid if either date fails validation.
 */
DateOrder compare_dates(const WorldDate lhs, const WorldDate rhs) noexcept {
  const auto left = season_position(lhs);
  const auto right = season_position(rhs);
  // A difference in years must never hide a malformed season.
  if (left == season_order.cend() || right == season_order.cend()) {
    return DateOrder::Invalid;
  }
  // Compare years directly to avoid unsigned subtraction across the year range.
  if (lhs.year != rhs.year) {
    return lhs.year < rhs.year ? DateOrder::Before : DateOrder::After;
  }
  if (left == right) {
    return DateOrder::Same;
  }
  return left < right ? DateOrder::Before : DateOrder::After;
}

/**
 * @brief Register a site without placing a settlement.
 * @param id World-local region key.
 * @return Added or the first identity or capacity error.
 */
RecordStatus WorldRecords::add_region(const RegionId id) noexcept {
  return add_record(regions_, Region{id});
}

/**
 * @brief Register a government without assigning it any towns.
 * @param id World-local civilization key.
 * @return Added or the first identity or capacity error.
 */
RecordStatus WorldRecords::add_civilization(const CivilizationId id) noexcept {
  return add_record(civilizations_, Civilization{id});
}

/**
 * @brief Validate a town and both references before committing its record.
 * @param town Settlement to place by value.
 * @return Placed or the first identity, reference, capacity or site error.
 */
PlacementStatus WorldRecords::place_settlement(const Settlement town) noexcept {
  // Reject reused identities even if the proposed region or owner changed.
  if (town.id.value == 0U) {
    return PlacementStatus::InvalidId;
  }
  if (settlement(town.id)) {
    return PlacementStatus::DuplicateId;
  }

  // Both references must resolve in this world before we test occupancy.
  if (!region(town.region)) {
    return PlacementStatus::MissingRegion;
  }
  if (!civilization(town.owner)) {
    return PlacementStatus::MissingOwner;
  }

  // A full collection takes precedence when every site is also occupied.
  const auto vacant = std::find_if(
      settlements_.begin(), settlements_.end(),
      [](const Settlement &entry) noexcept { return entry.id.value == 0U; });
  if (vacant == settlements_.end()) {
    return PlacementStatus::Full;
  }
  if (settlement_in(town.region)) {
    return PlacementStatus::OccupiedRegion;
  }

  *vacant = town;
  return PlacementStatus::Placed;
}

/**
 * @brief Read a region by stable key.
 * @param id Region key in this world.
 * @return The registered region or no value for a missing key.
 */
std::optional<Region> WorldRecords::region(const RegionId id) const noexcept {
  return find_record(regions_, id);
}

/**
 * @brief Read a civilization by stable key.
 * @param id Civilization key in this world.
 * @return The registered civilization or no value for a missing key.
 */
std::optional<Civilization>
WorldRecords::civilization(const CivilizationId id) const noexcept {
  return find_record(civilizations_, id);
}

/**
 * @brief Read a town by stable key.
 * @param id Settlement key in this world.
 * @return The placed settlement or no value for a missing key.
 */
std::optional<Settlement>
WorldRecords::settlement(const SettlementId id) const noexcept {
  return find_record(settlements_, id);
}

/**
 * @brief Resolve occupancy from the stored settlement relationships.
 * @param site Region whose occupant is requested.
 * @return The matching town or no value if no town occupies the site.
 */
std::optional<Settlement>
WorldRecords::settlement_in(const RegionId site) const noexcept {
  // Skip unused slots so their default region cannot match a zero key.
  for (const auto &town : settlements_) {
    if (town.id.value != 0U && town.region.value == site.value) {
      return town;
    }
  }
  return std::nullopt;
}

/**
 * @brief Count sites regardless of settlement placement.
 * @return Number of assigned region keys.
 */
std::size_t WorldRecords::region_count() const noexcept {
  return record_count(regions_);
}

/**
 * @brief Count governments regardless of settlement ownership.
 * @return Number of assigned civilization keys.
 */
std::size_t WorldRecords::civilization_count() const noexcept {
  return record_count(civilizations_);
}

/**
 * @brief Count placed towns.
 * @return Number of assigned settlement keys.
 */
std::size_t WorldRecords::settlement_count() const noexcept {
  return record_count(settlements_);
}

/**
 * @brief Construct a fresh simulation using the world type's initial values.
 * @return A world by value, with no shared state or failure path.
 */
World make_world() noexcept { return World{}; }

/**
 * @brief Initialize the engine directly from the requested seed.
 * @param seed Starting value, including zero.
 * @return A fresh world at the start of its random sequence.
 */
World make_world(const std::uint32_t seed) noexcept {
  return World{0U, WorldDate{}, seed};
}

/**
 * @brief Consume one raw engine result without changing other world fields.
 * @param world World whose stream advances.
 * @return The next gameplay value over the full unsigned 32-bit range.
 */
std::uint32_t next_random(World &world) noexcept {
  // The engine's result type can be wider than its 32-bit output range.
  static_assert(std::mt19937::min() == 0U);
  static_assert(std::mt19937::max() ==
                std::numeric_limits<std::uint32_t>::max());
  return static_cast<std::uint32_t>(world.random_engine());
}

} // namespace game_core
