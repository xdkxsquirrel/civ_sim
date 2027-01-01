#include "commands.hpp"

#include <algorithm>
#include <iterator>

namespace game_core {

/**
 * @brief Check both dates and capacity before moving any pending edits.
 * @param now Date at submission.
 * @param command Edit to place in chronological order.
 * @return Accepted on insertion or the first rejection reason.
 */
QueueStatus CommandQueue::enqueue(const WorldDate now,
                                  const DatedCommand command) noexcept {
  // A full queue must still distinguish malformed and past dates.
  switch (compare_dates(command.effective, now)) {
  case DateOrder::Invalid:
    return QueueStatus::InvalidDate;
  case DateOrder::Before:
    return QueueStatus::PastDate;
  case DateOrder::Same:
  case DateOrder::After:
    break;
  }
  // Reserve the destination slot before shifting the occupied suffix.
  if (count_ >= capacity) {
    return QueueStatus::Full;
  }

  // Insert before the first later date to preserve submission order on ties.
  const auto vacant =
      std::next(slots_.begin(), static_cast<std::ptrdiff_t>(count_));
  const auto later = [date = command.effective](const auto &slot) noexcept {
    return slot && compare_dates(slot->effective, date) == DateOrder::After;
  };
  const auto position = std::find_if(slots_.begin(), vacant, later);
  // Shift backward so an overlapping destination never destroys a pending edit.
  std::copy_backward(position, vacant, std::next(vacant));
  *position = command;
  ++count_;
  return QueueStatus::Accepted;
}

/**
 * @brief Read an edit by position without exposing the internal storage.
 * @param index Requested position, starting at zero.
 * @return A copy of that edit or no value for an invalid position.
 */
std::optional<DatedCommand>
CommandQueue::at(const std::size_t index) const noexcept {
  // Reject arbitrary caller indices before converting to an iterator offset.
  if (index >= count_) {
    return std::nullopt;
  }
  return *std::next(slots_.cbegin(), static_cast<std::ptrdiff_t>(index));
}

/**
 * @brief Remove one edit and keep the remaining entries contiguous.
 * @return The oldest edit on the earliest date, or no value when empty.
 */
std::optional<DatedCommand> CommandQueue::pop_front() noexcept {
  // An empty pop cannot release a slot or decrement the count.
  if (count_ == 0U) {
    return std::nullopt;
  }
  const auto first = slots_.front();
  const auto end =
      std::next(slots_.begin(), static_cast<std::ptrdiff_t>(count_));
  // Copy toward the front so each source is read before it is overwritten.
  const auto vacant = std::copy(std::next(slots_.begin()), end, slots_.begin());
  vacant->reset();
  --count_;
  return first;
}

} // namespace game_core
