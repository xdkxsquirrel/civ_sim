#include "commands.hpp"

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

using game_core::CommandQueue;
using game_core::DatedCommand;
using game_core::QueueStatus;
using game_core::Season;
using game_core::WorldDate;

// The first year boundary allows both past and future submissions in tests.
constexpr WorldDate spring{1U, Season::Spring};
constexpr WorldDate summer{1U, Season::Summer};
constexpr WorldDate winter{1U, Season::Winter};
constexpr WorldDate next_spring{2U, Season::Spring};

/**
 * @brief Check a returned command without relying on the date comparator.
 * @param actual Result of reading or removing an edit.
 * @param expected Date and population expected at this position.
 * @return False for an absent edit or any mismatched field.
 */
[[nodiscard]] bool matches(const std::optional<DatedCommand> &actual,
                           const DatedCommand expected) noexcept {
  return actual && actual->effective.year == expected.effective.year &&
         actual->effective.season == expected.effective.season &&
         actual->population == expected.population;
}

/**
 * @brief Exercise stable ordering, duplicate retention and independent copies.
 * @return False on a missing, reordered, shared or unexpected command.
 */
[[nodiscard]] bool check_order() noexcept {
  // Nonmonotonic amounts distinguish submission order from population order.
  constexpr DatedCommand first_summer{summer, 9U};
  constexpr DatedCommand second_summer{summer, 2U};
  constexpr DatedCommand today{spring, 0U};
  constexpr DatedCommand winter_edit{winter, 1U};
  constexpr DatedCommand next_year{next_spring, 3U};
  constexpr std::array submitted{winter_edit, first_summer, next_year,
                                 second_summer, today};
  constexpr std::array expected{today, first_summer, second_summer, winter_edit,
                                next_year};
  CommandQueue queue{};
  // A fresh queue has no readable entries, even after an empty pop.
  if (queue.at(0U) || queue.pop_front() || queue.size() != 0U) {
    return false;
  }
  // Submit in deliberately mixed order, including the current season last.
  for (const auto command : submitted) {
    if (queue.enqueue(spring, command) != QueueStatus::Accepted) {
      return false;
    }
  }

  // Draining the copy must leave every position in the original accessible.
  auto copy = queue;
  for (std::size_t i = 0U; i < expected.size(); ++i) {
    if (copy.size() != expected.size() - i ||
        !matches(copy.pop_front(), expected[i]) ||
        !matches(queue.at(i), expected[i])) {
      return false;
    }
  }
  if (copy.size() != 0U || copy.pop_front() ||
      queue.size() != expected.size() || queue.at(queue.size()) ||
      queue.at(std::numeric_limits<std::size_t>::max())) {
    return false;
  }

  // Repeat the first summer edit and retain the later winter and spring.
  if (queue.enqueue(spring, first_summer) != QueueStatus::Accepted) {
    return false;
  }
  constexpr std::array with_duplicate{today,        first_summer, second_summer,
                                      first_summer, winter_edit,  next_year};
  for (const auto command : with_duplicate) {
    if (!matches(queue.pop_front(), command)) {
      return false;
    }
  }
  return queue.size() == 0U;
}

/**
 * @brief Exercise date rejection both with a free slot and at capacity.
 * @param queue Queue whose pending commands must survive each rejection.
 * @return False for a wrong status or changed size.
 */
[[nodiscard]] bool check_rejections(CommandQueue &queue) noexcept {
  // Year zero and the largest season byte are outside the calendar.
  constexpr WorldDate no_year{0U, Season::Spring};
  constexpr WorldDate unknown{
      1U, static_cast<Season>(std::numeric_limits<std::uint8_t>::max())};
  const auto before = queue.size();
  // Invalid dates outrank past dates, which in turn outrank a full queue.
  for (const auto invalid : std::array{no_year, unknown}) {
    const auto bad_now = queue.enqueue(invalid, {spring, 0U});
    const auto bad_edit = queue.enqueue(next_spring, {invalid, 0U});
    if (bad_now != QueueStatus::InvalidDate ||
        bad_edit != QueueStatus::InvalidDate) {
      return false;
    }
  }
  const auto previous_year = queue.enqueue(next_spring, {winter, 0U});
  const auto same_year = queue.enqueue(winter, {summer, 0U});
  return previous_year == QueueStatus::PastDate &&
         same_year == QueueStatus::PastDate && queue.size() == before;
}

