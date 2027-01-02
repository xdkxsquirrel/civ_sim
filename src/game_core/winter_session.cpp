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

} // namespace game_core
