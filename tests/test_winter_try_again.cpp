#include "alder_valley.hpp"
#include "desktop.hpp"
#include "valley_view.hpp"
#include "winter_hud.hpp"
#include "winter_results.hpp"
#include "winter_session.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {

namespace valley = game_core::alder_valley;

using game_core::RegionId;
using game_core::Season;
using game_core::WinterPhase;
using game_core::WinterSession;
using game_core::World;
using game_core::WorldDate;
using platform_sdl3::DesktopWindow;
using platform_sdl3::WindowStep;
using platform_sdl3::WinterControlField;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

// Independently pinned HUD, panel and highlight colors.
constexpr Uint32 panel_border{0xffedb6};
constexpr Uint32 highlight_gold{0xffd549};
constexpr Uint32 run_fill_active{0x173c2c};
constexpr Uint32 ink_missing{0xf2a77b};

/** @brief Independently computed letterbox projection for a window size. */
struct LayoutView {
  int width{};
  int height{};
  float left{};
  float top{};
  float map_width{};
  float map_height{};
};

constexpr LayoutView starting_view{960, 540, 0.0F, 0.0F, 960.0F, 540.0F};
constexpr LayoutView wide_view{1440, 600, 187.0F, 0.0F, 1066.0F, 600.0F};
constexpr LayoutView tall_view{640, 640, 0.0F, 140.0F, 640.0F, 360.0F};

/**
 * @brief Project a logical valley point to window coordinates for a layout.
 * @param view Expected letterbox layout.
 * @param lx Logical horizontal coordinate.
 * @param ly Logical vertical coordinate.
 * @return Displayed position in window coordinates.
 */
[[nodiscard]] SDL_FPoint project(LayoutView view, float lx, float ly) noexcept {
  return {view.left + lx * (view.map_width / 960.0F),
          view.top + ly * (view.map_height / 540.0F)};
}

/**
 * @brief Compute the center of a logical rectangle.
 * @param rect Axis-aligned logical rectangle.
 * @return Center point in logical map units.
 */
[[nodiscard]] SDL_FPoint center_of(SDL_FRect rect) noexcept {
  return {rect.x + rect.w / 2.0F, rect.y + rect.h / 2.0F};
}

/**
 * @brief Count pixels matching an exact RGB color inside a logical rectangle.
 * @param image Loaded frame surface.
 * @param view Active letterbox layout.
 * @param logical_rect Region of interest in 960-by-540 logical units.
 * @param target_rgb Packed 24-bit RGB color to count.
 * @return Number of matching pixels, or std::nullopt on conversion error.
 */
[[nodiscard]] std::optional<int> count_color_in_rect(SDL_Surface &image,
                                                     LayoutView view,
                                                     SDL_FRect logical_rect,
                                                     Uint32 target_rgb) {
  const Surface rgb{SDL_ConvertSurface(&image, SDL_PIXELFORMAT_XRGB8888),
                    SDL_DestroySurface};
  if (!rgb) {
    return std::nullopt;
  }
  const auto tl = project(view, logical_rect.x, logical_rect.y);
  const auto br = project(view, logical_rect.x + logical_rect.w,
                          logical_rect.y + logical_rect.h);
  const int x0 = std::max(0, static_cast<int>(std::floor(tl.x)));
  const int y0 = std::max(0, static_cast<int>(std::floor(tl.y)));
  const int x1 = std::min(rgb->w, static_cast<int>(std::ceil(br.x)));
  const int y1 = std::min(rgb->h, static_cast<int>(std::ceil(br.y)));
  const auto *base = static_cast<const Uint8 *>(rgb->pixels);
  int count{0};
  for (int y = y0; y < y1; ++y) {
    const auto *row = reinterpret_cast<const Uint32 *>(
        base +
        static_cast<std::size_t>(y) * static_cast<std::size_t>(rgb->pitch));
    for (int x = x0; x < x1; ++x) {
      if ((row[x] & 0x00ffffffU) == target_rgb) {
        ++count;
      }
    }
  }
  return count;
}

