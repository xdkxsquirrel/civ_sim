#include "alder_valley.hpp"
#include "desktop.hpp"
#include "valley_view.hpp"
#include "winter_hud.hpp"
#include "winter_session.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {

using game_core::RegionId;
using game_core::SeasonState;
using game_core::WinterPhase;
using game_core::WinterSession;
using game_core::World;
using platform_sdl3::DesktopWindow;
using platform_sdl3::WindowStep;
using platform_sdl3::WinterControlField;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

// Pin expected HUD ink, warning and map colors independently of winter_hud.cpp.
constexpr Uint32 ink_ivory{0xfff1cb};
constexpr Uint32 ink_missing{0xf2a77b};
constexpr Uint32 highlight_gold{0xffd549};
constexpr Uint32 reedbank_roof{0xff8458};
constexpr Uint32 box_bg{0x102639};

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
 * @brief Read one packed RGB pixel from an SDL surface.
 * @param image Loaded dummy-driver frame.
 * @param x Pixel column.
 * @param y Pixel row.
 * @return Packed 24-bit RGB value or no value on read failure.
 */
[[nodiscard]] std::optional<Uint32> read_pixel(SDL_Surface &image, int x,
                                               int y) {
  Uint8 r{0U};
  Uint8 g{0U};
  Uint8 b{0U};
  if (!SDL_ReadSurfacePixel(&image, x, y, &r, &g, &b, nullptr)) {
    return std::nullopt;
  }
  return (Uint32{r} << 16U) | (Uint32{g} << 8U) | Uint32{b};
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
 * @brief Independently return the lit dot count for a single 5x7 character.
 * @param ch Supported digit or letter from the test strings.
 * @return Number of lit cells in the 5x7 glyph, or 0 for unknown chars.
 */
[[nodiscard]] int expected_glyph_dots(char ch) noexcept {
  switch (ch) {
  case '0':
    return 19;
  case '1':
    return 10;
  case '2':
    return 14;
  case '9':
    return 15;
  case 'M':
    return 18;
  case 'i':
    return 9;
  case 's':
    return 13;
  case 'n':
    return 12;
  case 'g':
    return 14;
  default:
    return 0;
  }
}

/**
 * @brief Verify a value box renders the expected text color and dot coverage,
 *        plus zero highlight gold inside the HUD bar and intact map artwork.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param box Value box rectangle to inspect.
 * @param expected_text Exact value string expected inside box.
 * @param expected_ink Expected text color (ivory for numbers, terracotta for
 *        missing).
 * @return False if the frame size, text pixels, HUD palette or map fails.
 */
[[nodiscard]] bool verify_value_box(SDL_Surface &image, LayoutView view,
                                    SDL_FRect box,
                                    std::string_view expected_text,
                                    Uint32 expected_ink) {
  if (image.w != view.width || image.h != view.height) {
    return false;
  }
  // Shrink inside the 2-unit box border so only interior text ink is counted.
  const SDL_FRect interior{box.x + 3.0F, box.y + 3.0F, box.w - 6.0F,
                           box.h - 6.0F};
  const auto ink_pixels =
      count_color_in_rect(image, view, interior, expected_ink);
  const auto bg_pixels = count_color_in_rect(image, view, interior, box_bg);
  const auto hud_gold = count_color_in_rect(
      image, view, platform_sdl3::winter_hud_layout.bar, highlight_gold);
  if (!ink_pixels || !bg_pixels || !hud_gold || *hud_gold != 0 ||
      *bg_pixels <= 0) {
    std::cerr << "HUD box background or stray gold check failed\n";
    return false;
  }
  // At 960x540 (scale 1.0, dot 2.0), each lit dot spans exactly 4 pixels.
  // At resized layouts, require positive coverage proportional to dot count.
  int total_dots{0};
  for (const char ch : expected_text) {
    total_dots += expected_glyph_dots(ch);
  }
  if (view.width == 960 && *ink_pixels != total_dots * 4) {
    std::cerr << "Expected " << total_dots * 4 << " ink pixels for '"
              << expected_text << "', got " << *ink_pixels << '\n';
    return false;
  }
  if (view.width != 960 && *ink_pixels < total_dots) {
    std::cerr << "Insufficient ink pixels for '" << expected_text << "' on "
              << view.width << " x " << view.height << ": " << *ink_pixels
              << '\n';
    return false;
  }
  // Reedbank's roof must remain unobstructed beneath the HUD bar.
  const auto roof = project(view, 162.0F, 165.0F);
  return read_pixel(image, static_cast<int>(roof.x),
                    static_cast<int>(roof.y)) == reedbank_roof;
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
 * @brief Click the projected center of a logical HUD control rectangle.
 * @param id Live SDL window ID.
 * @param view Active window layout.
 * @param rect Target logical rectangle.
 * @return False if SDL rejects the mouse event.
 */
[[nodiscard]] bool click_rect(SDL_WindowID id, LayoutView view,
                              SDL_FRect rect) {
  const auto c = center_of(rect);
  return push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                    project(view, c.x, c.y));
}

/**
 * @brief Exercise -10/+10 steppers, zero clamping and map coexistence at
 * 960x540.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused winter session.
 * @return False if steppers, rendered pixels or map selection fail.
 */
[[nodiscard]] bool check_steppers_and_selection(DesktopWindow &view,
                                                SDL_WindowID id,
                                                WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  // Select Reedbank on the map first so we verify HUD clicks preserve it.
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {162.0F, 177.0F}) ||
      view.pump(session) != WindowStep::Running ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 1U) {
    return false;
  }
  const Surface initial = take_frame();
  if (!initial ||
      !verify_value_box(*initial, starting_view, hud.harvest_value, "120",
                        ink_ivory) ||
      !verify_value_box(*initial, starting_view, hud.reserve_value, "10",
                        ink_ivory)) {
    return false;
  }
  // Step Harvest 120 -> 110 -> 100 and Reserve 10 -> 0 -> clamp at 0.
  if (!click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.reserve_minus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 1U) {
    std::cerr << "Stepper edits or selection preservation failed\n";
    return false;
  }
  const Surface stepped = take_frame();
  if (!stepped ||
      !verify_value_box(*stepped, starting_view, hud.harvest_value, "100",
                        ink_ivory) ||
      !verify_value_box(*stepped, starting_view, hud.reserve_value, "0",
                        ink_ivory)) {
    return false;
  }
  // Decrementing Reserve from 0 stays 0 without redraw; +10 restores 10.
  if (!click_rect(id, starting_view, hud.reserve_minus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !expect_no_frame() || !click_rect(id, starting_view, hud.reserve_plus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.reserve_target != std::optional<std::int64_t>{10}) {
    std::cerr << "Zero clamp or +10 stepper failed\n";
    return false;
  }
  return take_frame() != nullptr;
}

/**
 * @brief Verify keyboard digit entry (90, 91), Backspace to missing, explicit
 *        zero recovery, stepping from missing, overflow rejection and Escape.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused winter session (currently harvest=100, res=10).
 * @return False on any keyboard editing, visual or overflow failure.
 */
/**
 * @brief Verify UINT32_MAX digit overflow rejection and Escape unfocusing.
 * @param view Open DesktopWindow with Harvest currently focused.
 * @param id Live SDL window ID.
 * @param session Active paused winter session.
 * @return False if overflow corrupts harvest or Escape fails to clear focus.
 */
[[nodiscard]] bool check_overflow_and_escape(DesktopWindow &view,
                                             SDL_WindowID id,
                                             WinterSession &session) {
  constexpr auto max_u32 =
      static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
  if (game_core::set_winter_harvest(session, max_u32) !=
          game_core::WinterEditStatus::Applied ||
      !push_key(id, SDLK_0) || view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{max_u32} ||
      !expect_no_frame() || !push_key(id, SDLK_ESCAPE) ||
      view.pump(session) != WindowStep::Running ||
      view.focused_control() != WinterControlField::None || !take_frame()) {
    std::cerr << "Overflow guard or Escape unfocus failed\n";
    return false;
  }
  return game_core::set_winter_harvest(session, 120) ==
         game_core::WinterEditStatus::Applied;
}

/**
 * @brief Verify Backspace to missing, stepping from missing and typing 90/91.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused winter session (currently harvest=100, res=10).
 * @return False on any keyboard editing, visual or overflow failure.
 */
[[nodiscard]] bool check_keyboard_and_missing(DesktopWindow &view,
                                              SDL_WindowID id,
                                              WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  if (!click_rect(id, starting_view, hud.harvest_value) ||
      !push_key(id, SDLK_BACKSPACE) || !push_key(id, SDLK_BACKSPACE) ||
      !push_key(id, SDLK_BACKSPACE) ||
      view.pump(session) != WindowStep::Running ||
      view.focused_control() != WinterControlField::Harvest ||
      session.draft.harvest.has_value()) {
    std::cerr << "Clearing Harvest via Backspace failed\n";
    return false;
  }
  const Surface missing_frame = take_frame();
  if (!missing_frame ||
      !verify_value_box(*missing_frame, starting_view, hud.harvest_value,
                        "Missing", ink_missing) ||
      !click_rect(id, starting_view, hud.harvest_plus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest.has_value() || !take_frame() ||
      !click_rect(id, starting_view, hud.harvest_value) ||
      !push_key(id, SDLK_9) || !push_key(id, SDLK_KP_0) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{90}) {
    return false;
  }
  const Surface ninety = take_frame();
  if (!ninety ||
      !verify_value_box(*ninety, starting_view, hud.harvest_value, "90",
                        ink_ivory) ||
      !push_key(id, SDLK_BACKSPACE) || !push_key(id, SDLK_1) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{91}) {
    return false;
  }
  const Surface ninety_one = take_frame();
  return ninety_one &&
         verify_value_box(*ninety_one, starting_view, hud.harvest_value, "91",
                          ink_ivory) &&
         check_overflow_and_escape(view, id, session);
}

/**
 * @brief Verify controls across wide (1440x600) and tall (640x640) resizes.
 * @param view Open DesktopWindow.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @param session Active paused winter session.
 * @return False if resized clicks or rendered digits fail.
 */
[[nodiscard]] bool check_resized_controls(DesktopWindow &view,
                                          SDL_Window *window, SDL_WindowID id,
                                          WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  // Wide 1440x600: step Harvest 120 -> 100 and check rendered "100".
  if (!SDL_SetWindowSize(window, wide_view.width, wide_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{100}) {
    std::cerr << "Wide 1440x600 stepper failed\n";
    return false;
  }
  const Surface wide_frame = take_frame();
  if (!wide_frame || !verify_value_box(*wide_frame, wide_view,
                                       hud.harvest_value, "100", ink_ivory)) {
    return false;
  }
  // Tall 640x640: step Reserve 10 -> 0 and check rendered "0".
  if (!SDL_SetWindowSize(window, tall_view.width, tall_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, tall_view, hud.reserve_minus) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.reserve_target != std::optional<std::int64_t>{0}) {
    std::cerr << "Tall 640x640 stepper failed\n";
    return false;
  }
  const Surface tall_frame = take_frame();
  return tall_frame && verify_value_box(*tall_frame, tall_view,
                                        hud.reserve_value, "0", ink_ivory);
}

/**
 * @brief Verify completed-phase locking and focus/selection clearing on reopen.
 * @param view Open DesktopWindow at tall_view.
 * @param id Live SDL window ID.
 * @param session Active winter session (harvest=100, reserve=0).
 * @return False if completed phase allows edits or reopen keeps stale state.
 */
[[nodiscard]] bool check_completed_and_reopen(DesktopWindow &view,
                                              SDL_WindowID id,
                                              WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  session.phase = WinterPhase::Completed;
  if (!click_rect(id, tall_view, hud.harvest_plus) ||
      !click_rect(id, tall_view, hud.reserve_value) || !push_key(id, SDLK_9) ||
      view.pump(session) != WindowStep::Running ||
      view.focused_control() != WinterControlField::None ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !take_frame()) {
    std::cerr << "Completed phase did not lock winter controls\n";
    return false;
  }
  session.phase = WinterPhase::Paused;
  view.close();
  return view.focused_control() == WinterControlField::None &&
         !view.selected_region().has_value() && SDL_WasInit(0U) == 0U &&
         view.open(starting_view.width, starting_view.height) &&
         view.focused_control() == WinterControlField::None &&
         !view.selected_region().has_value();
}

/**
 * @brief Verify ignored inputs (non-primary, releases, foreign, margins,
 *        minimized, empty 1x1) and completed-phase locking plus reopen clear.
 * @param view Open DesktopWindow at tall_view.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @param session Active winter session (harvest=100, reserve=0).
 * @return False if any ignored or locked input mutates draft or focus.
 */
[[nodiscard]] bool check_ignored_and_completed(DesktopWindow &view,
                                               SDL_Window *window,
                                               SDL_WindowID id,
                                               WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_WindowID other = id == 1U ? 2U : 1U;
  const auto plus_pt = project(tall_view, center_of(hud.harvest_plus).x,
                               center_of(hud.harvest_plus).y);
  if (!click_rect(id, tall_view, hud.reserve_value) ||
      view.pump(session) != WindowStep::Running || !take_frame() ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, plus_pt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, plus_pt) ||
      !push_mouse(other, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  plus_pt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {320.0F, 50.0F}) ||
      !push_key(other, SDLK_5) ||
      !push_window(id, SDL_EVENT_WINDOW_MINIMIZED) || !push_key(id, SDLK_5) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, plus_pt) ||
      view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !expect_no_frame() || !push_window(id, SDL_EVENT_WINDOW_RESTORED) ||
      view.pump(session) != WindowStep::Running || !take_frame()) {
    std::cerr << "Ignored or minimized control check failed\n";
    return false;
  }
  if (!SDL_SetWindowSize(window, 1, 1) || !SDL_SyncWindow(window) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {0.0F, 0.0F}) ||
      !push_key(id, SDLK_5) || view.pump(session) != WindowStep::Running ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !expect_no_frame() ||
      !SDL_SetWindowSize(window, tall_view.width, tall_view.height) ||
      !SDL_SyncWindow(window) || view.pump(session) != WindowStep::Running ||
      !take_frame()) {
    std::cerr << "Empty 1x1 window control check failed\n";
    return false;
  }
  return check_completed_and_reopen(view, id, session);
}

