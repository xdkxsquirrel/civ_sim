#include "alder_valley.hpp"
#include "desktop.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace {

using game_core::World;
using platform_sdl3::DesktopWindow;
using platform_sdl3::WindowStep;

static_assert(!std::is_copy_constructible_v<DesktopWindow>);
static_assert(!std::is_move_constructible_v<DesktopWindow>);

// A small 16:9 window keeps each saved frame inexpensive. Narrow it to 4:3
// so a resize cannot pass by returning the original drawable dimensions.
constexpr int width{320};
constexpr int height{180};
constexpr int narrow{240};

/**
 * @brief Verify actual presentations from the SDL dummy driver.
 * @param expected_width Expected frame width, or zero for no presentation.
 * @return False for missing, extra, unreadable or incorrectly cleared frames.
 */
[[nodiscard]] bool frames(const int expected_width) {
  int count{0};
  auto **files = SDL_GlobDirectory(".", "SDL_window*.bmp", 0U, &count);
  const int expected_count = expected_width == 0 ? 0 : 1;
  if (files == nullptr || count != expected_count) {
    std::cerr << "Expected " << expected_count << " frames, got " << count
              << " in the test directory\n";
    SDL_free(files);
    return false;
  }
  // The test starts in an empty, dedicated directory. Consume each new frame
  // so the next check can distinguish a redraw from the previous presentation.
  if (count == 1) {
    SDL_Surface *frame = SDL_LoadBMP(files[0]);
    Uint8 red{0U};
    Uint8 green{0U};
    Uint8 blue{0U};
    // Check the blue border and Reedbank's clay roof on the presented image.
    // Narrowing to 240 centers the 135-pixel map between letterbox bars.
    const int roof_x = expected_width == width ? 54 : 40;
    const int roof_y = expected_width == width ? 55 : 64;
    // The first ivory pixel of Reedbank's R moves with its compact plaque.
    const int name_x = expected_width == width ? 30 : 17;
    const int name_y = expected_width == width ? 81 : 82;
    const bool correct = frame != nullptr && frame->w == expected_width &&
                         frame->h == height &&
                         SDL_ReadSurfacePixel(frame, frame->w - 1, frame->h - 1,
                                              &red, &green, &blue, nullptr) &&
                         red == 0x17 && green == 0x37 && blue == 0x55 &&
                         SDL_ReadSurfacePixel(frame, roof_x, roof_y, &red,
                                              &green, &blue, nullptr) &&
                         red == 0xff && green == 0x84 && blue == 0x58 &&
                         SDL_ReadSurfacePixel(frame, name_x, name_y, &red,
                                              &green, &blue, nullptr) &&
                         red == 0xff && green == 0xf1 && blue == 0xcb;
    SDL_DestroySurface(frame);
    if (!SDL_RemovePath(files[0]) || !correct) {
      std::cerr << "Invalid or unremovable frame " << files[0] << '\n';
      SDL_free(files);
      return false;
    }
  }
  SDL_free(files);
  return true;
}

/**
 * @brief Resolve the sole window through SDL, independent of adapter fields.
 * @return A borrowed window, or null on missing, duplicate or invalid output.
 */
[[nodiscard]] SDL_Window *only_window() {
  int count{0};
  auto **windows = SDL_GetWindows(&count);
  SDL_Window *window = windows != nullptr && count == 1 ? windows[0] : nullptr;
  SDL_free(windows);
  if (window == nullptr ||
      (SDL_GetWindowFlags(window) & SDL_WINDOW_RESIZABLE) == 0U ||
      SDL_strcmp(SDL_GetWindowTitle(window), "Civ Sim") != 0) {
    return nullptr;
  }
  return window;
}

/**
 * @brief Verify the real window and renderer agree on drawable pixels.
 * @param window Borrowed dummy window.
 * @param expected_width Expected width at the dummy driver's unit scale.
 * @return False if either query fails or the dimensions disagree.
 */
[[nodiscard]] bool drawable(SDL_Window *window, const int expected_width) {
  auto *renderer = SDL_GetRenderer(window);
  int w{0};
  int h{0};
  int pixels_w{0};
  int pixels_h{0};
  return renderer != nullptr && SDL_GetWindowSizeInPixels(window, &w, &h) &&
         SDL_GetRenderOutputSize(renderer, &pixels_w, &pixels_h) &&
         w == expected_width && h == height && pixels_w == w && pixels_h == h;
}

