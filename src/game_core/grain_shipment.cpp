#include "grain_shipment.hpp"

#include <algorithm>

namespace game_core {

/**
 * @brief Divide Reedbank's harvest in order of local priority.
 * @param inputs Validated starting quantities in whole sacks.
 * @return The allocation, with any shortage recorded as unmet local need.
 */
LocalAllocation allocate_local_grain(const WinterInputs &inputs) noexcept {
  // Bound each withdrawal by available grain. Adding the two requests
  // together could overflow even when both are individually valid.
  const auto used = std::min(inputs.harvest, inputs.local_need);
  const auto remaining = inputs.harvest - used;
  const auto kept = std::min(remaining, inputs.reserve_target);
  return LocalAllocation{used, inputs.local_need - used, kept,
                         remaining - kept};
}

/**
 * @brief Limit exports to available grain, outstanding demand and ferry space.
 * @param inputs Validated starting quantities in whole sacks.
 * @return The unchanged local allocation and the cargo the route can carry.
 */
ExportPlan plan_grain_export(const WinterInputs &inputs) noexcept {
  const auto local = allocate_local_grain(inputs);
  // Both ferry legs carry the same sacks, so the route has one capacity.
  const auto shipment =
      std::min({local.surplus, inputs.import_demand, inputs.ferry_capacity});
  return ExportPlan{local, shipment};
}

/**
 * @brief Debit Reedbank and credit Ironfell for the same ferry cargo.
 * @param inputs Validated starting quantities in whole sacks.
 * @return The opening allocation, closing stock, delivery and unmet order.
 */
DeliveryLedger settle_grain_shipment(const WinterInputs &inputs) noexcept {
  const auto plan = plan_grain_export(inputs);
  // Local use cannot exceed the harvest. The remaining stock includes the
  // reserve, and the plan limits cargo to the unreserved surplus and demand.
  const auto after_local_use = inputs.harvest - plan.local.local_use;
  const auto stock = after_local_use - plan.shipment;
  const auto shortfall = inputs.import_demand - plan.shipment;
  return DeliveryLedger{plan.local, stock, plan.shipment, shortfall};
}

} // namespace game_core
