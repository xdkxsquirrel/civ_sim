#ifndef CIV_SIM_PLATFORM_SDL3_WINTER_RESULTS_HPP
#define CIV_SIM_PLATFORM_SDL3_WINTER_RESULTS_HPP

#include "winter_session.hpp"

#include <SDL3/SDL_render.h>

#include <optional>

namespace platform_sdl3 {

/**
 * @brief Return the deterministic logical bounds for a site's results panel.
 * @param region Stable Alder Valley region key.
 * @return Framed panel rectangle inside [12, 948) x [90, 528), or an empty
 *         rectangle for zero or unknown region keys.
 */
[[nodiscard]] SDL_FRect
results_panel_bounds(game_core::RegionId region) noexcept;

/**
 * @brief Check whether a logical click falls inside a currently visible panel.
 * @param session Active winter session (panel is visible only once settled).
 * @param selected Currently selected valley site, if any.
 * @param logical_x Horizontal coordinate in [0, 960).
 * @param logical_y Vertical coordinate in [0, 540).
 * @return True when the results panel is visible and contains (logical_x,
 *         logical_y), keeping the active site selected.
 */
[[nodiscard]] bool
winter_results_contains(const game_core::WinterSession &session,
                        std::optional<game_core::RegionId> selected,
                        float logical_x, float logical_y) noexcept;

/**
 * @brief Draw the post-winter per-town grain totals panel beside selected.
 * @param renderer Map renderer in the valley's 960-by-540 logical space.
 * @param session Read-only winter session providing settled totals.
 * @param selected Currently selected site, or std::nullopt to hide the panel.
 * @return True when hidden or rendered cleanly; false with an SDL diagnostic
 *         before painting any pixels if selected is invalid or unregistered on
 *         a settled session, or on an SDL rendering error.
 */
[[nodiscard]] bool
draw_winter_results(SDL_Renderer &renderer,
                    const game_core::WinterSession &session,
                    std::optional<game_core::RegionId> selected);

} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_WINTER_RESULTS_HPP
