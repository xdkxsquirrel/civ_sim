#include "season.hpp"

#include <iterator>
#include <limits>

namespace game_core {
namespace {

/**
 * @brief Identify the leading commands for the opening date.
 * @param state World and queue before applying any edits.
 * @return Number due today, or no value for stale or unreadable commands.
 */
[[nodiscard]] std::optional<std::size_t>
due_command_count(const SeasonState &state) noexcept {
  // The queue is chronological, so the first future edit ends today's work.
  const auto count = state.pending.size();
  for (std::size_t i = 0U; i < count; ++i) {
    const auto edit = state.pending.at(i);
    if (!edit) {
      return std::nullopt;
    }

    // Reject stale edits before staging any changes to the history.
    switch (compare_dates(edit->effective, state.world.date)) {
    case DateOrder::Invalid:
    case DateOrder::Before:
      return std::nullopt;
    case DateOrder::After:
      return i;
    case DateOrder::Same:
      break;
    }
  }
  return count;
}

} // namespace

/**
 * @brief Read by chronological position across the end of the ring.
 * @param index Zero-based offset from the oldest event.
 * @return The retained record by value, or no value for an invalid offset.
 */
std::optional<SeasonEvent>
SeasonHistory::at(const std::size_t index) const noexcept {
  // Reject arbitrary indices before adding two offsets below capacity.
  if (index >= count_) {
    return std::nullopt;
  }
  const auto slot = (oldest_ + index) % capacity;
  return *std::next(events_.cbegin(), static_cast<std::ptrdiff_t>(slot));
}

/**
 * @brief Append in constant space and retain the newest records.
 * @param event Command or completion from the season being resolved.
 */
void SeasonHistory::append(const SeasonEvent &event) noexcept {
  // At capacity the write wraps to the oldest slot, replacing just that event.
  const auto slot = (oldest_ + count_) % capacity;
  *std::next(events_.begin(), static_cast<std::ptrdiff_t>(slot)) = event;
  // Filling the last free slot loses nothing. Only an overwrite discards data.
  if (count_ == capacity) {
    oldest_ = (oldest_ + 1U) % capacity;
    truncated_ = true;
  } else {
    ++count_;
  }
}

/**
 * @brief Stage dated edits and settlement changes before publishing a new date.
 * @param state Current world, queue and history, unchanged on failure.
 * @param settlement_count Number of slots sharing the opening world.
 * @param rule Pure settlement callback, required for nonempty batches.
 * @return Advanced or the first validation or evaluation error.
 */
StepStatus advance_season(SeasonState &state,
                          const std::size_t settlement_count,
                          const SettlementRule rule) noexcept {
  // Only a valid date with no representable successor means year overflow.
  if (!is_valid_date(state.world.date)) {
    return StepStatus::InvalidDate;
  }
  const auto successor = next_season(state.world.date);
  if (!successor) {
    return StepStatus::YearOverflow;
  }
  // Validate the entire batch before invoking any settlement rule.
  if (settlement_count > max_settlements ||
      (settlement_count != 0U && rule == nullptr)) {
    return StepStatus::InvalidBatch;
  }

  const auto due = due_command_count(state);
  if (!due) {
    return StepStatus::StaleCommand;
  }

  // Record every edit, including no-ops, before replacing the prior value.
  auto candidate = state;
  for (std::size_t i = 0U; i < *due; ++i) {
    const auto edit = candidate.pending.pop_front();
    if (!edit) {
      return StepStatus::StaleCommand;
    }
    candidate.history.append({candidate.world.date, EventKind::PopulationSet,
                              candidate.world.population, edit->population, i});
    candidate.world.population = edit->population;
  }

  // A 32-bit population and four signed 32-bit changes fit in a signed 64-bit
  // total. Keep intermediate values separate from the shared opening world.
  const World &opening = candidate.world;
  std::int64_t total{opening.population};
  for (std::size_t slot = 0U; slot < settlement_count; ++slot) {
    const auto change = rule(opening, slot);
    if (!change) {
      return StepStatus::SettlementFailed;
    }
    total += static_cast<std::int64_t>(*change);
  }

  // Offsetting changes can bring an intermediate deficit or excess into range.
  if (total < 0 || total > std::numeric_limits<std::uint32_t>::max()) {
    return StepStatus::PopulationOutOfRange;
  }
  // Complete the opening season before moving the world to its successor.
  const auto population = static_cast<std::uint32_t>(total);
  candidate.history.append({opening.date, EventKind::SeasonCompleted,
                            opening.population, population, std::nullopt});
  candidate.world.population = population;
  candidate.world.date = *successor;
  state = candidate;
  return StepStatus::Advanced;
}

} // namespace game_core
