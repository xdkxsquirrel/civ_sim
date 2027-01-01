#include "season.hpp"

#include <limits>

namespace game_core {
namespace {

/**
 * @brief Apply today's population edits in submission order on a private copy.
 * @param candidate State being prepared for settlement evaluation.
 * @return False if a pending command is stale or cannot be consumed.
 */
[[nodiscard]] bool apply_due_commands(SeasonState &candidate) noexcept {
  // Save the original count because each applied edit shrinks the queue.
  const auto count = candidate.pending.size();
  for (std::size_t i = 0U; i < count; ++i) {
    const auto front = candidate.pending.at(0U);
    if (!front) {
      return false;
    }

    // The queue is chronological, so the first future edit ends today's work.
    switch (compare_dates(front->effective, candidate.world.date)) {
    case DateOrder::Invalid:
    case DateOrder::Before:
      return false;
    case DateOrder::After:
      return true;
    case DateOrder::Same:
      break;
    }

    // Assign each edit in turn so the final edit on this date wins.
    const auto edit = candidate.pending.pop_front();
    if (!edit) {
      return false;
    }
    candidate.world.population = edit->population;
  }
  return true;
}

} // namespace

/**
 * @brief Stage dated edits and settlement changes before publishing a new date.
 * @param state Current world and queue, unchanged on failure.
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

  // Discard this copy on failure so a retry sees the original commands.
  auto candidate = state;
  if (!apply_due_commands(candidate)) {
    return StepStatus::StaleCommand;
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
  candidate.world.population = static_cast<std::uint32_t>(total);
  candidate.world.date = *successor;
  state = candidate;
  return StepStatus::Advanced;
}

} // namespace game_core
