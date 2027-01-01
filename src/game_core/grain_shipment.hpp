#ifndef CIV_SIM_GAME_CORE_GRAIN_SHIPMENT_HPP
#define CIV_SIM_GAME_CORE_GRAIN_SHIPMENT_HPP

#include "winter_inputs.hpp"

#include <cstdint>

namespace game_core {

/** @brief Reedbank's local allocation in whole sacks before any shipment. */
struct LocalAllocation {
  std::uint32_t local_use{0U};       ///< Grain eaten by residents.
  std::uint32_t local_shortfall{0U}; ///< Local need left unmet.
  std::uint32_t reserve_kept{0U};    ///< Grain set aside for winter.
  std::uint32_t surplus{0U};         ///< Grain available for trade.
};

/** @brief Reedbank's allocation and the proposed cargo before any transfer. */
struct ExportPlan {
  LocalAllocation local{};    ///< Includes the full pre-shipment surplus.
  std::uint32_t shipment{0U}; ///< Whole sacks bound for Ironfell.
};

/**
 * @brief Feed Reedbank first, then protect as much of its reserve as possible.
 * @param inputs Validated winter quantities, including any explicit zeros.
 * @return Local use, unmet need, reserve and surplus for any harvest size.
 */
[[nodiscard]] LocalAllocation
allocate_local_grain(const WinterInputs &inputs) noexcept;

/**
 * @brief Plan one grain shipment through Crosswater without moving stock.
 * @param inputs Validated winter quantities with Ironfell's order outstanding.
 * @return The local allocation and maximum feasible shipment, possibly zero.
 */
[[nodiscard]] ExportPlan plan_grain_export(const WinterInputs &inputs) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_GRAIN_SHIPMENT_HPP
