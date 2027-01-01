#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

using game_core::compare_dates;
using game_core::DateOrder;
using game_core::is_valid_date;
using game_core::next_season;
using game_core::Season;
using game_core::WorldDate;

// Two complete years exercise the same rollover twice from a fresh world.
constexpr std::array timeline{
    WorldDate{1U, Season::Spring}, WorldDate{1U, Season::Summer},
    WorldDate{1U, Season::Autumn}, WorldDate{1U, Season::Winter},
    WorldDate{2U, Season::Spring}, WorldDate{2U, Season::Summer},
    WorldDate{2U, Season::Autumn}, WorldDate{2U, Season::Winter},
    WorldDate{3U, Season::Spring}};

/**
 * @brief Check independent date fields without relying on the comparator.
 * @param actual Date returned by the calendar.
 * @param expected Known year and season.
 * @return True only if both fields match and the date is valid.
 */
[[nodiscard]] bool matches(const WorldDate actual,
                           const WorldDate expected) noexcept {
  return actual.year == expected.year && actual.season == expected.season &&
         is_valid_date(actual);
}

/**
 * @brief Follow eight real transitions from the factory date.
 * @return False for a missing or incorrect date or a changed input world.
 */
[[nodiscard]] bool check_transitions() {
  const auto world = game_core::make_world();
  auto current = world.date;

  // Index zero is the starting date. Feed each result into the next step.
  for (std::size_t step = 1U; step < timeline.size(); ++step) {
    const auto next = next_season(current);
    if (!next || !matches(*next, timeline[step])) {
      std::cerr << "Incorrect calendar transition at step " << step << '\n';
      return false;
    }
    current = *next;
  }
  // Only the local date should advance.
  if (!matches(world.date, timeline.front()) || world.population != 0U) {
    std::cerr << "The starting world changed during calendar advancement\n";
    return false;
  }
  return true;
}

/**
 * @brief Compare every pair on the timeline in both directions.
 * @return False on a wrong order, including equality or a year boundary.
 */
[[nodiscard]] bool check_order() {
  // The golden timeline supplies the ordering independently of the enum.
  for (std::size_t i = 0U; i < timeline.size(); ++i) {
    const auto date = timeline[i];
    if (compare_dates(date, date) != DateOrder::Same) {
      std::cerr << "Date at index " << i << " did not equal itself\n";
      return false;
    }
    // Include nonadjacent dates and the same season in different years.
    for (std::size_t j = i + 1U; j < timeline.size(); ++j) {
      if (compare_dates(date, timeline[j]) != DateOrder::Before ||
          compare_dates(timeline[j], date) != DateOrder::After) {
        std::cerr << "Incorrect order at indices " << i << " and " << j << '\n';
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Exercise the last legal year increment and the final winter.
 * @return False if a valid transition is lost or the calendar wraps.
 */
[[nodiscard]] bool check_year_limit() noexcept {
  constexpr auto last = std::numeric_limits<std::uint32_t>::max();
  constexpr WorldDate final_winter{last, Season::Winter};
  const auto spring = next_season({last - 1U, Season::Winter});
  const auto winter = next_season({last, Season::Autumn});

  // Compare distant years as well as the last rollover to catch wraparound.
  return spring && matches(*spring, {last, Season::Spring}) && winter &&
         matches(*winter, final_winter) && !next_season(final_winter) &&
         compare_dates(timeline.front(), final_winter) == DateOrder::Before &&
         compare_dates(final_winter, timeline.front()) == DateOrder::After;
}

/**
 * @brief Check invalid dates against every calendar operation.
 * @return False if an invalid input is accepted on either side of a comparison.
 */
[[nodiscard]] bool check_invalid_dates() noexcept {
  // The largest stored byte is outside the four named seasons.
  constexpr auto unknown =
      static_cast<Season>(std::numeric_limits<std::uint8_t>::max());
  constexpr std::array invalid{WorldDate{0U, Season::Spring},
                               WorldDate{0U, Season::Winter},
                               WorldDate{1U, unknown}, WorldDate{2U, unknown}};

  // Include equal and different years so no comparison can bypass validation.
  for (const auto date : invalid) {
    if (is_valid_date(date) || next_season(date) ||
        compare_dates(date, timeline.front()) != DateOrder::Invalid ||
        compare_dates(timeline.front(), date) != DateOrder::Invalid ||
        compare_dates(date, date) != DateOrder::Invalid) {
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Run calendar checks in both debug and release configurations.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE on a calendar violation.
 */
int main() {
  static_assert(noexcept(is_valid_date(WorldDate{})));
  static_assert(noexcept(next_season(WorldDate{})));
  static_assert(noexcept(compare_dates(WorldDate{}, WorldDate{})));

  // Use explicit failures so NDEBUG cannot disable the test.
  if (!check_transitions() || !check_order()) {
    return EXIT_FAILURE;
  }
  if (!check_year_limit()) {
    std::cerr << "Incorrect behavior at the maximum year\n";
    return EXIT_FAILURE;
  }
  if (!check_invalid_dates()) {
    std::cerr << "Accepted an invalid calendar date\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
