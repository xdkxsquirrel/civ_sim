#include "grain_shipment.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>

namespace {

using game_core::DeliveryLedger;
using game_core::settle_grain_shipment;
using game_core::WinterInputDraft;
using game_core::WinterInputs;

/** @brief Opening quantities and independently expected balances in sacks. */
struct Example {
  WinterInputs inputs{};
  DeliveryLedger expected{};
};

/**
 * @brief Check that settling one shipment preserves every opening quantity.
 * @param inputs Quantities after the call.
 * @param before Original winter requests and supply.
 * @return True only if all five quantities match.
 */
[[nodiscard]] bool unchanged(const WinterInputs &inputs,
                             const WinterInputs &before) noexcept {
  return inputs.harvest == before.harvest &&
         inputs.local_need == before.local_need &&
         inputs.reserve_target == before.reserve_target &&
         inputs.import_demand == before.import_demand &&
         inputs.ferry_capacity == before.ferry_capacity;
}

/**
 * @brief Check grain conservation and a single matching debit and credit.
 * @param inputs Opening quantities before consumption or shipping.
 * @param ledger Completed transfer under test.
 * @return False for missing or duplicated sacks or an exported reserve.
 */
[[nodiscard]] bool balanced(const WinterInputs &inputs,
                            const DeliveryLedger &ledger) noexcept {
  // Widen before arithmetic so an extra sack cannot wrap to zero.
  const std::uint64_t harvest{inputs.harvest};
  const std::uint64_t used{ledger.local.local_use};
  const std::uint64_t stock{ledger.reedbank_stock};
  const std::uint64_t received{ledger.delivered};
  // Guard the debit calculation even when the ledger itself is faulty.
  if (used + stock > harvest || stock < ledger.local.reserve_kept) {
    return false;
  }
  const auto debit = harvest - used - stock;
  return debit == received && used + stock + received == harvest &&
         received + ledger.ironfell_shortfall == inputs.import_demand &&
         stock - ledger.local.reserve_kept + received == ledger.local.surplus;
}

/**
 * @brief Verify every field, including the surplus before cargo was loaded.
 * @param example Known winter and expected ledger.
 * @param actual Observed ledger for that winter.
 * @return False with a diagnostic for a wrong field or broken balance.
 */
[[nodiscard]] bool matches(const Example &example,
                           const DeliveryLedger &actual) {
  const auto &expected = example.expected;
  if (actual.local.local_use != expected.local.local_use ||
      actual.local.local_shortfall != expected.local.local_shortfall ||
      actual.local.reserve_kept != expected.local.reserve_kept ||
      actual.local.surplus != expected.local.surplus ||
      actual.reedbank_stock != expected.reedbank_stock ||
      actual.delivered != expected.delivered ||
      actual.ironfell_shortfall != expected.ironfell_shortfall ||
      !balanced(example.inputs, actual)) {
    std::cerr << "Ledger mismatch for harvest " << example.inputs.harvest
              << ", demand " << example.inputs.import_demand << ", capacity "
              << example.inputs.ferry_capacity << "\nLocal use "
              << actual.local.local_use << ", unmet need "
              << actual.local.local_shortfall << ", reserve "
              << actual.local.reserve_kept << ", opening surplus "
              << actual.local.surplus << "\nClosing stock "
              << actual.reedbank_stock << ", delivered " << actual.delivered
              << ", import shortfall " << actual.ironfell_shortfall << '\n';
    return false;
  }
  return true;
}

/**
 * @brief Interleave another shipment between an original run and its replay.
 * @param example The winter to settle twice.
 * @return False if any input, retained ledger or replay diverges.
 */
[[nodiscard]] bool check_replay(const Example &example) {
  // In README run B, 80 of 100 sacks feed residents and 10 stay in reserve.
  // The remaining 10 cover only a third of Ironfell's order.
  constexpr Example winter_b{{100U, 80U, 10U, 30U, 30U},
                             {{80U, 0U, 10U, 10U}, 10U, 10U, 20U}};
  auto inputs = example.inputs;
  auto other_inputs = winter_b.inputs;
  const auto first = settle_grain_shipment(inputs);
  if (!unchanged(inputs, example.inputs)) {
    std::cerr << "First settlement changed the opening quantities\n";
    return false;
  }
  const auto other = settle_grain_shipment(other_inputs);
  const auto replay = settle_grain_shipment(inputs);
  // Recheck both input sets and retained results after the intervening calls.
  if (!unchanged(inputs, example.inputs) ||
      !unchanged(other_inputs, winter_b.inputs)) {
    std::cerr << "Interleaved settlement changed the opening quantities\n";
    return false;
  }
  return matches(example, first) && matches(winter_b, other) &&
         matches(example, replay);
}

/**
 * @brief Ensure an incomplete draft cannot reach the delivery calculation.
 * @return False if setup silently fills any missing quantity.
 */
[[nodiscard]] bool check_missing_inputs() {
  constexpr std::array fields{
      &WinterInputDraft::harvest, &WinterInputDraft::local_need,
      &WinterInputDraft::reserve_target, &WinterInputDraft::import_demand,
      &WinterInputDraft::ferry_capacity};
  // Omit just one entry at a time so the other four cannot cause rejection.
  for (const auto field : fields) {
    auto draft = game_core::usual_winter_inputs();
    (draft.*field).reset();
    if (game_core::make_alder_winter(0U, draft)) {
      std::cerr << "Winter setup accepted incomplete delivery inputs\n";
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Run the headless ledger checks even with assertions disabled.
 * @return EXIT_SUCCESS if all checks pass, otherwise EXIT_FAILURE.
 */
int main() {
  static_assert(noexcept(settle_grain_shipment(WinterInputs{})));
  static_assert(std::is_same_v<decltype(DeliveryLedger::local),
                               game_core::LocalAllocation>);
  constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
  constexpr std::array examples{
      // Of 30 surplus sacks, the ferry takes 7 or the buyer takes 11.
      // The 10 protected sacks stay in stock alongside the unsent surplus.
      Example{{120U, 80U, 10U, 30U, 7U}, {{80U, 0U, 10U, 30U}, 33U, 7U, 23U}},
      Example{{120U, 80U, 10U, 11U, 30U}, {{80U, 0U, 10U, 30U}, 29U, 11U, 0U}},
      // One sack below local need, then one below the full reserve.
      Example{{79U, 80U, 10U, 30U, 30U}, {{79U, 1U, 0U, 0U}, 0U, 0U, 30U}},
      Example{{89U, 80U, 10U, 30U, 30U}, {{80U, 0U, 9U, 0U}, 9U, 0U, 30U}},
      // No order and no ferry both keep 40 at home but leave different gaps.
      Example{{120U, 80U, 10U, 0U, 30U}, {{80U, 0U, 10U, 30U}, 40U, 0U, 0U}},
      Example{{120U, 80U, 10U, 30U, 0U}, {{80U, 0U, 10U, 30U}, 40U, 0U, 30U}},
      Example{{0U, 0U, 0U, 0U, 0U}, {{0U, 0U, 0U, 0U}, 0U, 0U, 0U}},
      // The entire unsigned range can move or remain protected.
      Example{{maximum, 0U, 0U, maximum, maximum},
              {{0U, 0U, 0U, maximum}, 0U, maximum, 0U}},
      Example{{maximum, 0U, maximum, maximum, maximum},
              {{0U, 0U, maximum, 0U}, maximum, 0U, maximum}},
      // At maximum harvest, eating one and reserving one leaves two unmet.
      Example{{maximum, 1U, 1U, maximum, maximum},
              {{1U, 0U, 1U, maximum - 2U}, 1U, maximum - 2U, 2U}}};

  // Check each case against a separate, interleaved winter.
  for (const auto &example : examples) {
    if (!check_replay(example)) {
      return EXIT_FAILURE;
    }
  }
  return check_missing_inputs() ? EXIT_SUCCESS : EXIT_FAILURE;
}
