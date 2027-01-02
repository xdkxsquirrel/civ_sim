#include "desktop.hpp"
#include "valley_labels.hpp"
#include "valley_view.hpp"
#include "winter_results.hpp"

#include "alder_valley.hpp"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

namespace platform_sdl3 {
namespace {

/**
 * @brief Wait for input between updates instead of continuously polling.
 * @param session Playable Alder Valley winter session.
 * @return EXIT_SUCCESS on normal close, EXIT_FAILURE on any SDL error.
 */
[[nodiscard]] int run_window(game_core::WinterSession &session) {
  DesktopWindow window{};
  // Start with the planned 16:9 valley canvas at one window unit per point.
  if (!window.open(valley_width, valley_height)) {
    return EXIT_FAILURE;
  }
  // Draw immediately, then leave the wake-up event queued for the next pump.
  for (;;) {
    switch (window.pump(session)) {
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

/**
 * @brief Test logical coordinates against the immutable marker rectangles.
 * @param logical_x Horizontal position in the 960-by-540 logical valley.
 * @param logical_y Vertical position in the 960-by-540 logical valley.
 * @return The matched site's typed RegionId, or no value on miss or invalid
 *         coordinates.
 */
std::optional<game_core::RegionId>
pick_location(const float logical_x, const float logical_y) noexcept {
  // Reject non-finite values and clicks outside the half-open logical map.
  if (!std::isfinite(logical_x) || !std::isfinite(logical_y) ||
      logical_x < 0.0F || logical_x >= static_cast<float>(valley_width) ||
      logical_y < 0.0F || logical_y >= static_cast<float>(valley_height)) {
    return std::nullopt;
  }
  // Match half-open marker bounds [left, right) x [top, bottom) without
  // rounding so adjacent edges stay exact.
  for (const auto &marker : valley_layout) {
    const auto &bounds = marker.bounds;
    if (logical_x >= bounds.x && logical_x < bounds.x + bounds.w &&
        logical_y >= bounds.y && logical_y < bounds.y + bounds.h) {
      return marker.region;
    }
  }
  return std::nullopt;
}

void detail::set_coordinate_mapper(DesktopWindow &window,
                                   const WindowToLogicalFn mapper) noexcept {
  // Always keep a non-null converter; nullptr restores SDL's production call.
  window.coordinate_mapper_ =
      mapper != nullptr ? mapper : &SDL_RenderCoordinatesFromWindow;
}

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
  selected_.reset();
  focused_ = WinterControlField::None;
  minimized_ = false;
  redraw_ = false;
  input_error_ = false;
}

/** @brief Return the site currently selected in this window, if any. */
std::optional<game_core::RegionId>
DesktopWindow::selected_region() const noexcept {
  return selected_;
}

/** @brief Return the winter HUD control box currently focused, if any. */
WinterControlField DesktopWindow::focused_control() const noexcept {
  return focused_;
}

/** @brief Return whether the winter HUD currently displays an input error. */
bool DesktopWindow::has_input_error() const noexcept { return input_error_; }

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
  // Establish the letterboxed valley presentation before any click arrives so
  // coordinate conversion uses the live layout even prior to the first frame.
  if (!SDL_SetRenderLogicalPresentation(renderer_, valley_width, valley_height,
                                        SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
    return fail("SDL_SetRenderLogicalPresentation");
  }
  selected_.reset();
  focused_ = WinterControlField::None;
  input_error_ = false;
  redraw_ = true;
  return true;
}

/**
 * @brief Confirm the window is visible, non-empty and using valley
 * presentation.
 * @return Mapped when safe to convert coordinates, Ignored when minimized or
 *         empty, or Failed on an SDL query or mismatched logical presentation.
 */
DesktopWindow::ClickMapStatus DesktopWindow::check_click_surface() const {
  // Ignore clicks while the window is minimized.
  if (minimized_ ||
      (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) != 0U) {
    return ClickMapStatus::Ignored;
  }
  int window_w{0};
  int window_h{0};
  int output_w{0};
  int output_h{0};
  if (!SDL_GetWindowSize(window_, &window_w, &window_h) ||
      !SDL_GetRenderOutputSize(renderer_, &output_w, &output_h)) {
    std::cerr << "Window or output size query failed: " << SDL_GetError()
              << '\n';
    return ClickMapStatus::Failed;
  }
  int logical_w{0};
  int logical_h{0};
  SDL_RendererLogicalPresentation mode{SDL_LOGICAL_PRESENTATION_DISABLED};
  if (!SDL_GetRenderLogicalPresentation(renderer_, &logical_w, &logical_h,
                                        &mode)) {
    std::cerr << "SDL_GetRenderLogicalPresentation failed: " << SDL_GetError()
              << '\n';
    return ClickMapStatus::Failed;
  }
  // Refuse to interpret clicks if the renderer is no longer in valley space.
  if (mode != SDL_LOGICAL_PRESENTATION_LETTERBOX || logical_w != valley_width ||
      logical_h != valley_height) {
    SDL_SetError("Renderer logical presentation does not match Alder Valley");
    std::cerr << "Click coordinate conversion failed: " << SDL_GetError()
              << '\n';
    return ClickMapStatus::Failed;
  }
  SDL_FRect map_rect{};
  if (!SDL_GetRenderLogicalPresentationRect(renderer_, &map_rect)) {
    std::cerr << "SDL_GetRenderLogicalPresentationRect failed: "
              << SDL_GetError() << '\n';
    return ClickMapStatus::Failed;
  }
  // Ignore empty windows or tiny windows whose letterboxed map collapses to 0.
  if (window_w <= 0 || window_h <= 0 || output_w <= 0 || output_h <= 0 ||
      map_rect.w <= 0.0F || map_rect.h <= 0.0F) {
    return ClickMapStatus::Ignored;
  }
  return ClickMapStatus::Mapped;
}

/**
 * @brief Convert one primary click into the logical valley space via SDL.
 * @param window_x Horizontal click position in window coordinates.
 * @param window_y Vertical click position in window coordinates.
 * @param logical_x Receives the logical X coordinate on Mapped.
 * @param logical_y Receives the logical Y coordinate on Mapped.
 * @return Mapped inside the valley, Ignored for margins or minimized/empty
 *         windows, or Failed on a renderer or conversion error.
 */
DesktopWindow::ClickMapStatus
DesktopWindow::map_click_to_logical(const float window_x, const float window_y,
                                    float &logical_x, float &logical_y) const {
  const ClickMapStatus surface = check_click_surface();
  if (surface != ClickMapStatus::Mapped) {
    return surface;
  }
  // Convert window coordinates to logical map coordinates exactly once,
  // respecting current pixel density and letterboxing.
  if (!coordinate_mapper_(renderer_, window_x, window_y, &logical_x,
                          &logical_y)) {
    std::cerr << "SDL_RenderCoordinatesFromWindow failed: " << SDL_GetError()
              << '\n';
    return ClickMapStatus::Failed;
  }
  if (!std::isfinite(logical_x) || !std::isfinite(logical_y)) {
    SDL_SetError("Non-finite logical click coordinates");
    std::cerr << "Click coordinate conversion failed: " << SDL_GetError()
              << '\n';
    return ClickMapStatus::Failed;
  }
  // Clicks in letterbox bars map outside [0, valley_width) x [0, valley_height)
  // and must leave any current selection untouched.
  if (logical_x < 0.0F || logical_x >= static_cast<float>(valley_width) ||
      logical_y < 0.0F || logical_y >= static_cast<float>(valley_height)) {
    return ClickMapStatus::Ignored;
  }
  return ClickMapStatus::Mapped;
}

/**
 * @brief Apply one window event belonging to this window.
 * @param event Polled SDL event.
 * @return Closed on close request, Continue otherwise.
 */
DesktopWindow::WindowEventResult
DesktopWindow::handle_window_event(const SDL_Event &event) noexcept {
  // Only read the window member for window events addressed to this view.
  if (event.type < SDL_EVENT_WINDOW_FIRST ||
      event.type > SDL_EVENT_WINDOW_LAST || event.window.windowID != id_) {
    return WindowEventResult::Continue;
  }
  if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
    close();
    return WindowEventResult::Closed;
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
  return WindowEventResult::Continue;
}

/**
 * @brief Commit a map marker pick or clear selection on empty map space.
 * @param logical_x Logical horizontal coordinate in [0, 960).
 * @param logical_y Logical vertical coordinate in [0, 540).
 * @param world Read-only snapshot checked for region existence.
 * @return False if a matched marker is absent from world.records.
 */
bool DesktopWindow::apply_map_pick(const float logical_x, const float logical_y,
                                   const game_core::World &world) {
  const auto candidate = pick_location(logical_x, logical_y);
  // A click on empty map space clears an active selection and schedules redraw.
  if (!candidate) {
    if (selected_.has_value()) {
      selected_.reset();
      redraw_ = true;
    }
    return true;
  }
  // Distinguish an unregistered region from a miss; never commit an absent ID.
  if (!world.records.region(*candidate)) {
    SDL_SetError("Picked region %u is not registered in world",
                 static_cast<unsigned>(candidate->value));
    std::cerr << "Location selection failed: " << SDL_GetError() << '\n';
    return false;
  }
  // Repeat clicks on the active site keep the single highlight without
  // toggling.
  if (!selected_ || selected_->value != candidate->value) {
    selected_ = candidate;
    redraw_ = true;
  }
  return true;
}

/**
 * @brief Validate and apply a primary click against the supplied world.
 * @param window_x Horizontal click position in window coordinates.
 * @param window_y Vertical click position in window coordinates.
 * @param world Read-only snapshot checked for region existence.
 * @return True when handled or ignored cleanly, false on conversion or
 *         unregistered-region error without modifying the selection.
 */
bool DesktopWindow::handle_primary_click(const float window_x,
                                         const float window_y,
                                         const game_core::World &world) {
  float logical_x{0.0F};
  float logical_y{0.0F};
  switch (map_click_to_logical(window_x, window_y, logical_x, logical_y)) {
  case ClickMapStatus::Ignored:
    return true;
  case ClickMapStatus::Failed:
    return false;
  case ClickMapStatus::Mapped:
    return apply_map_pick(logical_x, logical_y, world);
  }
  return false;
}

/**
 * @brief Route a primary click to winter HUD controls before map picking.
 * @param window_x Horizontal click position in window coordinates.
 * @param window_y Vertical click position in window coordinates.
 * @param session Active winter session edited by HUD steppers or focus boxes.
 * @return False on conversion error or an unregistered matched map region.
 */
bool DesktopWindow::handle_session_click(const float window_x,
                                         const float window_y,
                                         game_core::WinterSession &session) {
  float logical_x{0.0F};
  float logical_y{0.0F};
  switch (map_click_to_logical(window_x, window_y, logical_x, logical_y)) {
  case ClickMapStatus::Ignored:
    return true;
  case ClickMapStatus::Failed:
    return false;
  case ClickMapStatus::Mapped:
    break;
  }
  switch (handle_winter_hud_click(logical_x, logical_y, session, focused_,
                                  input_error_)) {
  case WinterHudClickResult::Consumed:
    return true;
  case WinterHudClickResult::ConsumedChanged:
    redraw_ = true;
    return true;
  case WinterHudClickResult::SeasonFailed:
    SDL_SetError("Winter season advancement failed");
    std::cerr << "Run winter failed: " << SDL_GetError() << '\n';
    return false;
  case WinterHudClickResult::ResetFailed:
    SDL_SetError("Winter session reset failed");
    std::cerr << "Try again reset failed: " << SDL_GetError() << '\n';
    return false;
  case WinterHudClickResult::Outside:
    break;
  }
  // Clicking outside the HUD bar clears control focus before panel/map clicks.
  if (focused_ != WinterControlField::None) {
    focused_ = WinterControlField::None;
    redraw_ = true;
  }
  // Clicking inside a visible results panel preserves the active site.
  if (winter_results_contains(session, selected_, logical_x, logical_y)) {
    return true;
  }
  return apply_map_pick(logical_x, logical_y, session.state.world);
}

/**
 * @brief Forward keyboard edits to the focused control when visible/non-empty.
 * @param key SDL keycode from SDL_EVENT_KEY_DOWN.
 * @param session Playable winter session updated while paused.
 */
void DesktopWindow::handle_session_key(const SDL_Keycode key,
                                       game_core::WinterSession &session) {
  if (check_click_surface() != ClickMapStatus::Mapped) {
    return;
  }
  if (handle_winter_hud_key(key, session, focused_, input_error_)) {
    redraw_ = true;
  }
}

/**
 * @brief Publish a complete map and optional winter HUD at the drawable size.
 * @param world Starting snapshot shared by the entire drawing pass.
 * @param session Optional winter session for rendering interactive HUD widgets.
 * @return True after a frame or deferral, false on an SDL error.
 */
bool DesktopWindow::present(const game_core::World &world,
                            const game_core::WinterSession *const session) {
  int width{0};
  int height{0};
  if (!SDL_GetRenderOutputSize(renderer_, &width, &height)) {
    return fail("SDL_GetRenderOutputSize");
  }
  SDL_FRect map_rect{};
  if (!SDL_GetRenderLogicalPresentationRect(renderer_, &map_rect)) {
    return fail("SDL_GetRenderLogicalPresentationRect");
  }
  // Leave the redraw pending until a non-empty map drawable exists again.
  if (width <= 0 || height <= 0 || map_rect.w <= 0.0F || map_rect.h <= 0.0F) {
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
  if (!draw_labels(*renderer_, world, selected_)) {
    return fail("draw_labels");
  }
  if (session != nullptr &&
      !draw_winter_controls(*renderer_, *session, focused_, input_error_)) {
    return fail("draw_winter_controls");
  }
  if (session != nullptr &&
      !draw_winter_results(*renderer_, *session, selected_)) {
    return fail("draw_winter_results");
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
 * @return Running while open, Closed on quit, or Failed on misuse, click error
 *         or SDL failure.
 */
WindowStep DesktopWindow::pump(const game_core::World &world) {
  if (renderer_ == nullptr || !SDL_IsMainThread()) {
    std::cerr << "Window pump requires an open window on the main thread\n";
    return WindowStep::Failed;
  }
  // Clear any poll sentinel left behind by a prior early return or 64-event
  // cap so newly queued events behind it are processed in this pass.
  SDL_FlushEvent(SDL_EVENT_POLL_SENTINEL);
  // A batch of 64 absorbs resize bursts while bounding work before a frame.
  constexpr int event_limit{64};
  SDL_Event event{};
  for (int i = 0; i < event_limit && SDL_PollEvent(&event); ++i) {
    if (event.type == SDL_EVENT_QUIT) {
      close();
      return WindowStep::Closed;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (event.button.windowID == id_ &&
          event.button.button == SDL_BUTTON_LEFT &&
          !handle_primary_click(event.button.x, event.button.y, world)) {
        return WindowStep::Failed;
      }
      continue;
    }
    if (handle_window_event(event) == WindowEventResult::Closed) {
      return WindowStep::Closed;
    }
  }
  if (redraw_ && !minimized_ && !present(world, nullptr)) {
    return WindowStep::Failed;
  }
  return WindowStep::Running;
}

/**
 * @brief Process window, mouse and keyboard events for one winter session.
 * @param session Playable winter session updated via game_core controls.
 * @return Running while open, Closed on quit, or Failed on misuse, click error
 *         or SDL failure.
 */
WindowStep DesktopWindow::pump(game_core::WinterSession &session) {
  if (renderer_ == nullptr || !SDL_IsMainThread()) {
    std::cerr << "Window pump requires an open window on the main thread\n";
    return WindowStep::Failed;
  }
  // Drop stale control focus or input error if the session already completed.
  if (session.phase != game_core::WinterPhase::Paused &&
      (focused_ != WinterControlField::None || input_error_)) {
    focused_ = WinterControlField::None;
    input_error_ = false;
    redraw_ = true;
  }
  SDL_FlushEvent(SDL_EVENT_POLL_SENTINEL);
  constexpr int event_limit{64};
  SDL_Event event{};
  for (int i = 0; i < event_limit && SDL_PollEvent(&event); ++i) {
    if (event.type == SDL_EVENT_QUIT) {
      close();
      return WindowStep::Closed;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (event.button.windowID == id_ &&
          event.button.button == SDL_BUTTON_LEFT &&
          !handle_session_click(event.button.x, event.button.y, session)) {
        return WindowStep::Failed;
      }
      continue;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
      if (event.key.windowID == id_) {
        handle_session_key(event.key.key, session);
      }
      continue;
    }
    if (handle_window_event(event) == WindowEventResult::Closed) {
      return WindowStep::Closed;
    }
  }
  if (redraw_ && !minimized_ && !present(session.state.world, &session)) {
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

  auto session = game_core::make_winter_session(game_core::World{}.seed);
  if (!session) {
    std::cerr << "Failed to initialize Alder Valley\n";
    return EXIT_FAILURE;
  }
  if (argc == 1) {
    return run_window(*session);
  }
  std::cout << "SDL " << major << '.' << SDL_VERSIONNUM_MINOR(version) << '.'
            << SDL_VERSIONNUM_MICRO(version)
            << ", Alder Valley ready with seed " << session->state.world.seed
            << '\n';
  return EXIT_SUCCESS;
}

} // namespace platform_sdl3
