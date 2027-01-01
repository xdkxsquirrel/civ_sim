#ifndef CIV_SIM_GAME_CORE_WORLD_HPP
#define CIV_SIM_GAME_CORE_WORLD_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

namespace game_core {

/** @brief Seasons in calendar order, beginning with spring. */
enum class Season : std::uint8_t { Spring, Summer, Autumn, Winter };

/** @brief Shared simulation date, independent of the system clock. */
struct WorldDate {
  std::uint32_t year{1U}; // Years are one-based from the start of the world.
  Season season{Season::Spring};
};

/** @brief Chronological order of two dates, or Invalid for malformed input. */
enum class DateOrder : std::uint8_t { Before, Same, After, Invalid };

/**
 * @brief Check whether a date belongs to the simulation calendar.
 * @param date Candidate date, including the last representable winter.
 * @return True for a positive year and one of the four named seasons.
 */
[[nodiscard]] bool is_valid_date(WorldDate date) noexcept;

/**
 * @brief Calculate the next season without advancing the world.
 * @param date Starting date for one seasonal transition.
 * @return The successor, or no value for an invalid date or year overflow.
 */
[[nodiscard]] std::optional<WorldDate> next_season(WorldDate date) noexcept;

/**
 * @brief Compare dates in chronological order.
 * @param lhs Date to place relative to the reference date.
 * @param rhs Reference date.
 * @return Before, Same or After, or Invalid if either date is malformed.
 */
[[nodiscard]] DateOrder compare_dates(WorldDate lhs, WorldDate rhs) noexcept;

/** @brief Stable region key within a world. Zero is unassigned. */
struct RegionId {
  std::uint16_t value{0U};
};

/** @brief Stable civilization key within a world. Zero is unassigned. */
struct CivilizationId {
  std::uint16_t value{0U};
};

/** @brief Stable settlement key within a world. Zero is unassigned. */
struct SettlementId {
  std::uint16_t value{0U};
};

/** @brief A location that can exist before a town is founded. */
struct Region {
  RegionId id{};
};

/** @brief A government that can own settlements in this world. */
struct Civilization {
  CivilizationId id{};
};

/** @brief A town identified independently of its location and owner. */
struct Settlement {
  SettlementId id{};
  RegionId region{};
  CivilizationId owner{};
};

/** @brief Result of registering a region or civilization. */
enum class RecordStatus : std::uint8_t { Added, InvalidId, DuplicateId, Full };

/** @brief Placement result with errors listed in validation order. */
enum class PlacementStatus : std::uint8_t {
  Placed,
  InvalidId,
  DuplicateId,
  MissingRegion,
  MissingOwner,
  Full,
  OccupiedRegion
};

/** @brief Independently copyable records keyed by type and world. */
class WorldRecords {
public:
  // Budget one record of each type per planned Alder Valley location.
  static constexpr std::size_t capacity{4U};

  /**
   * @brief Register a region without changing existing keys.
   * @param id Region key to reserve.
   * @return Added, or InvalidId, DuplicateId or Full in rejection order.
   */
  [[nodiscard]] RecordStatus add_region(RegionId id) noexcept;

  /**
   * @brief Register a governing civilization independently of regions.
   * @param id Civilization key to reserve.
   * @return Added, or InvalidId, DuplicateId or Full in rejection order.
   */
  [[nodiscard]] RecordStatus add_civilization(CivilizationId id) noexcept;

  /**
   * @brief Place one town in a vacant region for a registered civilization.
   * @param town New settlement with its own ID, region and governing owner.
   * @return Placed or the first placement error. Rejection changes nothing.
   */
  [[nodiscard]] PlacementStatus place_settlement(Settlement town) noexcept;

  /**
   * @brief Look up a region in this world.
   * @param id Region key to resolve.
   * @return A copy of the region or no value for zero or an unknown key.
   */
  [[nodiscard]] std::optional<Region> region(RegionId id) const noexcept;

  /**
   * @brief Look up a civilization in this world.
   * @param id Civilization key to resolve.
   * @return A copy of the civilization or no value for zero or an unknown key.
   */
  [[nodiscard]] std::optional<Civilization>
  civilization(CivilizationId id) const noexcept;

  /**
   * @brief Look up a settlement in this world.
   * @param id Settlement key to resolve.
   * @return A copy of the town or no value for zero or an unknown key.
   */
  [[nodiscard]] std::optional<Settlement>
  settlement(SettlementId id) const noexcept;

  /**
   * @brief Find the town occupying a region.
   * @param site Region key in this world.
   * @return A copy of the town or no value for a vacant or unknown site.
   *         Confirm region(site) exists before treating a site as vacant.
   */
  [[nodiscard]] std::optional<Settlement>
  settlement_in(RegionId site) const noexcept;

  /**
   * @brief Inspect region occupancy.
   * @return Number of registered regions, including vacant sites.
   */
  [[nodiscard]] std::size_t region_count() const noexcept;

  /**
   * @brief Inspect civilization occupancy.
   * @return Number of registered civilizations.
   */
  [[nodiscard]] std::size_t civilization_count() const noexcept;

  /**
   * @brief Inspect settlement occupancy.
   * @return Number of placed settlements.
   */
  [[nodiscard]] std::size_t settlement_count() const noexcept;

private:
  // An unassigned ID marks a free slot in each independent collection.
  std::array<Region, capacity> regions_{};
  std::array<Civilization, capacity> civilizations_{};
  std::array<Settlement, capacity> settlements_{};
};

/** @brief Population, date, random stream and records of one simulation. */
struct World {
  std::uint32_t population{0U};
  WorldDate date{};
  // Replay starts from the seed. A world copy resumes at the engine position.
  std::uint32_t seed{std::mt19937::default_seed};
  std::mt19937 random_engine{seed};
  WorldRecords records{};
};

/**
 * @brief Start a world with the standard MT19937 default seed.
 * @return An independent, empty world in spring of year one.
 */
[[nodiscard]] World make_world() noexcept;

/**
 * @brief Start a simulation with a reproducible gameplay stream.
 * @param seed Original seed. Every 32-bit unsigned value is valid.
 * @return An empty world in spring of year one with no draws consumed.
 */
[[nodiscard]] World make_world(std::uint32_t seed) noexcept;

/**
 * @brief Advance only the supplied world's gameplay stream by one draw.
 * @param world Simulation that owns the engine.
 * @return One raw 32-bit result, with no failure case.
 */
[[nodiscard]] std::uint32_t next_random(World &world) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_WORLD_HPP