/**
 * @brief Require zero leftover or newly presented BMP files.
 * @return False if any SDL_window*.bmp file exists in the scratch directory.
 */
[[nodiscard]] bool expect_no_frame() {
  int count{0};
  auto **files = SDL_GlobDirectory(".", "SDL_window*.bmp", 0U, &count);
  const bool ok = files != nullptr && count == 0;
  if (!ok) {
    std::cerr << "Expected 0 frames, got " << count << '\n';
  }
  SDL_free(files);
  return ok;
}

/**
 * @brief Load and remove exactly one presented dummy-driver BMP.
 * @return Loaded surface, or null if count != 1 or file removal fails.
 */
[[nodiscard]] Surface take_frame() {
  int count{0};
  auto **files = SDL_GlobDirectory(".", "SDL_window*.bmp", 0U, &count);
  if (files == nullptr || count != 1) {
    std::cerr << "Expected 1 frame, got " << count << '\n';
    SDL_free(files);
    return Surface{nullptr, SDL_DestroySurface};
  }
  const std::string path{files[0]};
  SDL_free(files);
  Surface frame{SDL_LoadBMP(path.c_str()), SDL_DestroySurface};
  if (!SDL_RemovePath(path.c_str())) {
    std::cerr << "Failed to remove frame " << path << '\n';
    return Surface{nullptr, SDL_DestroySurface};
  }
  return frame;
}

/**
 * @brief Resolve the single live SDL window without inspecting adapter state.
 * @return Borrowed SDL window handle, or null on missing/duplicate windows.
 */
[[nodiscard]] SDL_Window *only_window() {
  int count{0};
  auto **windows = SDL_GetWindows(&count);
  SDL_Window *window = windows != nullptr && count == 1 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}

/**
 * @brief Push a real SDL mouse button event onto the event queue.
 * @param id Destination SDL window ID.
 * @param type SDL_EVENT_MOUSE_BUTTON_DOWN or SDL_EVENT_MOUSE_BUTTON_UP.
 * @param button SDL button constant.
 * @param pos Window coordinates.
 * @return False if SDL rejects the queued event.
 */
[[nodiscard]] bool push_mouse(SDL_WindowID id, SDL_EventType type, Uint8 button,
                              SDL_FPoint pos) {
  SDL_Event event{};
  event.button.type = type;
  event.button.windowID = id;
  event.button.button = button;
  event.button.down = (type == SDL_EVENT_MOUSE_BUTTON_DOWN);
  event.button.clicks = 1U;
  event.button.x = pos.x;
  event.button.y = pos.y;
  return SDL_PushEvent(&event);
}

/**
 * @brief Push a real SDL keyboard press event onto the event queue.
 * @param id Destination SDL window ID.
 * @param key SDL keycode.
 * @return False if SDL rejects the queued event.
 */
[[nodiscard]] bool push_key(SDL_WindowID id, SDL_Keycode key) {
  SDL_Event event{};
  event.key.type = SDL_EVENT_KEY_DOWN;
  event.key.windowID = id;
  event.key.key = key;
  event.key.down = true;
  return SDL_PushEvent(&event);
}

/**
 * @brief Push a window lifecycle event onto the SDL queue.
 * @param id Destination SDL window ID.
 * @param type Window event type.
 * @return False if SDL rejects the queued event.
 */
[[nodiscard]] bool push_window(SDL_WindowID id, SDL_EventType type) {
  SDL_Event event{};
  event.window.type = type;
  event.window.windowID = id;
  return SDL_PushEvent(&event);
}

/**
 * @brief Click the projected center of a logical rectangle.
 * @param id Live SDL window ID.
 * @param view Active window layout.
 * @param rect Logical rectangle to click.
 * @return False if SDL rejects the mouse event.
 */
