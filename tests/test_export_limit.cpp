#include "grain_shipment.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>

namespace {

using game_core::ExportPlan;
using game_core::LocalAllocation;
using game_core::plan_grain_export;
using game_core::WinterInputs;

constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();

/** @brief A winter and its expected cargo across the entire ferry route. */
struct Example {
  WinterInputs inputs{};
  std::uint32_t shipment{0U};
};

/**
 * @brief Verify that planning preserves all five requests.
 * @param inputs Quantities after planning.
 * @param original Quantities supplied for the winter.
 * @return True only if the requests and available quantities are unchanged.
 */
[[nodiscard]] bool unchanged(const WinterInputs &inputs,
                             const WinterInputs &original) noexcept {
  return inputs.harvest == original.harvest &&
         inputs.local_need == original.local_need &&
         inputs.reserve_target == original.reserve_target &&
         inputs.import_demand == original.import_demand &&
         inputs.ferry_capacity == original.ferry_capacity;
}

/**
 * @brief Check a known shipment and the full local allocation on replay.
 * @param example Starting quantities and expected whole sacks for Ironfell.
 * @return False with a diagnostic if a limit, allocation or request changes.
 */
[[nodiscard]] bool check_plan(const Example &example) {
  auto inputs = example.inputs;
  const auto local = game_core::allocate_local_grain(example.inputs);
  // Reuse the same inputs twice to expose any premature debit or reservation.
  for (unsigned int run = 0U; run < 2U; ++run) {
    const auto plan = plan_grain_export(inputs);
    // The allocation must still describe Reedbank before cargo is loaded.
    if (!unchanged(inputs, example.inputs) ||
        plan.local.local_use != local.local_use ||
        plan.local.local_shortfall != local.local_shortfall ||
        plan.local.reserve_kept != local.reserve_kept ||
        plan.local.surplus != local.surplus) {
      std::cerr << "Planning changed inputs or local allocation for harvest "
                << example.inputs.harvest << '\n';
      return false;
    }
    // Check each independent limit as well as the exact expected cargo.
    if (plan.shipment > local.surplus || plan.shipment > inputs.import_demand ||
        plan.shipment > inputs.ferry_capacity ||
        plan.shipment != example.shipment) {
      std::cerr << "Surplus " << local.surplus << ", demand "
                << inputs.import_demand << ", capacity "
                << inputs.ferry_capacity << " expected " << example.shipment
                << " sacks, got " << plan.shipment << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Distinguish a closed ferry from an invalid capacity at setup.
 * @return False if an invalid draft succeeds or zero fails to block exports.
 */
[[nodiscard]] bool check_capacity() {
  auto draft = game_core::usual_winter_inputs();
  // Widen before stepping past the largest valid count to avoid wrapping.
  constexpr auto overflow = std::int64_t{maximum} + 1;
  draft.ferry_capacity.reset();
  if (game_core::make_alder_winter(0U, draft)) {
    std::cerr << "Winter setup accepted an absent ferry capacity\n";
    return false;
  }
  // The draft validator must reject both sides of the unsigned range.
  for (const auto invalid : std::array<std::int64_t, 2U>{-1, overflow}) {
    draft.ferry_capacity = invalid;
    if (game_core::make_alder_winter(0U, draft)) {
      std::cerr << "Winter setup accepted ferry capacity " << invalid << '\n';
      return false;
    }
  }
  draft.ferry_capacity = 0;
  const auto winter = game_core::make_alder_winter(0U, draft);
  if (!winter) {
    std::cerr << "Winter setup rejected an explicit zero ferry capacity\n";
    return false;
  }
  return check_plan({winter->inputs, 0U});
}

} // namespace

/**
 * @brief Verify exact limits against the real core even under NDEBUG.
 * @return EXIT_SUCCESS if all examples pass, otherwise EXIT_FAILURE.
 */
int main() {
  static_assert(noexcept(plan_grain_export(WinterInputs{})));
  static_assert(std::is_same_v<decltype(ExportPlan::local), LocalAllocation>);
  // A one-sack difference must remain observable across the full count range.
  constexpr auto below = maximum - 1U;
  constexpr std::array examples{
      // The usual need and reserve take 90 sacks. Each limit wins in turn.
      Example{{100U, 80U, 10U, 30U, 30U}, 10U},
      Example{{120U, 80U, 10U, 30U, 7U}, 7U},
      Example{{120U, 80U, 10U, 11U, 30U}, 11U},
      // A different town need and reserve leave 23 sacks. No limits tie.
      Example{{49U, 17U, 9U, 29U, 27U}, 23U},
      Example{{49U, 17U, 9U, 29U, 22U}, 22U},
      Example{{49U, 17U, 9U, 21U, 27U}, 21U},
      // Shortfalls and a partially filled reserve leave nothing for export.
      Example{{79U, 80U, 10U, 30U, 30U}, 0U},
      Example{{89U, 80U, 10U, 30U, 30U}, 0U},
      Example{{90U, 80U, 10U, 30U, 30U}, 0U},
      Example{{91U, 80U, 10U, 30U, 30U}, 1U},
      // A zero order or a closed ferry leaves all 30 surplus sacks in place.
      Example{{120U, 80U, 10U, 0U, 30U}, 0U},
      Example{{120U, 80U, 10U, 30U, 0U}, 0U},
      // With 31 available and requested, vary the shared capacity around 30.
      Example{{121U, 80U, 10U, 31U, 29U}, 29U},
      Example{{121U, 80U, 10U, 31U, 30U}, 30U},
      Example{{121U, 80U, 10U, 31U, 31U}, 31U},
      // Cover each pair of tied limits with the third one sack higher.
      Example{{120U, 80U, 10U, 30U, 31U}, 30U},
      Example{{120U, 80U, 10U, 31U, 30U}, 30U},
      Example{{121U, 80U, 10U, 30U, 30U}, 30U},
      // With no local claims the whole harvest is available, even at maximum.
      Example{{maximum, 0U, 0U, maximum, maximum}, maximum},
      Example{{below, 0U, 0U, maximum, maximum}, below},
      Example{{maximum, 0U, 0U, below, maximum}, below},
      Example{{maximum, 0U, 0U, maximum, below}, below}};

  // Fail immediately so CTest reports the first discrepant plan.
  for (const auto &example : examples) {
    if (!check_plan(example)) {
      return EXIT_FAILURE;
    }
  }
  return check_capacity() ? EXIT_SUCCESS : EXIT_FAILURE;
}