/**
 * @brief Send a window event through the real SDL queue.
 * @param id Destination window ID.
 * @param type Window event to enqueue.
 * @return False if SDL rejects the event.
 */
[[nodiscard]] bool post(const SDL_WindowID id, const SDL_EventType type) {
  SDL_Event event{};
  event.window.type = type;
  event.window.windowID = id;
  return SDL_PushEvent(&event);
}

/**
 * @brief Exercise resizing and redraw suppression with a real renderer.
 * @param view Open desktop adapter.
 * @param window Its borrowed SDL window.
 * @param world Starting valley to keep unchanged.
 * @return False if the wrong frame is presented or the pump stops early.
 */
[[nodiscard]] bool check_redraw(DesktopWindow &view, SDL_Window *window,
                                const World &world) {
  const auto id = SDL_GetWindowID(window);
  if (id == 0U || view.pump(world) != WindowStep::Running ||
      !drawable(window, width) || !frames(width)) {
    std::cerr << "Initial frame failed\n";
    return false;
  }
  // The dummy driver generates real resize events synchronously.
  if (!SDL_SetWindowSize(window, narrow, height) || !SDL_SyncWindow(window) ||
      view.pump(world) != WindowStep::Running || !drawable(window, narrow) ||
      !frames(narrow)) {
    std::cerr << "Resized frame failed\n";
    return false;
  }
  // Dummy video has no window manager. Queue the events one would send.
  if (!post(id, SDL_EVENT_WINDOW_MINIMIZED) ||
      !post(id, SDL_EVENT_WINDOW_EXPOSED) ||
      view.pump(world) != WindowStep::Running || !frames(0) ||
      !post(id, SDL_EVENT_WINDOW_RESTORED) ||
      view.pump(world) != WindowStep::Running || !frames(narrow)) {
    std::cerr << "Minimize or restore failed\n";
    return false;
  }
  // Exposure bursts coalesce and an idle pump must leave the display alone.
  return post(id, SDL_EVENT_WINDOW_EXPOSED) &&
         post(id, SDL_EVENT_WINDOW_EXPOSED) &&
         view.pump(world) == WindowStep::Running && frames(narrow) &&
         view.pump(world) == WindowStep::Running && frames(0);
}

/**
 * @brief Separate window-specific closure from global quit on a fresh open.
 * @param world Starting valley shared by both sessions.
 * @return False for an unexpected step, residual resources or late frame.
 */
[[nodiscard]] bool check_sessions(const World &world) {
  DesktopWindow view{};
  if (!view.open(width, height)) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr || !check_redraw(view, window, world)) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  // Pick a different, nonzero ID without overflowing the live ID.
  const SDL_WindowID other = id == 1U ? 2U : 1U;
  if (!post(other, SDL_EVENT_WINDOW_CLOSE_REQUESTED) ||
      view.pump(world) != WindowStep::Running || !frames(0)) {
    std::cerr << "Foreign window interrupted the session\n";
    return false;
  }
  // Fill one 64-event batch. The exposure and close must wait for the next
  // pump, where close takes precedence over the requested redraw.
  SDL_Event queued{};
  queued.user.type = SDL_EVENT_USER;
  for (int i = 0; i < 64; ++i) {
    if (!SDL_PushEvent(&queued)) {
      return false;
    }
  }
  if (!post(id, SDL_EVENT_WINDOW_EXPOSED) ||
      !post(id, SDL_EVENT_WINDOW_CLOSE_REQUESTED) ||
      view.pump(world) != WindowStep::Running || !frames(0) ||
      !SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED) ||
      view.pump(world) != WindowStep::Closed || SDL_WasInit(0U) != 0U ||
      !frames(0)) {
    std::cerr << "Window-specific close failed\n";
    return false;
  }
  view.close();
  view.close();
  // Global quit must take precedence even over the first pending frame.
  SDL_Event quit{};
  quit.quit.type = SDL_EVENT_QUIT;
  return view.open(width, height) && only_window() != nullptr &&
         SDL_PushEvent(&quit) && view.pump(world) == WindowStep::Closed &&
         SDL_WasInit(0U) == 0U && frames(0);
}