[[nodiscard]] bool click_rect(SDL_WindowID id, LayoutView view,
                              SDL_FRect rect) {
  const auto c = center_of(rect);
  return push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                    project(view, c.x, c.y));
}

/**
 * @brief Find the marker bounds for a valley RegionId in valley_layout.
 * @param region Stable site key.
 * @return Logical marker rectangle, or empty rect if unknown.
 */
[[nodiscard]] SDL_FRect marker_of(RegionId region) noexcept {
  for (const auto &site : platform_sdl3::valley_layout) {
    if (site.region.value == region.value) {
      return site.bounds;
    }
  }
  return SDL_FRect{};
}

/**
 * @brief Verify Ironfell's results panel visibility, intact gold brackets,
 *        HUD gold ban and active Run Winter fill after reset.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param expect_panel True when Ironfell's panel should be visible.
 * @return False if frame size, panel visibility, brackets or HUD fail.
 */
[[nodiscard]] bool verify_ironfell_frame(SDL_Surface &image, LayoutView view,
                                         bool expect_panel) {
  if (image.w != view.width || image.h != view.height) {
    return false;
  }
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_FRect panel = platform_sdl3::results_panel_bounds(valley::ironfell);
  const SDL_FRect m = marker_of(valley::ironfell);
  const SDL_FRect halo{m.x - 12.0F, m.y - 12.0F, m.w + 24.0F, m.h + 24.0F};
  const SDL_FRect run_inner{hud.run_button.x + 3.0F, hud.run_button.y + 3.0F,
                            hud.run_button.w - 6.0F, hud.run_button.h - 6.0F};
  const auto panel_px = count_color_in_rect(image, view, panel, panel_border);
  const auto bracket_gold =
      count_color_in_rect(image, view, halo, highlight_gold);
  const auto hud_gold =
      count_color_in_rect(image, view, hud.bar, highlight_gold);
  const auto run_green =
      count_color_in_rect(image, view, run_inner, run_fill_active);
  if (!panel_px || !bracket_gold || !hud_gold || !run_green || *hud_gold != 0 ||
      *bracket_gold <= 0) {
    return false;
  }
  if (expect_panel) {
    return *panel_px > 0;
  }
  return *panel_px == 0 && *run_green > 0;
}

/**
 * @brief Verify Run B -> Try Again -> unlock/edit -> Run C at 960x540 while
 *        keeping Ironfell selected and clearing the results panel.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused winter session.
 * @return False if Run B, Try Again teardown, idempotency or Run C fails.
 */
