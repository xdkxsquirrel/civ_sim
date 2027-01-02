#include "winter_session.hpp"

#include "alder_valley.hpp"

#include <limits>

namespace game_core {
namespace {

/**
 * @brief Validate and write one editable winter draft field while paused.
 * @param session Owning winter session checked for the paused phase.
 * @param field Target draft slot to replace only on success.
 * @param amount Whole sacks in [0, UINT32_MAX], or std::nullopt to clear.
 * @return Applied on success, NotPaused when locked, or OutOfRange on invalid
 *         signed bounds without modifying the target slot.
 */
[[nodiscard]] WinterEditStatus
apply_draft_edit(const WinterSession &session,
                 std::optional<std::int64_t> &field,
                 const std::optional<std::int64_t> amount) noexcept {
  // Enforce the phase lock before range checks so completed winters always
  // reject edits for the same explicit reason.
  if (session.phase != WinterPhase::Paused) {
    return WinterEditStatus::NotPaused;
  }
  // Keep std::nullopt valid so a cleared entry stays distinct from zero sacks.
  constexpr auto max_sacks =
      static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
  if (amount && (*amount < 0 || *amount > max_sacks)) {
    return WinterEditStatus::OutOfRange;
  }
  field = amount;
  return WinterEditStatus::Applied;
}

} // namespace

/**
 * @brief Build an independent paused Alder Valley winter from usual defaults.
 * @param seed Seed passed unchanged to the valley factory.
 * @return A fresh paused session or no value if valley registration fails.
 */
std::optional<WinterSession>
make_winter_session(const std::uint32_t seed) noexcept {
  const auto valley = make_alder_valley(seed);
  if (!valley) {
    return std::nullopt;
  }
  return WinterSession{seed,    WinterPhase::Paused, usual_winter_inputs(),
                       *valley, std::nullopt,        std::nullopt};
}

/**
 * @brief Update only Reedbank's harvest field in the paused draft.
 * @param session Session whose draft harvest will be updated.
 * @param harvest Requested whole sacks or std::nullopt when cleared.
 * @return Applied, NotPaused or OutOfRange.
 */
WinterEditStatus
set_winter_harvest(WinterSession &session,
                   const std::optional<std::int64_t> harvest) noexcept {
  return apply_draft_edit(session, session.draft.harvest, harvest);
}

/**
 * @brief Update only Reedbank's reserve target in the paused draft.
 * @param session Session whose draft reserve target will be updated.
 * @param reserve_target Requested whole sacks or std::nullopt when cleared.
 * @return Applied, NotPaused or OutOfRange.
 */
WinterEditStatus set_winter_reserve_target(
    WinterSession &session,
    const std::optional<std::int64_t> reserve_target) noexcept {
  return apply_draft_edit(session, session.draft.reserve_target,
                          reserve_target);
}

/**
 * @brief Submit paused inputs, settle grain delivery and advance one season.
 * @param session Winter session updated atomically on success.
 * @return Completed, AlreadyCompleted, InvalidInputs or SeasonFailed.
 */
WinterRunStatus run_one_winter(WinterSession &session) noexcept {
  // Pressing Run after completion must never re-run or advance twice.
  if (session.phase != WinterPhase::Paused) {
    return WinterRunStatus::AlreadyCompleted;
  }
  // Delegate validation to make_alder_winter rather than duplicating checks.
  const auto scenario = make_alder_winter(session.opening_seed, session.draft);
  if (!scenario) {
    return WinterRunStatus::InvalidInputs;
  }
  // Compute the ledger through the canonical grain_shipment settlement pass.
  const DeliveryLedger ledger = settle_grain_shipment(scenario->inputs);
  // Advance a copy of the session state so season failure rolls back cleanly.
  SeasonState next_state = session.state;
  if (advance_season(next_state, 0U, nullptr) != StepStatus::Advanced) {
    return WinterRunStatus::SeasonFailed;
  }
  session.state = next_state;
  session.committed_inputs = scenario->inputs;
  session.ledger = ledger;
  session.phase = WinterPhase::Completed;
  return WinterRunStatus::Completed;
}

/**
 * @brief Map a completed winter's ledger onto one registered valley location.
 * @param session Completed winter session (never modified).
 * @param region Typed region identifier for the selected valley site.
 * @return TownWinterSummary for Reedbank, Crosswater, Ironfell or South Ford,
 *         or std::nullopt fail-closed on paused/unsettled/invalid queries.
 */
std::optional<TownWinterSummary>
summarize_town_winter(const WinterSession &session,
                      const RegionId region) noexcept {
  // Refuse summaries until a winter has actually completed and settled.
  if (session.phase != WinterPhase::Completed || !session.ledger ||
      !session.committed_inputs || region.value == 0U ||
      !session.state.world.records.region(region)) {
    return std::nullopt;
  }
  const auto &ledger = *session.ledger;
  const auto &inputs = *session.committed_inputs;
  // Resolve strictly by stable typed RegionId rather than array or town index.
  if (region.value == alder_valley::reedbank.value) {
    return TownWinterSummary{region,
                             TownWinterRole::Exporter,
                             ledger.local.local_use,
                             ledger.reedbank_stock,
                             ledger.delivered,
                             ledger.local.local_shortfall,
                             0U};
  }
  if (region.value == alder_valley::crosswater.value) {
    return TownWinterSummary{
        region, TownWinterRole::FerryPort, 0U, 0U, ledger.delivered,
        0U,     inputs.ferry_capacity};
  }
  if (region.value == alder_valley::ironfell.value) {
    return TownWinterSummary{
        region,           TownWinterRole::Importer,  0U, 0U,
        ledger.delivered, ledger.ironfell_shortfall, 0U};
  }
  if (region.value == alder_valley::south_ford.value) {
    return TownWinterSummary{
        region, TownWinterRole::VacantCrossing, 0U, 0U, 0U, 0U, 0U};
  }
  return std::nullopt;
}

/**
 * @brief Reset a winter session to the opening Spring Year 1 pre-harvest state.
 * @param session Winter session replaced atomically only after valley rebuild.
 * @param mode KeepDraft preserves edited draft fields; RestoreUsual resets
 *             them to run A defaults.
 * @return True on reset, false with session untouched on valley setup failure.
 */
bool reset_winter_session(WinterSession &session,
                          const ResetInputs mode) noexcept {
  // Rebuild the opening valley before modifying any field so failure is clean.
  const auto valley = make_alder_valley(session.opening_seed);
  if (!valley) {
    return false;
  }
  WinterInputDraft next_draft = session.draft;
  // Exhaustive switch without default so new ResetInputs modes fail to compile.
  switch (mode) {
  case ResetInputs::KeepDraft:
    break;
  case ResetInputs::RestoreUsual:
    next_draft = usual_winter_inputs();
    break;
  }
  session.state = *valley;
  session.draft = next_draft;
  session.phase = WinterPhase::Paused;
  session.committed_inputs.reset();
  session.ledger.reset();
  return true;
}

} // namespace game_core