/**
 * @brief Reject unavailable drivers and verify cleanup before retry.
 * @param hint SDL video or renderer hint to override for one startup.
 * @param operation SDL operation expected to fail.
 * @return False if the wrong step fails or a clean retry cannot open.
 */
[[nodiscard]] bool check_driver(const char *hint,
                                const std::string &operation) {
  DesktopWindow view{};
  if (!SDL_SetHintWithPriority(hint, "unavailable", SDL_HINT_OVERRIDE)) {
    return false;
  }
  // Check the failing operation and require a driver diagnostic before cleanup.
  std::ostringstream message{};
  auto *previous = std::cerr.rdbuf(message.rdbuf());
  const bool opened = view.open(width, height);
  std::cerr.rdbuf(previous);
  const auto prefix = operation + " failed: ";
  const auto text = message.str();
  if (opened || text.find(prefix) != 0U ||
      text.find_first_not_of(" \r\n", prefix.size()) == std::string::npos ||
      SDL_WasInit(0U) != 0U) {
    std::cerr << "Expected " << operation << " failure, got " << text << '\n';
    return false;
  }
  // SDL_Quit clears the failed session's override, restoring CTest's drivers.
  return view.open(width, height) && only_window() != nullptr;
}

/**
 * @brief Exercise the unopened state, size limits and both driver failures.
 * @param world Read-only snapshot for the invalid pump.
 * @return False for unexpected success or residual SDL state.
 */
[[nodiscard]] bool check_failures(const World &world) {
  DesktopWindow view{};
  if (view.pump(world) != WindowStep::Failed || view.open(0, height) ||
      view.open(width, 0) || view.open(-1, height) || view.open(width, -1) ||
      SDL_WasInit(0U) != 0U) {
    return false;
  }
  // The second failure happens only after SDL video and a window exist.
  if (!check_driver(SDL_HINT_VIDEO_DRIVER, "SDL_Init") ||
      SDL_WasInit(0U) != 0U ||
      !check_driver(SDL_HINT_RENDER_DRIVER, "SDL_CreateRenderer") ||
      SDL_WasInit(0U) != 0U) {
    return false;
  }
  // One unit is the smallest positive extent. Reopening must not replace it.
  return view.open(1, 1) && !view.open(width, height) &&
         only_window() != nullptr;
}

/**
 * @brief Compare the simulation with its pre-window copy.
 * @param world Live valley after handling events.
 * @param before Untouched baseline.
 * @return False if the calendar, people, towns or random stream changed.
 */
[[nodiscard]] bool unchanged(const World &world, const World &before) {
  // Resolve each founding town and the vacant ford by their stable keys.
  for (const auto &site : game_core::alder_valley::locations) {
    const auto town = world.records.settlement_in(site.region);
    const auto original = before.records.settlement_in(site.region);
    if (!world.records.region(site.region) ||
        town.has_value() != original.has_value() ||
        (town && (town->owner.value != original->owner.value ||
                  town->id.value != original->id.value))) {
      return false;
    }
  }
  return world.records.civilization_count() ==
             before.records.civilization_count() &&
         world.population == before.population && world.seed == before.seed &&
         world.random_engine == before.random_engine &&
         game_core::compare_dates(world.date, before.date) ==
             game_core::DateOrder::Same;
}

} // namespace

/**
 * @brief Run the isolated SDL lifecycle checks even in Release builds.
 * @return EXIT_SUCCESS on all checks, EXIT_FAILURE with context otherwise.
 */
int main(int, char **) {
  // Refuse to use a live display or consume pre-existing frame files.
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !frames(0)) {
    std::cerr << "Run window_lifecycle through CTest in its clean scratch "
                 "directory\n";
    return EXIT_FAILURE;
  }
  const auto valley = game_core::make_alder_valley(World{}.seed);
  if (!valley) {
    std::cerr << "Valley setup failed\n";
    return EXIT_FAILURE;
  }
  const World before = valley->world;
  if (!check_failures(valley->world) || SDL_WasInit(0U) != 0U ||
      !check_sessions(valley->world) || !unchanged(valley->world, before)) {
    std::cerr << "Window lifecycle failed: " << SDL_GetError() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
