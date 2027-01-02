#include "alder_valley.hpp"
#include "desktop.hpp"
#include "valley_view.hpp"
#include "winter_hud.hpp"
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

using game_core::EventKind;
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

// Independently pinned HUD and map colors matching winter_hud.cpp and map art.
constexpr Uint32 ink_muted{0x9cb3c2};
constexpr Uint32 ink_missing{0xf2a77b};
constexpr Uint32 highlight_gold{0xffd549};
constexpr Uint32 reedbank_roof{0xff8458};
constexpr Uint32 run_fill_active{0x173c2c};
constexpr Uint32 run_fill_done{0x1e3547};
// Exact 5x7 dot counts: "Fix missing input" = 173 dots, "DONE" = 67 dots.
constexpr int error_text_dots{173};
constexpr int done_badge_dots{67};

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
 * @brief Verify Run Winter button fill, optional inline error pixels, zero
 *        highlight gold inside the HUD bar and unobstructed Reedbank roof.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param expect_completed True after winter completion (muted button + DONE).
 * @param expect_error True when "Fix missing input" should be rendered.
 * @return False on any visual mismatch.
 */
[[nodiscard]] bool verify_run_hud(SDL_Surface &image, LayoutView view,
                                  bool expect_completed, bool expect_error) {
  if (image.w != view.width || image.h != view.height) {
    return false;
  }
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_FRect error_strip{hud.run_button.x - 1.0F, hud.bar.y + 3.0F, 206.0F,
                              16.0F};
  const SDL_FRect btn_inner{hud.run_button.x + 3.0F, hud.run_button.y + 3.0F,
                            hud.run_button.w - 6.0F, hud.run_button.h - 6.0F};
  const auto err_px =
      count_color_in_rect(image, view, error_strip, ink_missing);
  const auto btn_fill =
      count_color_in_rect(image, view, btn_inner,
                          expect_completed ? run_fill_done : run_fill_active);
  const auto hud_gold =
      count_color_in_rect(image, view, hud.bar, highlight_gold);
  if (!err_px || !btn_fill || !hud_gold || *hud_gold != 0 || *btn_fill <= 0) {
    std::cerr << "Run HUD fill or highlight-gold check failed\n";
    return false;
  }
  // At 960x540 (dot = 2 logical units), each lit dot covers 4 output pixels.
  if (expect_error) {
    const int min_err =
        view.width == 960 ? error_text_dots * 4 : error_text_dots;
    if ((view.width == 960 && *err_px != min_err) ||
        (view.width != 960 && *err_px < min_err)) {
      std::cerr << "Expected inline error pixels, got " << *err_px << '\n';
      return false;
    }
  } else if (*err_px != 0) {
    std::cerr << "Expected 0 error pixels, got " << *err_px << '\n';
    return false;
  }
  if (expect_completed && view.width == 960) {
    const SDL_FRect badge_inner{
        hud.status_badge.x + 3.0F, hud.status_badge.y + 3.0F,
        hud.status_badge.w - 6.0F, hud.status_badge.h - 6.0F};
    const auto done_px =
        count_color_in_rect(image, view, badge_inner, ink_muted);
    if (!done_px || *done_px != done_badge_dots * 4) {
      std::cerr << "Expected DONE badge pixels, got "
                << (done_px ? *done_px : -1) << '\n';
      return false;
    }
  }
  const auto roof = project(view, 162.0F, 165.0F);
  return read_pixel(image, static_cast<int>(roof.x),
                    static_cast<int>(roof.y)) == reedbank_roof;
}

/**
 * @brief Verify missing-reserve submission shows inline HUD error while Paused,
 *        recovers after typing 0, runs Run C and preserves Ironfell selection.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused winter session.
 * @return False if error display, recovery, Run C ledger or selection fails.
 */
[[nodiscard]] bool check_error_and_run_c(DesktopWindow &view, SDL_WindowID id,
                                         WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  // Select Ironfell (region 3) first so we verify Run Winter preserves it.
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {794.0F, 147.0F}) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.reserve_value) ||
      !push_key(id, SDLK_BACKSPACE) || !push_key(id, SDLK_BACKSPACE) ||
      view.pump(session) != WindowStep::Running ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 3U || view.has_input_error() ||
      !take_frame()) {
    return false;
  }
  // Clicking Run Winter with missing reserve stays Paused and shows error.
  if (!click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Paused || session.ledger.has_value() ||
      session.state.history.size() != 0U || !view.has_input_error() ||
      view.focused_control() != WinterControlField::None ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 3U) {
    std::cerr << "Invalid-submit HUD error state failed\n";
    return false;
  }
  const Surface err_frame = take_frame();
  if (!err_frame || !verify_run_hud(*err_frame, starting_view, false, true) ||
      !click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running || !expect_no_frame()) {
    return false;
  }
  // Typing explicit 0 clears the error banner and enables Run C (20/10).
  if (!click_rect(id, starting_view, hud.reserve_value) ||
      !push_key(id, SDLK_0) || view.pump(session) != WindowStep::Running ||
      view.has_input_error() ||
      session.draft.reserve_target != std::optional<std::int64_t>{0}) {
    std::cerr << "Typing 0 failed to clear HUD error\n";
    return false;
  }
  const Surface cleared = take_frame();
  if (!cleared || !verify_run_hud(*cleared, starting_view, false, false) ||
      !click_rect(id, starting_view, hud.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed || !session.ledger ||
      session.ledger->delivered != 20U ||
      session.ledger->ironfell_shortfall != 10U ||
      game_core::compare_dates(session.state.world.date,
                               WorldDate{1U, Season::Summer}) !=
          game_core::DateOrder::Same ||
      session.state.history.size() != 1U || view.has_input_error() ||
      view.focused_control() != WinterControlField::None ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 3U) {
    std::cerr << "Run C execution or Ironfell selection check failed\n";
    return false;
  }
  const Surface done_frame = take_frame();
  return done_frame && verify_run_hud(*done_frame, starting_view, true, false);
}

