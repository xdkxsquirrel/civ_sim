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