[[nodiscard]] bool check_try_again_starting(DesktopWindow &view,
                                            SDL_WindowID id,
                                            WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  // Select Ironfell, set Run B (100/10) and run winter.
  if (!click_rect(id, starting_view, marker_of(valley::ironfell)) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !session.ledger ||
      session.ledger->delivered != 10U ||
      session.ledger->ironfell_shortfall != 20U) {
    return false;
  }
  const Surface b_frame = take_frame();
  if (!b_frame || !verify_ironfell_frame(*b_frame, starting_view, true)) {
    std::cerr << "Run B results panel missing before Try Again\n";
    return false;
  }
  // Click Try Again: panel disappears, Ironfell stays selected, draft kept.
  if (!click_rect(id, starting_view, hud.try_again_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Paused || session.ledger.has_value() ||
      session.committed_inputs.has_value() ||
      game_core::summarize_town_winter(session, valley::ironfell).has_value() ||
      game_core::compare_dates(session.state.world.date,
                               WorldDate{1U, Season::Spring}) !=
          game_core::DateOrder::Same ||
      session.state.history.size() != 0U ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{10} ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != valley::ironfell.value) {
    std::cerr << "Try Again failed to reset session cleanly\n";
    return false;
  }
  const Surface reset_frame = take_frame();
  if (!reset_frame ||
      !verify_ironfell_frame(*reset_frame, starting_view, false)) {
    std::cerr << "Try Again frame kept panel or lost Ironfell brackets\n";
    return false;
  }
  // Second Try Again while cleanly Paused keeps state with no redraw.
  if (!click_rect(id, starting_view, hud.try_again_button) ||
      view.pump(session) != WindowStep::Running || !expect_no_frame() ||
      !click_rect(id, starting_view, hud.reserve_minus) ||
      !click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !session.ledger ||
      session.ledger->delivered != 20U ||
      session.ledger->ironfell_shortfall != 10U ||
      session.state.history.size() != 1U) {
    std::cerr << "Post-reset edit or Run C re-run failed\n";
    return false;
  }
  const Surface c_frame = take_frame();
  return c_frame && verify_ironfell_frame(*c_frame, starting_view, true);
}

/**
 * @brief Verify Try Again clears a paused HUD error banner without losing draft
 *        or selection, then restores Run A (120/10) and completes it.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Completed Run C session (Ironfell selected).
 * @return False if paused error clearing or Run A restoration fails.
 */
[[nodiscard]] bool check_paused_error_clear(DesktopWindow &view,
                                            SDL_WindowID id,
                                            WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_FRect err_strip{hud.run_button.x - 1.0F, hud.bar.y + 3.0F, 206.0F,
                            16.0F};
  // Reset, clear Harvest, trigger invalid-submit error, then clear via Try
  // Again.
  if (!click_rect(id, starting_view, hud.try_again_button) ||
      !click_rect(id, starting_view, hud.harvest_value) ||
      !push_key(id, SDLK_BACKSPACE) || !push_key(id, SDLK_BACKSPACE) ||
      !push_key(id, SDLK_BACKSPACE) ||
      !click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running || !view.has_input_error() ||
      !take_frame() || !click_rect(id, starting_view, hud.try_again_button) ||
      view.pump(session) != WindowStep::Running || view.has_input_error() ||
      session.draft.harvest.has_value() ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != valley::ironfell.value) {
    return false;
  }
  const Surface cleared = take_frame();
  const auto err_px = cleared ? count_color_in_rect(*cleared, starting_view,
                                                    err_strip, ink_missing)
                              : std::optional<int>{};
  if (!err_px || *err_px != 0) {
    return false;
  }
  return click_rect(id, starting_view, hud.harvest_value) &&
         push_key(id, SDLK_1) && push_key(id, SDLK_2) && push_key(id, SDLK_0) &&
         click_rect(id, starting_view, hud.reserve_plus) &&
         click_rect(id, starting_view, hud.run_button) &&
         view.pump(session) == WindowStep::Running &&
         session.phase == WinterPhase::Completed && take_frame() != nullptr;
}

/**
 * @brief Verify non-primary, release, foreign, minimized and 1x1 clicks on
 *        Try Again are ignored without resetting a Completed session.
 * @param view Open DesktopWindow at starting_view.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @param session Completed Run A session.
 * @return False if any ignored input resets the session.
 */
[[nodiscard]] bool check_ignored_try_again(DesktopWindow &view,
                                           SDL_Window *window, SDL_WindowID id,
                                           WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_WindowID other = id == 1U ? 2U : 1U;
  const auto try_pt = project(starting_view, center_of(hud.try_again_button).x,
                              center_of(hud.try_again_button).y);
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, try_pt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, try_pt) ||
      !push_mouse(other, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  try_pt) ||
      !push_window(id, SDL_EVENT_WINDOW_MINIMIZED) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, try_pt) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !expect_no_frame() ||
      !push_window(id, SDL_EVENT_WINDOW_RESTORED) ||
      view.pump(session) != WindowStep::Running || !take_frame()) {
    return false;
  }
  return SDL_SetWindowSize(window, 1, 1) && SDL_SyncWindow(window) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                    {0.0F, 0.0F}) &&
         view.pump(session) == WindowStep::Running &&
         session.phase == WinterPhase::Completed && expect_no_frame();
}

