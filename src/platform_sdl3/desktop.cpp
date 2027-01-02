#include "desktop.hpp"
#include "valley_labels.hpp"
#include "valley_view.hpp"

#include "alder_valley.hpp"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

namespace platform_sdl3 {
namespace {

/**
 * @brief Wait for input between updates instead of continuously polling.
 * @param world The original valley, valid throughout the session.
 * @return EXIT_SUCCESS on normal close, EXIT_FAILURE on any SDL error.
 */
[[nodiscard]] int run_window(const game_core::World &world) {
  DesktopWindow window{};
  // Start with the planned 16:9 valley canvas at one window unit per point.
  if (!window.open(valley_width, valley_height)) {
    return EXIT_FAILURE;
  }
  // Draw immediately, then leave the wake-up event queued for the next pump.
  for (;;) {
    switch (window.pump(world)) {
    case WindowStep::Closed:
      return EXIT_SUCCESS;
    case WindowStep::Failed:
      return EXIT_FAILURE;
    case WindowStep::Running:
      if (!SDL_WaitEvent(nullptr)) {
        std::cerr << "SDL_WaitEvent failed: " << SDL_GetError() << '\n';
        return EXIT_FAILURE;
      }
      break;
    }
  }
}

} // namespace

/** @brief Release an open window on normal exit and early returns. */
DesktopWindow::~DesktopWindow() noexcept { close(); }

/** @brief Tear down only the SDL lifetime acquired by this owner. */
void DesktopWindow::close() noexcept {
  if (renderer_ != nullptr) {
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
  }
  if (window_ != nullptr) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  if (owns_sdl_) {
    SDL_Quit();
    owns_sdl_ = false;
  }
  id_ = 0U;
  minimized_ = false;
  redraw_ = false;
}

/**
 * @brief Preserve the SDL error before teardown can replace it.
 * @param operation Failed SDL function.
 * @return False so the caller cannot continue startup or presentation.
 */
bool DesktopWindow::fail(const char *operation) {
  std::cerr << operation << " failed: " << SDL_GetError() << '\n';
  close();
  return false;
}

/**
 * @brief Acquire SDL video, the window and its renderer in order.
 * @param width Positive width in window coordinates.
 * @param height Positive height in window coordinates.
 * @return False on invalid input, conflicting ownership or startup failure.
 */
bool DesktopWindow::open(const int width, const int height) {
  // SDL may substitute a minimum size, so reject invalid requests first.
  if (width <= 0 || height <= 0) {
    std::cerr << "Window dimensions must be positive\n";
    return false;
  }
  // SDL_Quit affects all subsystems. Never adopt someone else's SDL session.
  if (owns_sdl_ || !SDL_IsMainThread() || SDL_WasInit(0U) != 0U) {
    std::cerr
        << "Opening Civ Sim requires exclusive SDL use on the main thread\n";
    return false;
  }
  // Even a failed SDL_Init can allocate process-wide resources.
  owns_sdl_ = true;
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return fail("SDL_Init");
  }
  window_ =
      SDL_CreateWindow("Civ Sim", width, height,
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window_ == nullptr) {
    return fail("SDL_CreateWindow");
  }
  id_ = SDL_GetWindowID(window_);
  if (id_ == 0U) {
    return fail("SDL_GetWindowID");
  }
  renderer_ = SDL_CreateRenderer(window_, nullptr);
  if (renderer_ == nullptr) {
    return fail("SDL_CreateRenderer");
  }
  redraw_ = true;
  return true;
}

/**
 * @brief Publish a complete map at the current drawable size.
 * @param world Starting snapshot shared by the entire drawing pass.
 * @return True after a frame or deferral, false on an SDL error.
 */
