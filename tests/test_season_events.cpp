#include "season.hpp"

#include <algorithm>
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

using game_core::advance_season;
using game_core::CommandQueue;
using game_core::EventKind;
using game_core::QueueStatus;
using game_core::Season;
using game_core::SeasonEvent;
using game_core::SeasonHistory;
using game_core::SeasonState;
using game_core::StepStatus;
using game_core::World;
using game_core::WorldDate;

// Explicit calendar dates keep the reference independent of next_season.
constexpr WorldDate spring{1U, Season::Spring};
constexpr WorldDate summer{1U, Season::Summer};
constexpr WorldDate autumn{1U, Season::Autumn};
constexpr WorldDate winter{1U, Season::Winter};
constexpr WorldDate next_spring{2U, Season::Spring};
constexpr auto capacity = SeasonHistory::capacity;

/**
 * @brief Supply the worked example's gain or fail a second settlement.
 * @param slot Only the first slot contributes, regardless of the opening.
 * @return Five residents for slot zero, otherwise no result.
 */
[[nodiscard]] std::optional<std::int32_t>
gain(const World &, const std::size_t slot) noexcept {
  if (slot != 0U) {
    return std::nullopt;
  }
  return 5;
}

/**
 * @brief Compare every field, distinguishing command zero from no command.
 * @param actual Event read from history.
 * @param expected Reference event at this position.
 * @return False for a missing or mismatched event.
 */
[[nodiscard]] bool matches(const std::optional<SeasonEvent> &actual,
                           const SeasonEvent &expected) noexcept {
  return actual && actual->date.year == expected.date.year &&
         actual->date.season == expected.date.season &&
         actual->kind == expected.kind && actual->before == expected.before &&
         actual->after == expected.after &&
         actual->command_index == expected.command_index;
}

/**
 * @brief Check occupancy and rejection of untrusted read offsets.
 * @param history Records under test.
 * @param written Total committed events since the start of the run.
 * @return False for premature truncation, a wrong count or an invalid read.
 */
[[nodiscard]] bool check_bounds(const SeasonHistory &history,
                                const std::size_t written) noexcept {
  const auto retained = std::min(written, capacity);
  return history.size() == retained &&
         history.truncated() == (written > capacity) && !history.at(retained) &&
         !history.at(std::numeric_limits<std::size_t>::max());
}

/**
 * @brief Check edits, explicit zero, a repeated value and quiet seasons.
 * @return False for a wrong event, premature edit or missing rollover.
 */
