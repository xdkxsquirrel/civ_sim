#include "grain_shipment.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

using game_core::allocate_local_grain;
using game_core::LocalAllocation;
using game_core::WinterInputs;

constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();

/** @brief A fixed harvest scenario and the expected four sack counts. */
struct Example {
  WinterInputs inputs{};
  LocalAllocation expected{};
};

/**
 * @brief Compare all original requests, including the two trade quantities.
 * @param actual Quantities after an allocation.
 * @param before Original winter inputs.
 * @return True only if every quantity is unchanged.
 */
[[nodiscard]] bool unchanged(const WinterInputs &actual,
                             const WinterInputs &before) noexcept {
  return actual.harvest == before.harvest &&
         actual.local_need == before.local_need &&
         actual.reserve_target == before.reserve_target &&
         actual.import_demand == before.import_demand &&
         actual.ferry_capacity == before.ferry_capacity;
}

/**
 * @brief Verify exact results and both balances on the first run and replay.
 * @param inputs Independent copy of the validated starting quantities.
 * @param expected Known allocation in whole sacks.
 * @return False with the failing inputs and result if any check fails.
 */
[[nodiscard]] bool check_allocation(WinterInputs inputs,
                                    const LocalAllocation &expected) {
  const auto before = inputs;
  // Repeat on the same inputs to expose state carried over from the first run.
  for (unsigned int run = 0U; run < 2U; ++run) {
    const auto result = allocate_local_grain(inputs);
    // Widen before summing so an erroneous extra sack cannot wrap unnoticed.
    const auto used = std::uint64_t{result.local_use};
    const auto accounted = used + result.reserve_kept + result.surplus;
    const auto need = used + result.local_shortfall;
    if (!unchanged(inputs, before) || accounted != before.harvest ||
        need != before.local_need || result.local_use != expected.local_use ||
        result.local_shortfall != expected.local_shortfall ||
        result.reserve_kept != expected.reserve_kept ||
        result.surplus != expected.surplus) {
      std::cerr << "Allocation failed for harvest " << before.harvest
                << ", need " << before.local_need << ", reserve target "
                << before.reserve_target << ", demand " << before.import_demand
                << ", capacity " << before.ferry_capacity << "\nGot use "
                << result.local_use << ", shortfall " << result.local_shortfall
                << ", reserve " << result.reserve_kept << ", surplus "
                << result.surplus << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Pin local priority across shortages, reserve release and count limits.
 * @return False for a wrong allocation or any influence from trade.
 */
[[nodiscard]] bool check_examples() {
  // The README's 80 sacks of need and 10 requested for winter put the
  // last local ration at 80 and the first unreserved sack at 91.
  constexpr std::array examples{
      Example{{0U, 80U, 10U, 30U, 30U}, {0U, 80U, 0U, 0U}},
      Example{{79U, 80U, 10U, 30U, 30U}, {79U, 1U, 0U, 0U}},
      Example{{80U, 80U, 10U, 30U, 30U}, {80U, 0U, 0U, 0U}},
      Example{{89U, 80U, 10U, 30U, 30U}, {80U, 0U, 9U, 0U}},
      Example{{90U, 80U, 10U, 30U, 30U}, {80U, 0U, 10U, 0U}},
      Example{{91U, 80U, 10U, 30U, 30U}, {80U, 0U, 10U, 1U}},
      // Runs A, B and C differ only in harvest and the reserve request.
      Example{{120U, 80U, 10U, 30U, 30U}, {80U, 0U, 10U, 30U}},
      Example{{100U, 80U, 10U, 30U, 30U}, {80U, 0U, 10U, 10U}},
      Example{{100U, 80U, 0U, 30U, 30U}, {80U, 0U, 0U, 20U}},
      // With no local need, only the reserve can reduce the surplus.
      Example{{100U, 0U, 10U, 30U, 30U}, {0U, 0U, 10U, 90U}},
      Example{{0U, 0U, 0U, 0U, 0U}, {0U, 0U, 0U, 0U}},
      // These requests would overflow a 32-bit sum. Leave zero or one sack.
      Example{{maximum, maximum, maximum}, {maximum, 0U, 0U, 0U}},
      Example{{maximum, maximum - 1U, maximum}, {maximum - 1U, 0U, 1U, 0U}},
      // Each remaining output can independently span the entire count range.
      Example{{0U, maximum, 0U}, {0U, maximum, 0U, 0U}},
      Example{{maximum, 0U, maximum}, {0U, 0U, maximum, 0U}},
      Example{{maximum, 0U, 0U}, {0U, 0U, 0U, maximum}}};

  // Check the example, then vary each trade quantity across both extremes.
  constexpr std::array<std::uint32_t, 2U> limits{0U, maximum};
  for (const auto &example : examples) {
    if (!check_allocation(example.inputs, example.expected)) {
      return false;
    }
    for (const auto limit : limits) {
      auto demand = example.inputs;
      demand.import_demand = limit;
      auto ferry = example.inputs;
      ferry.ferry_capacity = limit;
      if (!check_allocation(demand, example.expected) ||
          !check_allocation(ferry, example.expected)) {
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Check that only an explicit zero releases the requested reserve.
 * @return False if incomplete setup succeeds or release loses the surplus.
 */
[[nodiscard]] bool check_reserve_request() {
  auto draft = game_core::usual_winter_inputs();
  draft.reserve_target.reset();
  // A missing target must stop setup before any grain can be allocated.
  if (game_core::make_alder_winter(0U, draft)) {
    std::cerr << "Winter setup accepted a missing reserve target\n";
    return false;
  }
  draft.reserve_target = 0;
  const auto winter = game_core::make_alder_winter(0U, draft);
  if (!winter) {
    std::cerr << "Winter setup rejected an explicit zero reserve\n";
    return false;
  }
  // Releasing the reserve leaves all 40 sacks above run A's need available.
  return check_allocation(winter->inputs, {80U, 0U, 0U, 40U});
}

} // namespace

/**
 * @brief Run the headless allocation checks even with assertions disabled.
 * @return EXIT_SUCCESS if every case passes, otherwise EXIT_FAILURE.
 */
int main() {
  static_assert(noexcept(allocate_local_grain(WinterInputs{})));
  return check_examples() && check_reserve_request() ? EXIT_SUCCESS
                                                     : EXIT_FAILURE;
}
