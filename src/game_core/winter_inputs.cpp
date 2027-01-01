#include "winter_inputs.hpp"

#include "alder_valley.hpp"

#include <limits>

namespace game_core {
namespace {

/**
 * @brief Validate one draft entry before narrowing it to a sack count.
 * @param amount Optional signed quantity supplied for this run.
 * @return The exact count or no value if absent, negative or too large.
 */
[[nodiscard]] std::optional<std::uint32_t>
checked_sacks(const std::optional<std::int64_t> &amount) noexcept {
  // Test presence separately from the count so a zero reserve is valid.
  if (!amount || *amount < 0 ||
      *amount > std::numeric_limits<std::uint32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(*amount);
}

} // namespace

/**
 * @brief Start an editable copy of the README's usual harvest.
 * @return All five quantities for run A, in whole sacks.
 */
WinterInputDraft usual_winter_inputs() noexcept {
  // Run A sets Reedbank's crop 40 sacks above local need and protects 10.
  constexpr std::int64_t harvest{120};
  constexpr std::int64_t local_need{80};
  constexpr std::int64_t reserve_target{10};
  // Ironfell requests 30 sacks and Crosswater can carry that full order.
  constexpr std::int64_t import_demand{30};
  constexpr std::int64_t ferry_capacity{30};
  return WinterInputDraft{harvest, local_need, reserve_target, import_demand,
                          ferry_capacity};
}

/**
 * @brief Validate the requests and build the valley without advancing time.
 * @param seed Seed passed unchanged to the valley factory.
 * @param draft Editable starting conditions in whole sacks.
 * @return The complete run or no value if validation or valley setup fails.
 */
std::optional<WinterScenario>
make_alder_winter(const std::uint32_t seed,
                  const WinterInputDraft &draft) noexcept {
  const auto harvest = checked_sacks(draft.harvest);
  const auto need = checked_sacks(draft.local_need);
  const auto reserve = checked_sacks(draft.reserve_target);
  const auto demand = checked_sacks(draft.import_demand);
  const auto capacity = checked_sacks(draft.ferry_capacity);

  // Validate requests independently. A poor crop can leave needs unmet.
  if (!harvest || !need || !reserve || !demand || !capacity) {
    return std::nullopt;
  }
  // Only a complete valley can supply the towns and their shared route.
  const auto valley = make_alder_valley(seed);
  if (!valley) {
    return std::nullopt;
  }
  return WinterScenario{*valley,
                        {*harvest, *need, *reserve, *demand, *capacity}};
}

} // namespace game_core