[[nodiscard]] bool check_timeline() noexcept {
  SeasonState state{};
  if (!check_bounds(state.history, 0U)) {
    return false;
  }
  // Submit a future edit between today's edits to test date-local indices.
  constexpr std::array edits{game_core::DatedCommand{spring, 6U},
                             game_core::DatedCommand{summer, 0U},
                             game_core::DatedCommand{spring, 10U},
                             game_core::DatedCommand{summer, 0U}};
  for (const auto edit : edits) {
    if (state.pending.enqueue(spring, edit) != QueueStatus::Accepted) {
      return false;
    }
  }

  // The two summer commands have the same effect but distinct indices.
  constexpr std::array<SeasonEvent, 8U> expected{{
      {spring, EventKind::PopulationSet, 0U, 6U, 0U},
      {spring, EventKind::PopulationSet, 6U, 10U, 1U},
      {spring, EventKind::SeasonCompleted, 10U, 15U, std::nullopt},
      {summer, EventKind::PopulationSet, 15U, 0U, 0U},
      {summer, EventKind::PopulationSet, 0U, 0U, 1U},
      {summer, EventKind::SeasonCompleted, 0U, 0U, std::nullopt},
      {autumn, EventKind::SeasonCompleted, 0U, 0U, std::nullopt},
      {winter, EventKind::SeasonCompleted, 0U, 0U, std::nullopt},
  }};
  constexpr std::array successors{summer, autumn, winter, next_spring};
  // Each season contributes its edits plus one completion.
  constexpr std::array counts{3U, 6U, 7U, 8U};
  for (std::size_t i = 0U; i < successors.size(); ++i) {
    const auto status = i == 0U ? advance_season(state, 1U, gain)
                                : advance_season(state, 0U, nullptr);
    if (status != StepStatus::Advanced ||
        state.world.date.year != successors[i].year ||
        state.world.date.season != successors[i].season ||
        state.world.population != expected[counts[i] - 1U].after ||
        state.pending.size() != (i == 0U ? 2U : 0U) ||
        !check_bounds(state.history, counts[i])) {
      return false;
    }
    // Recheck earlier records after the original commands have been removed.
    for (std::size_t j = 0U; j < counts[i]; ++j) {
      if (!matches(state.history.at(j), expected[j])) {
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Exercise each occupancy and the first overwrite after two full wraps.
 * @return False if a record is lost early or its logical position changes.
 */
[[nodiscard]] bool check_wraparound() noexcept {
  constexpr std::array seasons{Season::Spring, Season::Summer, Season::Autumn,
                               Season::Winter};
  SeasonState state{};
  // Fill once, overwrite the entire ring twice, then cross the seam again.
  for (std::size_t written = 1U; written <= 3U * capacity + 1U; ++written) {
    if (advance_season(state, 1U, gain) != StepStatus::Advanced ||
        !check_bounds(state.history, written)) {
      return false;
    }
    // With one completion per step, absolute position fixes date and amount.
    const auto retained = std::min(written, capacity);
    for (std::size_t i = 0U; i < retained; ++i) {
      const auto step = written - retained + i;
      const auto year = static_cast<std::uint32_t>(step / seasons.size() + 1U);
      const WorldDate date{year, seasons[step % seasons.size()]};
      const auto before = static_cast<std::uint32_t>(step * 5U);
      if (!matches(state.history.at(i), {date, EventKind::SeasonCompleted,
                                         before, before + 5U, std::nullopt})) {
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Compare all observable simulation data without advancing either run.
 * @param left State after an attempted step or replay.
 * @param right Original snapshot or reference run.
 * @return False for a different world, stream, pending edit or event.
 */
[[nodiscard]] bool same_state(const SeasonState &left,
                              const SeasonState &right) noexcept {
  auto a = left.world;
  auto b = right.world;
  if (a.population != b.population || a.date.year != b.date.year ||
      a.date.season != b.date.season || a.seed != b.seed ||
      a.random_engine != b.random_engine ||
      left.pending.size() != right.pending.size() ||
      left.history.size() != right.history.size() ||
      left.history.truncated() != right.history.truncated()) {
    return false;
  }
  // Check two subsequent draws on copies to verify the stream position.
  for (std::size_t i = 0U; i < 2U; ++i) {
    if (game_core::next_random(a) != game_core::next_random(b)) {
      return false;
    }
  }
  // Pending commands must remain in the same order after a failed step.
  for (std::size_t i = 0U; i < right.pending.size(); ++i) {
    const auto x = left.pending.at(i);
    const auto y = right.pending.at(i);
    if (!x || !y || x->effective.year != y->effective.year ||
        x->effective.season != y->effective.season ||
        x->population != y->population) {
      return false;
    }
  }
  // Check the complete retained sequence, including the oldest record.
  for (std::size_t i = 0U; i < right.history.size(); ++i) {
    const auto event = right.history.at(i);
    if (!event || !matches(left.history.at(i), *event)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Fill two seasons with distinct edits and queue the next two dates.
 * @param state Fresh run to prepare for rollback or replay.
 * @return False for missing commands, unexpected draws or premature eviction.
 */
[[nodiscard]] bool prepare_full(SeasonState &state) noexcept {
  // Start after the known first draw of seed zero to expose stream resets.
  state.world = game_core::make_world(0U);
  if (game_core::next_random(state.world) != 2357136044U) {
    return false;
  }
  // Consecutive amounts identify every command across both full queues.
  std::uint32_t amount{0U};
  std::size_t written{0U};
  for (const auto date : std::array{spring, summer}) {
    const auto opening = amount;
    for (std::size_t i = 0U; i < CommandQueue::capacity; ++i) {
      ++amount;
      if (state.pending.enqueue(date, {date, amount}) !=
          QueueStatus::Accepted) {
        return false;
      }
    }
    if (advance_season(state, 0U, nullptr) != StepStatus::Advanced) {
      return false;
    }
    // All indices, including the last slot, must restart on the new date.
    for (std::size_t i = 0U; i < CommandQueue::capacity; ++i) {
      const auto prior = opening + static_cast<std::uint32_t>(i);
      if (!matches(state.history.at(written + i),
                   {date, EventKind::PopulationSet, prior, prior + 1U, i})) {
        return false;
      }
    }
    written += CommandQueue::capacity + 1U;
    if (!matches(
            state.history.at(written - 1U),
            {date, EventKind::SeasonCompleted, amount, amount, std::nullopt})) {
      return false;
    }
  }
  // Autumn stages two edits. Winter's maximum will reject any further gain.
  constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
  constexpr std::array edits{game_core::DatedCommand{autumn, 6U},
                             game_core::DatedCommand{winter, maximum},
                             game_core::DatedCommand{autumn, 10U}};
  for (const auto edit : edits) {
    if (state.pending.enqueue(autumn, edit) != QueueStatus::Accepted) {
      return false;
    }
  }
  return check_bounds(state.history, capacity);
}

/**
 * @brief Check rollback at capacity both before and after the first eviction.
 * @return False if failure or retry loses, reorders or duplicates an event.
 */
[[nodiscard]] bool check_rollback() noexcept {
  SeasonState state{};
  if (!prepare_full(state)) {
    return false;
  }
  const auto before = state;
  // Both autumn edits would evict records before the second settlement fails.
  const auto failure = advance_season(state, 2U, gain);
  if (failure != StepStatus::SettlementFailed || !same_state(state, before)) {
    return false;
  }
  auto clean = before;
  const auto retry = advance_season(state, 1U, gain);
  const auto direct = advance_season(clean, 1U, gain);
  if (retry != StepStatus::Advanced || direct != retry ||
      !same_state(state, clean) || !check_bounds(before.history, capacity)) {
    return false;
  }
  // Two edits and one completion displace exactly the first three records.
  constexpr std::array<SeasonEvent, 3U> added{{
      {autumn, EventKind::PopulationSet, 2U * CommandQueue::capacity, 6U, 0U},
      {autumn, EventKind::PopulationSet, 6U, 10U, 1U},
      {autumn, EventKind::SeasonCompleted, 10U, 15U, std::nullopt},
  }};
  if (!check_bounds(state.history, capacity + added.size()) ||
      !matches(before.history.at(0U),
               {spring, EventKind::PopulationSet, 0U, 1U, 0U})) {
    return false;
  }
  constexpr auto kept = capacity - added.size();
  // Confirm the suffix of the untouched copy precedes the new records.
  for (std::size_t i = 0U; i < kept; ++i) {
    const auto original = before.history.at(i + added.size());
    if (!original || !matches(state.history.at(i), *original)) {
      return false;
    }
  }
  for (std::size_t i = 0U; i < added.size(); ++i) {
    if (!matches(state.history.at(kept + i), added[i])) {
      return false;
    }
  }
  // A later overflow must preserve the already truncated ring and winter edit.
  const auto truncated = state;
  const auto overflow = advance_season(state, 1U, gain);
  return overflow == StepStatus::PopulationOutOfRange &&
         same_state(state, truncated);
}

/**
 * @brief Compare four single steps with two frames of two steps.
 * @return False if grouping affects any record, pending edit or future draw.
 */
[[nodiscard]] bool check_grouping() noexcept {
  SeasonState single{};
  SeasonState grouped{};
  // Replay the same seed and inputs independently, keeping a future edit.
  for (auto *state : std::array{&single, &grouped}) {
    state->world = game_core::make_world(0U);
    constexpr std::array edits{game_core::DatedCommand{spring, 6U},
                               game_core::DatedCommand{spring, 10U},
                               game_core::DatedCommand{next_spring, 0U}};
    for (const auto edit : edits) {
      if (state->pending.enqueue(spring, edit) != QueueStatus::Accepted) {
        return false;
      }
    }
  }
  // Interleave frames while advancing each world through its first year.
  for (std::size_t frame = 0U; frame < 4U; ++frame) {
    if (advance_season(single, 1U, gain) != StepStatus::Advanced) {
      return false;
    }
    // The slower display requests two steps every other frame.
    if (frame % 2U == 1U) {
      for (std::size_t step = 0U; step < 2U; ++step) {
        if (advance_season(grouped, 1U, gain) != StepStatus::Advanced) {
          return false;
        }
      }
    }
  }
  // The last spring edit plus four gains leaves 30 and one unconsumed edit.
  return single.world.population == 30U && single.pending.size() == 1U &&
         check_bounds(single.history, 6U) && same_state(single, grouped);
}

} // namespace

/**
 * @brief Test the public history contract with or without debug assertions.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(capacity == 2U * (CommandQueue::capacity + 1U));
  static_assert(std::is_nothrow_copy_constructible_v<SeasonHistory>);
  static_assert(noexcept(std::declval<const SeasonHistory &>().size()));
  static_assert(noexcept(std::declval<const SeasonHistory &>().truncated()));
  static_assert(noexcept(std::declval<const SeasonHistory &>().at(0U)));
  if (!check_timeline()) {
    std::cerr << "Season timeline, date or command index failed\n";
    return EXIT_FAILURE;
  }
  if (!check_wraparound()) {
    std::cerr << "History order, read bounds or truncation failed\n";
    return EXIT_FAILURE;
  }
  if (!check_rollback()) {
    std::cerr << "Full history rollback, retry or independence failed\n";
    return EXIT_FAILURE;
  }
  if (!check_grouping()) {
    std::cerr << "Grouped frame replay diverged\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
