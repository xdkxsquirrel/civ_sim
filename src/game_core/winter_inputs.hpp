#ifndef CIV_SIM_GAME_CORE_WINTER_INPUTS_HPP
#define CIV_SIM_GAME_CORE_WINTER_INPUTS_HPP

#include "season.hpp"

#include <cstdint>
#include <optional>

namespace game_core {

/**
 * @brief Editable whole sacks. A missing entry is distinct from explicit zero.
 *
 * Signed 64-bit entries retain negative and oversized requests for validation.
 */
struct WinterInputDraft {
  std::optional<std::int64_t> harvest{};
  std::optional<std::int64_t> local_need{};
  std::optional<std::int64_t> reserve_target{};
  std::optional<std::int64_t> import_demand{};
  std::optional<std::int64_t> ferry_capacity{};
};

/** @brief Starting quantities in whole sacks, before any grain is allocated. */
struct WinterInputs {
  // Reedbank's needs and reserve target can exceed its harvest.
  std::uint32_t harvest{0U};
  std::uint32_t local_need{0U};
  std::uint32_t reserve_target{0U};
  std::uint32_t import_demand{0U};  ///< Ironfell's requested imports.
  std::uint32_t ferry_capacity{0U}; ///< Shared across both ferry legs.
};

/**
 * @brief An independent starting valley and its validated winter requests.
 *
 * The experiment assumes no opening stocks, losses or other suppliers, and
 * enough payment for any shipment.
 */
struct WinterScenario {
  SeasonState state{};
  WinterInputs inputs{};
};

/**
 * @brief Prepare run A from the README's winter experiment.
 * @return A fresh, editable draft with all five quantities present.
 */
[[nodiscard]] WinterInputDraft usual_winter_inputs() noexcept;

/**
 * @brief Pair a fresh Alder Valley with the requested whole sacks.
 * @param seed Starting seed for the valley's untouched gameplay stream.
 * @param draft Five required quantities, each from zero through UINT32_MAX.
 * @return A fresh scenario or no value for invalid inputs or setup failure.
 */
[[nodiscard]] std::optional<WinterScenario>
make_alder_winter(std::uint32_t seed, const WinterInputDraft &draft) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_WINTER_INPUTS_HPP
