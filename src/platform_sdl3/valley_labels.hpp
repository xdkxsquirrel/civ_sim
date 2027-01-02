#ifndef CIV_SIM_PLATFORM_SDL3_VALLEY_LABELS_HPP
#define CIV_SIM_PLATFORM_SDL3_VALLEY_LABELS_HPP

#include "alder_valley.hpp"

#include <SDL3/SDL_render.h>

#include <optional>

namespace platform_sdl3 {

/**
 * @brief Overlay the four place names and optional selection after draw_valley.
 * @param renderer Map renderer in the valley's logical coordinate space.
 * @param world Read-only snapshot used to draw the map.
 * @param selected Registered site to highlight, or no value to omit brackets.
 * @return False with an SDL diagnostic on invalid input or drawing failure.
 */
[[nodiscard]] bool draw_labels(SDL_Renderer &renderer,
                               const game_core::World &world,
                               std::optional<game_core::RegionId> selected);

namespace detail {

/**
 * @brief Validate and render a complete set of names keyed by region.
 * @param renderer Renderer prepared by the map pass.
 * @param world Snapshot in which all four sites must exist.
 * @param selected Optional location key, including a vacant site.
 * @param sites Source of names, independent of marker order.
 * @return False with an SDL diagnostic on bad names, keys or renderer errors.
 */
[[nodiscard]] bool
draw_site_labels(SDL_Renderer &renderer, const game_core::World &world,
                 std::optional<game_core::RegionId> selected,
                 decltype(game_core::alder_valley::locations) &sites);

} // namespace detail
} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_VALLEY_LABELS_HPP
