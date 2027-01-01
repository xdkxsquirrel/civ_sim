#ifndef CIV_SIM_GAME_CORE_WORLD_HPP
#define CIV_SIM_GAME_CORE_WORLD_HPP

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

/** @brief Population, calendar and random stream owned by one simulation. */
struct World {
  std::uint32_t population{0U};
  WorldDate date{};
  // Replay starts from the seed. A world copy resumes at the engine position.
  std::uint32_t seed{std::mt19937::default_seed};
  std::mt19937 random_engine{seed};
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
