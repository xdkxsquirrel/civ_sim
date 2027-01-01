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

} // namespace game_core
