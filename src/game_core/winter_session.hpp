#ifndef CIV_SIM_GAME_CORE_WINTER_SESSION_HPP
#define CIV_SIM_GAME_CORE_WINTER_SESSION_HPP

#include "grain_shipment.hpp"
#include "season.hpp"
#include "winter_inputs.hpp"
#include "world.hpp"

#include <cstdint>
#include <optional>

namespace game_core {

/** @brief Lifecycle phase of a single playable Alder Valley winter. */
enum class WinterPhase : std::uint8_t { Paused, Completed };

/** @brief Result of applying one paused winter input edit. */
enum class WinterEditStatus : std::uint8_t { Applied, NotPaused, OutOfRange };

/** @brief Result of submitting paused edits and running one winter. */
enum class WinterRunStatus : std::uint8_t {
  Completed,
  AlreadyCompleted,
  InvalidInputs,
  SeasonFailed
};

/**
 * @brief Complete caller-owned state for one playable Alder Valley winter.
 *
 * Groups the opening seed, current phase, editable draft, active world state,
 * and post-winter results without hidden mutable state.
 */
struct WinterSession {
  std::uint32_t opening_seed{World{}.seed};
  WinterPhase phase{WinterPhase::Paused};
  WinterInputDraft draft{};
  SeasonState state{};
  std::optional<WinterInputs> committed_inputs{};
  std::optional<DeliveryLedger> ledger{};
};

/**
 * @brief Create a paused pre-harvest Alder Valley winter session.
 * @param seed Starting seed for the untouched gameplay random stream.
 * @return A fresh paused session initialized with usual winter inputs, or no
 *         value if valley setup fails.
 */
[[nodiscard]] std::optional<WinterSession>
make_winter_session(std::uint32_t seed) noexcept;

/**
 * @brief Edit Reedbank's field yield while the session is paused.
 * @param session Winter session to update on success.
 * @param harvest Whole sacks in [0, UINT32_MAX], or std::nullopt to clear.
 * @return Applied on success, NotPaused if not paused, or OutOfRange without
 *         modifying the existing draft.
 */
[[nodiscard]] WinterEditStatus
set_winter_harvest(WinterSession &session,
                   std::optional<std::int64_t> harvest) noexcept;

/**
 * @brief Edit Reedbank's reserve target while the session is paused.
 * @param session Winter session to update on success.
 * @param reserve_target Whole sacks in [0, UINT32_MAX], or std::nullopt to
 *                       clear.
 * @return Applied on success, NotPaused if not paused, or OutOfRange without
 *         modifying the existing draft.
 */
[[nodiscard]] WinterEditStatus
set_winter_reserve_target(WinterSession &session,
                          std::optional<std::int64_t> reserve_target) noexcept;

/**
 * @brief Validate paused inputs, settle the grain shipment and advance one
 *        season atomically.
 * @param session Active winter session committed only when every step succeeds.
 * @return Completed on success, AlreadyCompleted if not paused, InvalidInputs
 *         when draft validation fails, or SeasonFailed if season advancement
 *         fails. Any non-Completed result leaves session completely unchanged.
 */
[[nodiscard]] WinterRunStatus run_one_winter(WinterSession &session) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_WINTER_SESSION_HPP
