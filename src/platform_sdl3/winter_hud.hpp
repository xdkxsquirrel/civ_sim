#ifndef CIV_SIM_PLATFORM_SDL3_WINTER_HUD_HPP
#define CIV_SIM_PLATFORM_SDL3_WINTER_HUD_HPP

#include "winter_session.hpp"

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_render.h>

#include <string_view>

namespace platform_sdl3 {

/** @brief Editable control box currently accepting keyboard digits. */
enum class WinterControlField { None, Harvest, Reserve };

/** @brief Result of routing one logical primary click to the winter HUD. */
enum class WinterHudClickResult {
  Outside,
  Consumed,
  ConsumedChanged,
  SeasonFailed,
  ResetFailed
};

/** @brief Immutable top-bar control rectangles in 960-by-540 logical space. */
struct WinterHudLayout {
  SDL_FRect bar{};
  SDL_FRect status_badge{};
  SDL_FRect harvest_minus{};
  SDL_FRect harvest_value{};
  SDL_FRect harvest_plus{};
  SDL_FRect reserve_minus{};
  SDL_FRect reserve_value{};
  SDL_FRect reserve_plus{};
  SDL_FRect run_button{};
  SDL_FRect try_again_button{};
};

// Keep the paused winter controls in the upper sky strip (y in [21, 84),
// shadow to 87), clear of Ironfell's top selection bracket (y = 111) and all
// other markers and nameplates.
inline constexpr WinterHudLayout winter_hud_layout{
    {24.0F, 21.0F, 912.0F, 63.0F},  {36.0F, 33.0F, 96.0F, 39.0F},
    {150.0F, 44.0F, 48.0F, 30.0F},  {204.0F, 44.0F, 138.0F, 30.0F},
    {348.0F, 44.0F, 48.0F, 30.0F},  {420.0F, 44.0F, 48.0F, 30.0F},
    {474.0F, 44.0F, 138.0F, 30.0F}, {618.0F, 44.0F, 48.0F, 30.0F},
    {678.0F, 44.0F, 128.0F, 30.0F}, {812.0F, 44.0F, 116.0F, 30.0F}};

/**
 * @brief Render crisp edge-snapped 5-by-7 bitmap text in logical HUD space.
 * @param renderer Logical map renderer prepared by draw_valley.
 * @param origin Top-left corner of the first glyph in logical coordinates.
 * @param text Supported ASCII string (1 to 24 characters).
 * @param color RGBA ink color for lit glyph dots.
 * @return False with an SDL diagnostic on invalid text, glyph or render error.
 */
[[nodiscard]] bool draw_hud_text(SDL_Renderer &renderer, SDL_FPoint origin,
                                 std::string_view text, SDL_Color color);

/**
 * @brief Draw the winter controls bar showing phase, inputs, Run Winter, Try
 *        Again and optional inline input error feedback.
 * @param renderer Map renderer in the valley's logical coordinate space.
 * @param session Read-only winter session providing phase and draft values.
 * @param focused Control box currently focused for keyboard digit editing.
 * @param input_error True when a paused Run Winter click failed validation.
 * @return False with an SDL diagnostic on any rendering failure.
 */
[[nodiscard]] bool draw_winter_controls(SDL_Renderer &renderer,
                                        const game_core::WinterSession &session,
                                        WinterControlField focused,
                                        bool input_error = false);

/**
 * @brief Apply one primary mouse press in logical space to the winter HUD.
 * @param logical_x Converted horizontal coordinate in [0, 960).
 * @param logical_y Converted vertical coordinate in [0, 540).
 * @param session Winter session edited by steppers, run or reset via buttons.
 * @param focused Updated when focusing or clearing a value box.
 * @param input_error Set on invalid submit and cleared on edit, run or reset.
 * @return Outside if outside the HUD bar, Consumed or ConsumedChanged when
 *         handled inside the bar, SeasonFailed if season advancement fails, or
 *         ResetFailed if pre-harvest valley reset fails.
 */
[[nodiscard]] WinterHudClickResult handle_winter_hud_click(
    float logical_x, float logical_y, game_core::WinterSession &session,
    WinterControlField &focused, bool &input_error) noexcept;

/**
 * @brief Apply one keyboard key press to the focused winter control box.
 * @param key SDL keycode from SDL_EVENT_KEY_DOWN.
 * @param session Winter session edited while paused.
 * @param focused Active control box (cleared on Escape or when not paused).
 * @param input_error Cleared whenever an edit succeeds or session completes.
 * @return True when draft, focus or error state changed and needs a redraw.
 */
[[nodiscard]] bool handle_winter_hud_key(SDL_Keycode key,
                                         game_core::WinterSession &session,
                                         WinterControlField &focused,
                                         bool &input_error) noexcept;

} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_WINTER_HUD_HPP