/**
 * @brief Confirm pressing Run Winter twice does not re-run and Harvest/Reserve
 *        controls remain locked after completion.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Completed Run C session (harvest=100, reserve=0).
 * @return False if a second click or control edit mutates or redraws.
 */
[[nodiscard]] bool check_idempotent_and_locked(DesktopWindow &view,
                                               SDL_WindowID id,
                                               WinterSession &session) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  if (!click_rect(id, starting_view, hud.run_button) ||
      !click_rect(id, starting_view, hud.harvest_plus) ||
      !click_rect(id, starting_view, hud.harvest_minus) ||
      !click_rect(id, starting_view, hud.harvest_value) ||
      !click_rect(id, starting_view, hud.reserve_plus) ||
      !click_rect(id, starting_view, hud.reserve_value) ||
      !push_key(id, SDLK_9) || !push_key(id, SDLK_BACKSPACE) ||
      view.pump(session) != WindowStep::Running || !expect_no_frame() ||
      session.phase != WinterPhase::Completed ||
      game_core::compare_dates(session.state.world.date,
                               WorldDate{1U, Season::Summer}) !=
          game_core::DateOrder::Same ||
      session.state.history.size() != 1U ||
      session.draft.harvest != std::optional<std::int64_t>{100} ||
      session.draft.reserve_target != std::optional<std::int64_t>{0} ||
      !session.ledger || session.ledger->delivered != 20U ||
      view.focused_control() != WinterControlField::None ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != 3U) {
    std::cerr << "Completed Run Winter idempotency or lock check failed\n";
    return false;
  }
  return true;
}

/**
 * @brief Verify Run Winter across wide 1440x600 (Run B) and tall 640x640
 *        (missing harvest, stepper error clear, and Run A).
 * @param view Open DesktopWindow.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @return False if resized Run Winter clicks, error clear or ledgers fail.
 */
[[nodiscard]] bool check_resized_runs(DesktopWindow &view, SDL_Window *window,
                                      SDL_WindowID id) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  auto wide_s = game_core::make_winter_session(World{}.seed);
  if (!wide_s ||
      !SDL_SetWindowSize(window, wide_view.width, wide_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.run_button) ||
      view.pump(*wide_s) != WindowStep::Running ||
      wide_s->phase != WinterPhase::Completed || !wide_s->ledger ||
      wide_s->ledger->delivered != 10U ||
      wide_s->ledger->ironfell_shortfall != 20U) {
    std::cerr << "Wide 1440x600 Run B click failed\n";
    return false;
  }
  const Surface wide_frame = take_frame();
  if (!wide_frame || !verify_run_hud(*wide_frame, wide_view, true, false) ||
      !click_rect(id, wide_view, hud.run_button) ||
      view.pump(*wide_s) != WindowStep::Running || !expect_no_frame()) {
    return false;
  }
  auto tall_s = game_core::make_winter_session(World{}.seed);
  if (!tall_s ||
      !SDL_SetWindowSize(window, tall_view.width, tall_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, tall_view, hud.harvest_value) ||
      !push_key(id, SDLK_BACKSPACE) || !push_key(id, SDLK_BACKSPACE) ||
      !push_key(id, SDLK_BACKSPACE) ||
      !click_rect(id, tall_view, hud.run_button) ||
      view.pump(*tall_s) != WindowStep::Running ||
      tall_s->phase != WinterPhase::Paused || !view.has_input_error()) {
    std::cerr << "Tall 640x640 missing-harvest submit failed\n";
    return false;
  }
  const Surface tall_err = take_frame();
  if (!tall_err || !verify_run_hud(*tall_err, tall_view, false, true) ||
      !click_rect(id, tall_view, hud.reserve_minus) ||
      view.pump(*tall_s) != WindowStep::Running || view.has_input_error() ||
      !take_frame() || !click_rect(id, tall_view, hud.harvest_value) ||
      !push_key(id, SDLK_1) || !push_key(id, SDLK_2) || !push_key(id, SDLK_0) ||
      !click_rect(id, tall_view, hud.reserve_plus) ||
      !click_rect(id, tall_view, hud.run_button) ||
      view.pump(*tall_s) != WindowStep::Running ||
      tall_s->phase != WinterPhase::Completed || !tall_s->ledger ||
      tall_s->ledger->delivered != 30U ||
      tall_s->ledger->ironfell_shortfall != 0U) {
    std::cerr << "Tall 640x640 stepper recovery or Run A click failed\n";
    return false;
  }
  const Surface tall_done = take_frame();
  return tall_done && verify_run_hud(*tall_done, tall_view, true, false);
}

