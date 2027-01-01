#ifndef CIV_SIM_GAME_CORE_SEASON_HPP
#define CIV_SIM_GAME_CORE_SEASON_HPP

#include "commands.hpp"
#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game_core {

// Allow one settlement at each of the four planned Alder Valley locations.
inline constexpr std::size_t max_settlements{4U};

/** @brief Result of one attempted seasonal transition. */
enum class StepStatus : std::uint8_t {
  Advanced,
  InvalidDate,
  YearOverflow,
  StaleCommand,
  InvalidBatch,
  SettlementFailed,
  PopulationOutOfRange
};

/**
 * @brief Pure population rule evaluated once per participating settlement.
 * @param opening Read-only world after applying the current season's edits.
 * @param slot Zero-based settlement index within the batch.
 * @return A signed population change, or no value if evaluation fails.
 */
using SettlementRule = std::optional<std::int32_t> (*)(
    const World &opening, std::size_t slot) noexcept;

/** @brief An applied command or the result of resolving all settlements. */
enum class EventKind : std::uint8_t { PopulationSet, SeasonCompleted };

/** @brief Population change dated to the opening of the resolved season. */
struct SeasonEvent {
  WorldDate date{};
  EventKind kind{EventKind::SeasonCompleted};
  std::uint32_t before{0U};
  std::uint32_t after{0U};
  // Only edits have an index, starting at zero for each opening date.
  std::optional<std::size_t> command_index{};
};

struct SeasonState;

/** @brief Recent committed events in chronological order, owned by value. */
class SeasonHistory {
public:
  // Keep two full queues of edits and one completion per season.
  static constexpr std::size_t capacity{2U * (CommandQueue::capacity + 1U)};

  /**
   * @brief Inspect the retained event count.
   * @return Number of readable events, up to capacity.
   */
  [[nodiscard]] std::size_t size() const noexcept { return count_; }

  /**
   * @brief Check whether any earlier records were lost.
   * @return True after the first eviction, including subsequent ring wraps.
   */
  [[nodiscard]] bool truncated() const noexcept { return truncated_; }

  /**
   * @brief Read a retained event without exposing the ring storage.
   * @param index Zero-based position from the oldest retained event.
   * @return A copy of the event or no value outside the retained range.
   */
  [[nodiscard]] std::optional<SeasonEvent> at(std::size_t index) const noexcept;

private:
  // Only the season transaction may record an edit or a completion.
  friend StepStatus advance_season(SeasonState &state,
                                   std::size_t settlement_count,
                                   SettlementRule rule) noexcept;

  /**
   * @brief Store one event, evicting only the oldest if the ring is full.
   * @param event Self-contained record from the candidate season.
   */
  void append(const SeasonEvent &event) noexcept;

  std::array<SeasonEvent, capacity> events_{};
  std::size_t oldest_{0U};
  std::size_t count_{0U};
  bool truncated_{false};
};

/** @brief Caller-owned simulation state published together after a season. */
struct SeasonState {
  World world{};
  CommandQueue pending{};
  SeasonHistory history{};
};

/**
 * @brief Resolve one season synchronously, without consuming random draws.
 * @param state World, pending edits and history to replace only on success.
 * @param settlement_count Number of participating slots, up to max_settlements.
 * @param rule Pure, non-owning callback. May be null for an empty batch.
 * @return Advanced on success. Any failure leaves the input state unchanged.
 */
[[nodiscard]] StepStatus advance_season(SeasonState &state,
                                        std::size_t settlement_count,
                                        SettlementRule rule) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_SEASON_HPP