bool DesktopWindow::present(const game_core::World &world) {
  int width{0};
  int height{0};
  if (!SDL_GetRenderOutputSize(renderer_, &width, &height)) {
    return fail("SDL_GetRenderOutputSize");
  }
  // Leave the redraw pending until a drawable exists again.
  if (width <= 0 || height <= 0) {
    return true;
  }
  // Fill the letterbox margins with the same blue as the map border.
  if (!SDL_SetRenderDrawColor(renderer_, 0x17, 0x37, 0x55, SDL_ALPHA_OPAQUE)) {
    return fail("SDL_SetRenderDrawColor");
  }
  if (!SDL_RenderClear(renderer_)) {
    return fail("SDL_RenderClear");
  }
  if (!draw_valley(*renderer_, world)) {
    return fail("draw_valley");
  }
  if (!draw_labels(*renderer_, world, std::nullopt)) {
    return fail("draw_labels");
  }
  if (!SDL_RenderPresent(renderer_)) {
    return fail("SDL_RenderPresent");
  }
  redraw_ = false;
  return true;
}

/**
 * @brief Coalesce exposure and resize events into a single redraw.
 * @param world Read-only snapshot for the valley drawing pass.
 * @return Running while open, Closed on quit, or Failed on misuse or SDL error.
 */
WindowStep DesktopWindow::pump(const game_core::World &world) {
  if (renderer_ == nullptr || !SDL_IsMainThread()) {
    std::cerr << "Window pump requires an open window on the main thread\n";
    return WindowStep::Failed;
  }
  // A batch of 64 absorbs resize bursts while bounding work before a frame.
  constexpr int event_limit{64};
  SDL_Event event{};
  for (int i = 0; i < event_limit && SDL_PollEvent(&event); ++i) {
    if (event.type == SDL_EVENT_QUIT) {
      close();
      return WindowStep::Closed;
    }
    // Only read the window member for window events addressed to this view.
    if (event.type < SDL_EVENT_WINDOW_FIRST ||
        event.type > SDL_EVENT_WINDOW_LAST || event.window.windowID != id_) {
      continue;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      close();
      return WindowStep::Closed;
    }
    if (event.type == SDL_EVENT_WINDOW_MINIMIZED) {
      minimized_ = true;
    } else if (event.type == SDL_EVENT_WINDOW_RESTORED ||
               event.type == SDL_EVENT_WINDOW_MAXIMIZED) {
      minimized_ = false;
      redraw_ = true;
    } else if (event.type == SDL_EVENT_WINDOW_RESIZED ||
               event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
               event.type == SDL_EVENT_WINDOW_EXPOSED) {
      redraw_ = true;
    }
  }
  if (redraw_ && !minimized_ && !present(world)) {
    return WindowStep::Failed;
  }
  return WindowStep::Running;
}

/**
 * @brief Validate startup once and enter the game unless checking readiness.
 * @param argc Argument count including the program name.
 * @param argv Program name and an optional --check-runtime switch.
 * @return EXIT_FAILURE on error, EXIT_SUCCESS on readiness or normal close.
 */
int run_desktop(const int argc, char **argv) {
  // Reject misspelled switches before they can open an interactive window.
  if (argv == nullptr || argc < 1 || argc > 2 || argv[0] == nullptr ||
      (argc == 2 && (argv[1] == nullptr ||
                     std::string_view{argv[1]} != "--check-runtime"))) {
    std::cerr << "Usage: civ_sim [--check-runtime]\n";
    return EXIT_FAILURE;
  }

  // The desktop targets SDL's version 3 ABI. Check the loaded library because
  // the installed DLL can differ from the headers used to build the game.
  const int version = SDL_GetVersion();
  const int major = SDL_VERSIONNUM_MAJOR(version);
  if (major != 3) {
    std::cerr << "Expected SDL3 runtime, got version " << version << '\n';
    return EXIT_FAILURE;
  }

  const auto valley = game_core::make_alder_valley(game_core::World{}.seed);
  if (!valley) {
    std::cerr << "Failed to initialize Alder Valley\n";
    return EXIT_FAILURE;
  }
  if (argc == 1) {
    return run_window(valley->world);
  }
  std::cout << "SDL " << major << '.' << SDL_VERSIONNUM_MINOR(version) << '.'
            << SDL_VERSIONNUM_MICRO(version)
            << ", Alder Valley ready with seed " << valley->world.seed << '\n';
  return EXIT_SUCCESS;
}

} // namespace platform_sdl3