/**
 * @brief Verify non-primary, release, foreign, margin, minimized and 1x1 clicks
 *        on Run Winter are ignored without running the session.
 * @param view Open DesktopWindow at tall_view.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @return False if any ignored input triggers execution.
 */
[[nodiscard]] bool check_ignored_run_clicks(DesktopWindow &view,
                                            SDL_Window *window,
                                            SDL_WindowID id) {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session) {
    return false;
  }
  const auto &hud = platform_sdl3::winter_hud_layout;
  const SDL_WindowID other = id == 1U ? 2U : 1U;
  const auto run_pt = project(tall_view, center_of(hud.run_button).x,
                              center_of(hud.run_button).y);
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, run_pt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, run_pt) ||
      !push_mouse(other, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  run_pt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  {320.0F, 50.0F}) ||
      !push_window(id, SDL_EVENT_WINDOW_MINIMIZED) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, run_pt) ||
      view.pump(*session) != WindowStep::Running ||
      session->phase != WinterPhase::Paused || session->ledger.has_value() ||
      !expect_no_frame() || !push_window(id, SDL_EVENT_WINDOW_RESTORED) ||
      view.pump(*session) != WindowStep::Running || !take_frame()) {
    std::cerr << "Ignored or minimized Run Winter check failed\n";
    return false;
  }
  return SDL_SetWindowSize(window, 1, 1) && SDL_SyncWindow(window) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                    {0.0F, 0.0F}) &&
         view.pump(*session) == WindowStep::Running &&
         session->phase == WinterPhase::Paused &&
         !session->ledger.has_value() && expect_no_frame();
}

/**
 * @brief Verify SeasonFailed surfaces through WindowStep::Failed with zero
 *        partial commit.
 * @param view Open DesktopWindow.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @return False if a broken session fails to report Failed or mutates state.
 */
[[nodiscard]] bool check_season_failed(DesktopWindow &view, SDL_Window *window,
                                       SDL_WindowID id) {
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session ||
      !SDL_SetWindowSize(window, starting_view.width, starting_view.height) ||
      !SDL_SyncWindow(window) || view.pump(*session) != WindowStep::Running ||
      !take_frame()) {
    return false;
  }
  session->state.world.date = WorldDate{0U, Season::Spring};
  if (!click_rect(id, starting_view,
                  platform_sdl3::winter_hud_layout.run_button) ||
      view.pump(*session) != WindowStep::Failed ||
      session->phase != WinterPhase::Paused ||
      session->committed_inputs.has_value() || session->ledger.has_value() ||
      session->state.history.size() != 0U ||
      session->state.world.date.year != 0U || view.has_input_error() ||
      !expect_no_frame()) {
    std::cerr << "SeasonFailed WindowStep::Failed reporting check failed\n";
    return false;
  }
  return true;
}

} // namespace

/**
 * @brief Drive SDL3 Run Winter clicks across sizes, error recovery and failure.
 * @return EXIT_SUCCESS only when every UI and core contract passes.
 */
int main(int, char **) {
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !expect_no_frame()) {
    std::cerr << "Run winter_run_button through CTest in its clean scratch "
                 "directory\n";
    return EXIT_FAILURE;
  }
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session) {
    return EXIT_FAILURE;
  }
  {
    DesktopWindow view{};
    if (!view.open(starting_view.width, starting_view.height) ||
        view.has_input_error()) {
      return EXIT_FAILURE;
    }
    auto *window = only_window();
    if (window == nullptr || view.pump(*session) != WindowStep::Running ||
        !take_frame()) {
      return EXIT_FAILURE;
    }
    const auto id = SDL_GetWindowID(window);
    if (!check_error_and_run_c(view, id, *session) ||
        !check_idempotent_and_locked(view, id, *session) ||
        !check_resized_runs(view, window, id) ||
        !check_ignored_run_clicks(view, window, id) ||
        !check_season_failed(view, window, id)) {
      return EXIT_FAILURE;
    }
  }
  if (SDL_WasInit(0U) != 0U || !expect_no_frame()) {
    std::cerr << "Winter run button cleanup verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
