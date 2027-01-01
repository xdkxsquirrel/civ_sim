#ifndef CIV_SIM_GAME_CORE_COMMANDS_HPP
#define CIV_SIM_GAME_CORE_COMMANDS_HPP

#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game_core {

/** @brief A scenario edit that sets the population on a given date. */
struct DatedCommand {
  WorldDate effective;
  std::uint32_t population;

  /**
   * @brief Require both inputs so an omitted amount cannot become zero.
   * @param date Effective date, validated against the world at submission.
   * @param amount New population, including an explicit zero.
   */
  constexpr DatedCommand(WorldDate date, std::uint32_t amount) noexcept
      : effective{date}, population{amount} {}
};

/** @brief Outcome of submitting one edit to a command queue. */
enum class QueueStatus : std::uint8_t { Accepted, InvalidDate, PastDate, Full };

/** @brief Independently copyable edits ordered by date and then submission. */
class CommandQueue {
public:
  // Budget one edit per season for four years, with no limit on how far ahead.
  static constexpr std::size_t capacity{16U};

  /**
   * @brief Insert a current or future edit after all edits on the same date.
   * @param now Current world date.
   * @param command Population edit to store by value.
   * @return InvalidDate, PastDate or Full in that priority order on rejection.
   *         Only Accepted changes the queue.
   */
  [[nodiscard]] QueueStatus enqueue(WorldDate now,
                                    DatedCommand command) noexcept;

  /**
   * @brief Inspect queue occupancy.
   * @return The number of pending edits, from zero through capacity.
   */
  [[nodiscard]] std::size_t size() const noexcept { return count_; }

  /**
   * @brief Inspect a queued edit without removing it.
   * @param index Zero-based position in execution order.
   * @return A copy of the edit, or no value outside the occupied range.
   */
  [[nodiscard]] std::optional<DatedCommand>
  at(std::size_t index) const noexcept;

  /**
   * @brief Remove the earliest pending edit.
   * @return The removed edit, or no value if the queue was empty.
   */
  [[nodiscard]] std::optional<DatedCommand> pop_front() noexcept;

private:
  // Only the first count_ slots are occupied. Empty slots need no dummy edits.
  std::array<std::optional<DatedCommand>, capacity> slots_{};
  std::size_t count_{0U};
};

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_COMMANDS_HPP
