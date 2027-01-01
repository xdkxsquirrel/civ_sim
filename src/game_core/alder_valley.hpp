#ifndef CIV_SIM_GAME_CORE_ALDER_VALLEY_HPP
#define CIV_SIM_GAME_CORE_ALDER_VALLEY_HPP

#include "season.hpp"
#include "world.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace game_core {
namespace alder_valley {

/** @brief A named site whose occupant is resolved through WorldRecords. */
struct Location {
  RegionId region{};
  std::string_view name{};
};

/** @brief One bidirectional leg of the valley's shared ferry route. */
struct FerryLink {
  RegionId from{};
  RegionId to{};
};

// Stable map keys follow the farms, port and hills, then the open crossing.
inline constexpr RegionId reedbank{1U};
inline constexpr RegionId crosswater{2U};
inline constexpr RegionId ironfell{3U};
inline constexpr RegionId south_ford{4U};

/** @brief Map order and permanent labels shared by all valley scenarios. */
inline constexpr std::array locations{
    Location{reedbank, "Reedbank"}, Location{crosswater, "Crosswater"},
    Location{ironfell, "Ironfell"}, Location{south_ford, "South Ford"}};

/** @brief Both ferry legs meet at Crosswater. South Ford has no road yet. */
inline constexpr std::array ferry_links{FerryLink{reedbank, crosswater},
                                        FerryLink{crosswater, ironfell}};

} // namespace alder_valley

/**
 * @brief Build the three founding towns and leave South Ford vacant.
 * @param seed Initial gameplay seed, including zero.
 * @return A fresh spring state or no value if registration or placement fails.
 */
[[nodiscard]] std::optional<SeasonState>
make_alder_valley(std::uint32_t seed) noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_ALDER_VALLEY_HPP
