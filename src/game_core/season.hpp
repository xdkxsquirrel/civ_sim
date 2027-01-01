#ifndef CIV_SIM_GAME_CORE_SEASON_HPP
#define CIV_SIM_GAME_CORE_SEASON_HPP

#include "commands.hpp"
#include "world.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace game_core {

// Allow one settlement at each of the four planned Alder Valley locations.
inline constexpr std::size_t max_settlements{4U};

/** @brief Caller-owned simulation state published together after a season. */
struct SeasonState {
  World world{};
  CommandQueue pending{};
};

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

/**
 * @brief Resolve one season synchronously, without consuming random draws.
 * @param state World and pending edits to replace only after success.
 * @param settlement_count Number of participating slots, up to max_settlements.
 * @param rule Pure, non-owning callback. May be null for an empty batch.
 * @return Advanced on success. Any failure leaves the input state unchanged.
 */
[[nodiscard]] StepStatus advance_season(SeasonState &state,
                                        std::size_t settlement_count,
                                        SettlementRule rule) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_SEASON_HPP
