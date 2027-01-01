#include "season.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <utility>

namespace {

using game_core::advance_season;
using game_core::next_random;
using game_core::QueueStatus;
using game_core::Season;
using game_core::SeasonState;
using game_core::SettlementRule;
using game_core::StepStatus;
using game_core::World;
using game_core::WorldDate;

// Adjacent dates separate today's edits from the next season's explicit zero.
constexpr WorldDate spring{1U, Season::Spring};
constexpr WorldDate summer{1U, Season::Summer};
constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();

/**
 * @brief Return a fixed change per slot or fail at the first missing value.
 * @tparam Changes Signed population changes in evaluation order.
 * @param slot Settlement index. The opening world does not affect these cases.
 * @return The requested change, or no result for an unconfigured slot.
 */
template <std::int32_t... Changes>
[[nodiscard]] std::optional<std::int32_t>
fixed(const World &, const std::size_t slot) noexcept {
  constexpr std::array changes{Changes...};
  if (slot >= changes.size()) {
    return std::nullopt;
  }
  return changes[slot];
}

/**
 * @brief Fail the test immediately if a rejected or empty batch calls a rule.
 * @return Never returns. Neither input may be evaluated in these cases.
 */
[[noreturn]] std::optional<std::int32_t> unexpected_call(const World &,
                                                         std::size_t) noexcept {
  std::cerr << "A settlement ran before the batch was validated\n";
  std::exit(EXIT_FAILURE);
}

/**
 * @brief Evaluate growth and loss against the same post-edit spring population.
 * @tparam Reverse Whether the loss is evaluated first.
 * @param opening Immutable world visible to this settlement.
 * @param slot Index of the contributing settlement.
 * @return A gain of the opening population or loss of half, or no result
 *         if either settlement receives the wrong world.
 */
template <bool Reverse>
[[nodiscard]] std::optional<std::int32_t>
change(const World &opening, const std::size_t slot) noexcept {
  // The second edit sets 10. Neither settlement should see the other's effect.
  if (opening.population != 10U || opening.date.year != spring.year ||
      opening.date.season != spring.season || slot >= 2U) {
    return std::nullopt;
  }
  const auto population = static_cast<std::int32_t>(opening.population);
  const bool gain = (slot == 0U) != Reverse;
  return gain ? population : -(population / 2);
}

/**
 * @brief Compare named fields, engine position, future draws and all commands.
 * @param actual State after a step.
 * @param expected Reference snapshot.
 * @return False if any observable field or subsequent draw differs.
 */
[[nodiscard]] bool same_state(const SeasonState &actual,
                              const SeasonState &expected) noexcept {
  auto left = actual.world;
  auto right = expected.world;
  if (left.population != right.population ||
      left.date.year != right.date.year ||
      left.date.season != right.date.season || left.seed != right.seed ||
      left.random_engine != right.random_engine ||
      actual.pending.size() != expected.pending.size()) {
    return false;
  }
  // Compare the next pair of draws on copies without consuming live state.
  for (std::size_t i = 0U; i < 2U; ++i) {
    if (next_random(left) != next_random(right)) {
      return false;
    }
  }
  // Include submission order and the values of future edits.
  for (std::size_t i = 0U; i < expected.pending.size(); ++i) {
    const auto a = actual.pending.at(i);
    const auto b = expected.pending.at(i);
    if (!a || !b || a->effective.year != b->effective.year ||
        a->effective.season != b->effective.season ||
        a->population != b->population) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify both the rejection reason and complete rollback.
 * @param state State to attempt to advance.
 * @param count Number of settlement slots requested.
 * @param rule Test rule or null for a missing rule.
 * @param expected Required failure status.
 * @return True only for the exact error with no published changes.
 */
[[nodiscard]] bool rejected(SeasonState &state, const std::size_t count,
                            const SettlementRule rule,
                            const StepStatus expected) noexcept {
  const auto before = state;
  const auto status = advance_season(state, count, rule);
  return status == expected && same_state(state, before);
}

/**
 * @brief Prepare a non-default stream and two spring edits around a future one.
 * @param state Fresh simulation to prepare.
 * @return False if the seeded draw or a command submission fails.
 */
[[nodiscard]] bool prepare(SeasonState &state) noexcept {
  // Advance seed zero once so silently resetting the stream is observable.
  state.world = game_core::make_world(0U);
  if (next_random(state.world) != 2357136044U) {
    return false;
  }
  // The spring value 10 supersedes 6. Summer resets population to zero.
  const auto first = state.pending.enqueue(spring, {spring, 6U});
  const auto future = state.pending.enqueue(spring, {summer, 0U});
  const auto second = state.pending.enqueue(spring, {spring, 10U});
  return first == QueueStatus::Accepted && second == QueueStatus::Accepted &&
         future == QueueStatus::Accepted;
}

/**
 * @brief Check late failure, retry, reversed contributions and one-shot edits.
 * @return False if the shared opening, result or remaining queue is wrong.
 */
[[nodiscard]] bool check_shared_opening() noexcept {
  SeasonState state{};
  if (!prepare(state)) {
    return false;
  }
  auto clean = state;
  auto reversed = state;
  SeasonState expected{state.world, {}};
  // After the last spring edit the two contributions yield 10 + 10 - 5.
  expected.world.population = 15U;
  expected.world.date = summer;
  if (expected.pending.enqueue(summer, {summer, 0U}) != QueueStatus::Accepted) {
    return false;
  }

  // The fourth slot fails after three successful contributions and both edits.
  if (!rejected(state, 4U, fixed<1, 2, 3>, StepStatus::SettlementFailed)) {
    return false;
  }
  const auto retry = advance_season(state, 2U, change<false>);
  const auto direct = advance_season(clean, 2U, change<false>);
  const auto reverse = advance_season(reversed, 2U, change<true>);
  if (retry != StepStatus::Advanced || direct != retry || reverse != retry ||
      !same_state(state, expected) || !same_state(state, clean) ||
      !same_state(state, reversed)) {
    return false;
  }
  // Summer starts at zero and gains one. Autumn must keep that gain.
  if (advance_season(state, 1U, fixed<1>) != StepStatus::Advanced ||
      state.world.population != 1U || state.pending.size() != 0U) {
    return false;
  }
  return advance_season(state, 1U, fixed<1>) == StepStatus::Advanced &&
         state.world.population == 2U && state.world.date.year == 1U &&
         state.world.date.season == Season::Winter;
}

/**
 * @brief Check batch and calendar validation before settlement evaluation.
 * @return False on a wrong failure reason or a partial update.
 */
[[nodiscard]] bool check_rejections() noexcept {
  SeasonState state{};
  if (!prepare(state)) {
    return false;
  }
  // Five exceeds the valley limit by one. A nonempty batch needs a rule.
  if (!rejected(state, 5U, unexpected_call, StepStatus::InvalidBatch) ||
      !rejected(state, 1U, nullptr, StepStatus::InvalidBatch)) {
    return false;
  }
  // Jump past the first pending command without consuming it.
  state.world.date = summer;
  if (!rejected(state, 1U, unexpected_call, StepStatus::StaleCommand)) {
    return false;
  }
  // Neither a missing year nor an unrecognized season is a valid opening.
  state.world.date = {0U, Season::Spring};
  if (!rejected(state, 1U, unexpected_call, StepStatus::InvalidDate)) {
    return false;
  }
  state.world.date = {
      1U, static_cast<Season>(std::numeric_limits<std::uint8_t>::max())};
  if (!rejected(state, 1U, unexpected_call, StepStatus::InvalidDate)) {
    return false;
  }
  // The last winter is a valid date even though its successor cannot fit.
  SeasonState final{};
  final.world.date = {maximum, Season::Winter};
  return rejected(final, 1U, unexpected_call, StepStatus::YearOverflow);
}

/**
 * @brief Check both population limits and cancellation across large changes.
 * @return False on early clamping, narrowing, wraparound or partial updates.
 */
[[nodiscard]] bool check_totals() noexcept {
  // The two inputs sit one resident inside the representable extremes.
  SeasonState low{};
  SeasonState high{};
  low.world.population = 1U;
  high.world.population = maximum - 1U;
  if (advance_season(low, 1U, fixed<-1>) != StepStatus::Advanced ||
      advance_season(high, 1U, fixed<1>) != StepStatus::Advanced ||
      low.world.population != 0U || high.world.population != maximum) {
    return false;
  }
  // Crossing either limit by one must also restore the consumed edit.
  const auto zero = low.pending.enqueue(summer, {summer, 0U});
  const auto full = high.pending.enqueue(summer, {summer, maximum});
  if (zero != QueueStatus::Accepted || full != QueueStatus::Accepted) {
    return false;
  }
  if (!rejected(low, 1U, fixed<-1>, StepStatus::PopulationOutOfRange) ||
      !rejected(high, 1U, fixed<1>, StepStatus::PopulationOutOfRange)) {
    return false;
  }
  // Both intermediate totals exceed the population range, then cancel exactly.
  constexpr auto large = std::numeric_limits<std::int32_t>::max();
  const auto deficit =
      advance_season(low, 4U, fixed<-large, -large, large, large>);
  const auto excess =
      advance_season(high, 4U, fixed<large, large, -large, -large>);
  return deficit == StepStatus::Advanced && excess == StepStatus::Advanced &&
         low.world.population == 0U && high.world.population == maximum &&
         low.pending.size() == 0U && high.pending.size() == 0U;
}

/**
 * @brief Advance one empty year, checking each date and the untouched stream.
 * @return False if a step fails or changes anything other than the date.
 */
[[nodiscard]] bool check_empty_calendar() noexcept {
  SeasonState state{};
  auto expected = state;
  // Explicit successors catch skipped seasons and premature year changes.
  constexpr std::array dates{summer, WorldDate{1U, Season::Autumn},
                             WorldDate{1U, Season::Winter},
                             WorldDate{2U, Season::Spring}};
  for (const auto date : dates) {
    expected.world.date = date;
    const auto status = advance_season(state, 0U, unexpected_call);
    if (status != StepStatus::Advanced || !same_state(state, expected)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Resolve a full queue without any settlement rules.
 * @return False if a due edit is missed or the last edit fails to win.
 */
[[nodiscard]] bool check_full_queue() noexcept {
  SeasonState state{};
  // Number edits from one so the final amount equals the queue capacity.
  constexpr auto capacity = game_core::CommandQueue::capacity;
  for (std::uint32_t amount = 1U; amount <= capacity; ++amount) {
    const auto result = state.pending.enqueue(spring, {spring, amount});
    if (result != QueueStatus::Accepted) {
      return false;
    }
  }
  const auto status = advance_season(state, 0U, nullptr);
  return status == StepStatus::Advanced && state.pending.size() == 0U &&
         state.world.population == capacity && state.world.date.year == 1U &&
         state.world.date.season == Season::Summer;
}

/**
 * @brief Compare four single steps with two groups of two headless steps.
 * @return False if grouping affects the result or winter fails to roll over.
 */
[[nodiscard]] bool check_grouping() noexcept {
  SeasonState single{};
  if (!prepare(single)) {
    return false;
  }
  auto grouped = single;
  // Use all four slots with distinct contributions to reveal missed slots.
  constexpr SettlementRule rule = fixed<1, 10, 100, 1000>;
  for (std::size_t i = 0U; i < 4U; ++i) {
    if (advance_season(single, 4U, rule) != StepStatus::Advanced) {
      return false;
    }
  }
  // Simulate two frames that each request two complete steps.
  for (std::size_t frame = 0U; frame < 2U; ++frame) {
    for (std::size_t step = 0U; step < 2U; ++step) {
      if (advance_season(grouped, 4U, rule) != StepStatus::Advanced) {
        return false;
      }
    }
  }
  // The summer reset leaves three seasons of 1111 residents each.
  return single.world.population == 3333U && single.world.date.year == 2U &&
         single.world.date.season == Season::Spring &&
         same_state(single, grouped);
}

} // namespace

/**
 * @brief Exercise the seasonal transaction even with assertions disabled.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(game_core::max_settlements == 4U); // Four valley locations.
  static_assert(
      noexcept(advance_season(std::declval<SeasonState &>(), 0U, nullptr)));
  if (!check_empty_calendar()) {
    std::cerr << "Empty season or year rollover failed\n";
    return EXIT_FAILURE;
  }
  if (!check_full_queue()) {
    std::cerr << "Full queue or empty batch handling failed\n";
    return EXIT_FAILURE;
  }
  if (!check_shared_opening()) {
    std::cerr << "Shared opening, rollback, retry or edit timing failed\n";
    return EXIT_FAILURE;
  }
  if (!check_rejections()) {
    std::cerr << "Batch, stale command or calendar rejection failed\n";
    return EXIT_FAILURE;
  }
  if (!check_totals()) {
    std::cerr << "Incorrect final population or intermediate clamping\n";
    return EXIT_FAILURE;
  }
  if (!check_grouping()) {
    std::cerr << "Grouping changed the seasonal result\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
