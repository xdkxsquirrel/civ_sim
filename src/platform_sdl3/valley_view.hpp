#ifndef CIV_SIM_PLATFORM_SDL3_VALLEY_VIEW_HPP
#define CIV_SIM_PLATFORM_SDL3_VALLEY_VIEW_HPP

#include "alder_valley.hpp"

#include <SDL3/SDL_render.h>

#include <array>

namespace platform_sdl3 {

// Keep the initial 16:9 window as the shared coordinate space at every size.
inline constexpr int valley_width{960};
inline constexpr int valley_height{540};

/** @brief A stable map key and its marker footprint in logical units. */
struct SiteMarker {
  game_core::RegionId region{};
  SDL_FRect bounds{};
};

// The three ports follow the north channel. The ford sits on the return bend.
// Each 84-unit square leaves room beneath the emblem for its full place name.
inline constexpr std::array valley_layout{
    SiteMarker{game_core::alder_valley::reedbank, {120, 135, 84, 84}},
    SiteMarker{game_core::alder_valley::crosswater, {420, 198, 84, 84}},
    SiteMarker{game_core::alder_valley::ironfell, {747, 123, 84, 84}},
    SiteMarker{game_core::alder_valley::south_ford, {555, 357, 84, 84}}};

/**
 * @brief Draw the valley, leaving logical coordinates active for overlays.
 * @param renderer Cleared output to draw into. The caller presents the frame.
 * @param world Read-only snapshot containing the four registered sites.
 * @return False with an SDL diagnostic on invalid data or a rendering failure.
 */
[[nodiscard]] bool draw_valley(SDL_Renderer &renderer,
                               const game_core::World &world);

} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_VALLEY_VIEW_HPP