/**
 * @brief Verify Try Again at wide 1440x600: reset Run A, edit to Run B, re-run.
 * @param view Open DesktopWindow (Ironfell selected, Completed Run A).
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @param session Completed Run A winter session.
 * @return False if wide Try Again teardown, edit or Run B fails.
 */
[[nodiscard]] bool check_wide_try_again(DesktopWindow &view, SDL_Window *window,
                                        SDL_WindowID id,
                                        WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  if (!SDL_SetWindowSize(window, wide_view.width, wide_view.height) ||
      !SDL_SyncWindow(window) || view.pump(session) != WindowStep::Running ||
      !take_frame() || !click_rect(id, wide_view, hud.try_again_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Paused) {
    return false;
  }
  const Surface wide_reset = take_frame();
  if (!wide_reset || !verify_ironfell_frame(*wide_reset, wide_view, false) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !session.ledger ||
      session.ledger->delivered != 10U ||
      session.ledger->ironfell_shortfall != 20U ||
      session.state.history.size() != 1U) {
    return false;
  }
  const Surface wide_b = take_frame();
  return wide_b && verify_ironfell_frame(*wide_b, wide_view, true);
}

/**
 * @brief Verify Try Again at tall 640x640 (with letterbox margin rejection):
 *        reset Run B, edit to Run C and re-run cleanly.
 * @param view Open DesktopWindow (Ironfell selected, Completed Run B).
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @param session Completed Run B winter session.
 * @return False if margin rejection, tall Try Again teardown or Run C fails.
 */
[[nodiscard]] bool check_tall_try_again(DesktopWindow &view, SDL_Window *window,
                                        SDL_WindowID id,
                                        WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  if (!SDL_SetWindowSize(window, tall_view.width, tall_view.height) ||
      !SDL_SyncWindow(window) || view.pump(session) != WindowStep::Running ||
      !take_frame() ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {320.0F, 50.0F}) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !expect_no_frame() ||
      !click_rect(id, tall_view, hud.try_again_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Paused) {
    return false;
  }
  const Surface tall_reset = take_frame();
  if (!tall_reset || !verify_ironfell_frame(*tall_reset, tall_view, false) ||
      !click_rect(id, tall_view, hud.reserve_minus) ||
      !click_rect(id, tall_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !session.ledger ||
      session.ledger->delivered != 20U ||
      session.ledger->ironfell_shortfall != 10U ||
      session.state.history.size() != 1U) {
    return false;
  }
  const Surface tall_c = take_frame();
  return tall_c && verify_ironfell_frame(*tall_c, tall_view, true);
}

} // namespace

/**
 * @brief Drive SDL3 Try Again clicks across sizes, verifying panel teardown,
 *        bracket preservation, control unlocking and zero-carryover re-runs.
 * @return EXIT_SUCCESS only when every UI and core contract passes.
 */
int main(int, char **) {
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !expect_no_frame()) {
    std::cerr << "Run winter_try_again through CTest in its clean scratch "
                 "directory\n";
    return EXIT_FAILURE;
  }
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session) {
    return EXIT_FAILURE;
  }
  {
    DesktopWindow view{};
    if (!view.open(starting_view.width, starting_view.height)) {
      return EXIT_FAILURE;
    }
    auto *window = only_window();
    if (window == nullptr || view.pump(*session) != WindowStep::Running ||
        !take_frame()) {
      return EXIT_FAILURE;
    }
    const auto id = SDL_GetWindowID(window);
    if (!check_try_again_starting(view, id, *session) ||
        !check_paused_error_clear(view, id, *session) ||
        !check_ignored_try_again(view, window, id, *session) ||
        !check_wide_try_again(view, window, id, *session) ||
        !check_tall_try_again(view, window, id, *session)) {
      return EXIT_FAILURE;
    }
  }
  if (SDL_WasInit(0U) != 0U || !expect_no_frame()) {
    std::cerr << "Winter try again cleanup verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