/**
 * @brief Fill every slot, reject overflow and reuse the first released slot.
 * @return False if any pending edit is lost, changed or displaced incorrectly.
 */
[[nodiscard]] bool check_capacity() noexcept {
  CommandQueue queue{};
  // Distinct populations identify all 16 entries with a single effective date.
  for (std::uint32_t amount = 0U; amount < CommandQueue::capacity; ++amount) {
    if (queue.size() != amount ||
        queue.enqueue(spring, {winter, amount}) != QueueStatus::Accepted) {
      return false;
    }
    // Reject malformed or stale edits even when only one slot is occupied.
    if (amount == 0U && !check_rejections(queue)) {
      return false;
    }
  }
  // An earlier edit must never evict a later one when all slots are occupied.
  constexpr DatedCommand earlier{summer,
                                 std::numeric_limits<std::uint32_t>::max()};
  if (!check_rejections(queue) ||
      queue.enqueue(spring, earlier) != QueueStatus::Full ||
      queue.size() != CommandQueue::capacity ||
      queue.at(CommandQueue::capacity)) {
    return false;
  }
  // Compare all stored fields after every kind of rejection.
  for (std::uint32_t amount = 0U; amount < CommandQueue::capacity; ++amount) {
    if (!matches(queue.at(amount), {winter, amount})) {
      return false;
    }
  }
  // Refill at the front to force the largest possible shift in both directions.
  if (!matches(queue.pop_front(), {winter, 0U}) ||
      queue.enqueue(spring, earlier) != QueueStatus::Accepted ||
      queue.size() != CommandQueue::capacity ||
      !matches(queue.pop_front(), earlier)) {
    return false;
  }
  // The original entries after the first must retain their submission order.
  for (std::uint32_t amount = 1U; amount < CommandQueue::capacity; ++amount) {
    if (!matches(queue.pop_front(), {winter, amount})) {
      return false;
    }
  }
  return queue.size() == 0U && !queue.pop_front();
}

} // namespace

/**
 * @brief Check the public queue contract without relying on debug assertions.
 * @return EXIT_SUCCESS for a valid queue or EXIT_FAILURE with a diagnostic.
 */
int main() {
  // Missing fields must fail construction. An explicit zero remains valid.
  static_assert(!std::is_default_constructible_v<DatedCommand>);
  static_assert(!std::is_constructible_v<DatedCommand, WorldDate>);
  static_assert(!std::is_constructible_v<DatedCommand, std::uint32_t>);
  static_assert(std::is_nothrow_copy_constructible_v<CommandQueue>);
  static_assert(CommandQueue::capacity == 16U); // Four seasons for four years.
  static_assert(
      noexcept(std::declval<CommandQueue &>().enqueue(spring, {spring, 0U})));
  static_assert(noexcept(std::declval<const CommandQueue &>().size()));
  static_assert(noexcept(std::declval<const CommandQueue &>().at(0U)));
  static_assert(noexcept(std::declval<CommandQueue &>().pop_front()));

  if (!check_order()) {
    std::cerr << "Queue order, read bounds or copy independence failed\n";
    return EXIT_FAILURE;
  }
  if (!check_capacity()) {
    std::cerr << "Queue capacity, rejection or slot reuse failed\n";
    return EXIT_FAILURE;
  }
  // The storage budget does not restrict the scheduling horizon.
  CommandQueue queue{};
  constexpr DatedCommand last{
      {std::numeric_limits<std::uint32_t>::max(), Season::Winter}, 0U};
  if (queue.enqueue(spring, last) != QueueStatus::Accepted ||
      !matches(queue.pop_front(), last)) {
    std::cerr << "Failed to schedule the final representable winter\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