/**
 * @brief Confirm editing controls left the underlying SeasonState untouched.
 * @param actual Session state after all UI events.
 * @param before Pristine baseline copied before the window opened.
 * @return False if date, population, records, queue, history or RNG changed.
 */
[[nodiscard]] bool simulation_unchanged(const SeasonState &actual,
                                        const SeasonState &before) {
  World a_rng = actual.world;
  World b_rng = before.world;
  return actual.world.records.region_count() ==
             before.world.records.region_count() &&
         actual.world.records.civilization_count() ==
             before.world.records.civilization_count() &&
         actual.world.records.settlement_count() ==
             before.world.records.settlement_count() &&
         actual.world.population == before.world.population &&
         actual.world.seed == before.world.seed &&
         actual.world.random_engine == before.world.random_engine &&
         game_core::compare_dates(actual.world.date, before.world.date) ==
             game_core::DateOrder::Same &&
         game_core::next_random(a_rng) == game_core::next_random(b_rng) &&
         actual.pending.size() == before.pending.size() &&
         actual.history.size() == before.history.size() &&
         actual.history.truncated() == before.history.truncated();
}

} // namespace

/**
 * @brief Drive SDL3 winter controls across sizes and check rendered values.
 * @return EXIT_SUCCESS only when every UI and core invariant passes.
 */
int main(int, char **) {
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !expect_no_frame()) {
    std::cerr
        << "Run winter_controls through CTest in its clean scratch directory\n";
    return EXIT_FAILURE;
  }
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session) {
    return EXIT_FAILURE;
  }
  const SeasonState before = session->state;
  {
    DesktopWindow view{};
    if (!view.open(starting_view.width, starting_view.height) ||
        view.focused_control() != WinterControlField::None) {
      return EXIT_FAILURE;
    }
    auto *window = only_window();
    if (window == nullptr || view.pump(*session) != WindowStep::Running ||
        !take_frame()) {
      return EXIT_FAILURE;
    }
    const auto id = SDL_GetWindowID(window);
    if (!check_steppers_and_selection(view, id, *session) ||
        !check_keyboard_and_missing(view, id, *session) ||
        !check_resized_controls(view, window, id, *session) ||
        !check_ignored_and_completed(view, window, id, *session)) {
      return EXIT_FAILURE;
    }
  }
  if (SDL_WasInit(0U) != 0U || !expect_no_frame() ||
      !simulation_unchanged(session->state, before)) {
    std::cerr << "Winter controls verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
