#ifndef CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP
#define CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP

#include "winter_hud.hpp"
#include "winter_session.hpp"
#include "world.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_render.h>

#include <optional>

namespace platform_sdl3 {

/** @brief Outcome of processing one batch of window events. */
enum class WindowStep { Running, Closed, Failed };

class DesktopWindow;

namespace detail {

/** @brief Function signature matching SDL_RenderCoordinatesFromWindow. */
using WindowToLogicalFn = bool (*)(SDL_Renderer *, float, float, float *,
                                   float *);

/**
 * @brief Replace a window's coordinate converter for deterministic high-DPI
 *        and SDL conversion-failure tests. Passing nullptr restores
 *        SDL_RenderCoordinatesFromWindow.
 * @param window Target desktop window instance.
 * @param mapper Replacement converter, or nullptr for the production default.
 */
void set_coordinate_mapper(DesktopWindow &window,
                           WindowToLogicalFn mapper) noexcept;

} // namespace detail

/**
 * @brief Match a logical map point against the canonical valley markers.
 * @param logical_x Horizontal coordinate in the 960-by-540 valley space.
 * @param logical_y Vertical coordinate in the 960-by-540 valley space.
 * @return The matched site's RegionId for a hit inside half-open bounds, or no
 *         value for misses, non-finite inputs or coordinates outside the map.
 */
[[nodiscard]] std::optional<game_core::RegionId>
pick_location(float logical_x, float logical_y) noexcept;

/** @brief Exclusive main-thread owner of SDL video, the window and renderer. */
class DesktopWindow {
public:
  /** @brief Start closed, without initializing any SDL subsystem. */
  DesktopWindow() noexcept = default;
  /** @brief Release any resources still owned at scope exit. */
  ~DesktopWindow() noexcept;
  /** @brief A second window cannot share ownership of these SDL handles. */
  DesktopWindow(const DesktopWindow &) = delete;
  /** @brief Prevent replacing an active window with another owner's handles. */
  DesktopWindow &operator=(const DesktopWindow &) = delete;

  /**
   * @brief Open the resizable game window on the main thread.
   * @param width Initial width in window coordinates.
   * @param height Initial height in window coordinates.
   * @return False for invalid sizes, an existing owner or SDL failure.
   */
  [[nodiscard]] bool open(int width, int height);

  /**
   * @brief Process pending events and present at most one requested frame.
   * @param world Read-only starting snapshot for the view.
   * @return Running, Closed after quit, or Failed on misuse, click conversion
   *         or validation error, or drawing failure.
   */
  [[nodiscard]] WindowStep pump(const game_core::World &world);

  /**
   * @brief Process pending mouse, keyboard and window events for an editable
   *        Alder Valley winter session and present at most one frame.
   * @param session Playable winter session updated via game_core controls.
   * @return Running, Closed after quit, or Failed on misuse, click error or
   *         drawing failure.
   */
  [[nodiscard]] WindowStep pump(game_core::WinterSession &session);

  /**
   * @brief Inspect the region currently selected in this window.
   * @return The selected site key, or no value when nothing is selected.
   */
  [[nodiscard]] std::optional<game_core::RegionId>
  selected_region() const noexcept;

  /**
   * @brief Inspect the winter control box currently focused for keyboard edits.
   * @return Focused field, or WinterControlField::None when unfocused.
   */
  [[nodiscard]] WinterControlField focused_control() const noexcept;

  /**
   * @brief Check whether a paused Run Winter submission rejected invalid input.
   * @return True while the inline missing/invalid input error indicator is on.
   */
  [[nodiscard]] bool has_input_error() const noexcept;

  /** @brief Release resources in reverse order. Safe to call repeatedly. */
  void close() noexcept;

private:
  /** @brief Outcome of mapping a window click into logical map space. */
  enum class ClickMapStatus { Mapped, Ignored, Failed };

  /**
   * @brief Report the failed SDL operation and release resources.
   * @param operation Name of the call that set the SDL diagnostic.
   * @return Always false.
   */
  [[nodiscard]] bool fail(const char *operation);

  /**
   * @brief Verify the window is clickable and configured for valley space.
   * @return Mapped when ready to convert, Ignored when minimized or empty, or
   *         Failed when an SDL query or logical presentation check fails.
   */
  [[nodiscard]] ClickMapStatus check_click_surface() const;

  /**
   * @brief Convert a primary click from window space into the valley map.
   * @param window_x Horizontal click position in window coordinates.
   * @param window_y Vertical click position in window coordinates.
   * @param logical_x Receives the converted X coordinate on Mapped.
   * @param logical_y Receives the converted Y coordinate on Mapped.
   * @return Mapped inside the valley, Ignored for margins or empty/minimized
   *         windows, or Failed on an SDL or non-finite conversion error.
   */
  [[nodiscard]] ClickMapStatus map_click_to_logical(float window_x,
                                                    float window_y,
                                                    float &logical_x,
                                                    float &logical_y) const;

  /** @brief Outcome of handling one window lifecycle event. */
  enum class WindowEventResult { Continue, Closed };

  /**
   * @brief Apply one window lifecycle event addressed to this view.
   * @param event Polled SDL event.
   * @return Closed on close request, Continue otherwise.
   */
  [[nodiscard]] WindowEventResult
  handle_window_event(const SDL_Event &event) noexcept;

  /**
   * @brief Validate and commit a map pick from logical map coordinates.
   * @param logical_x Logical horizontal coordinate in [0, 960).
   * @param logical_y Logical vertical coordinate in [0, 540).
   * @param world Read-only snapshot checked for region existence.
   * @return False only when a matched marker key is absent from world.
   */
  [[nodiscard]] bool apply_map_pick(float logical_x, float logical_y,
                                    const game_core::World &world);

  /**
   * @brief Update per-window selection from one primary mouse press.
   * @param window_x Horizontal click position in window coordinates.
   * @param window_y Vertical click position in window coordinates.
   * @param world Read-only snapshot used to validate a matched region key.
   * @return False on conversion error or an unregistered region without
   *         altering the current selection.
   */
  [[nodiscard]] bool handle_primary_click(float window_x, float window_y,
                                          const game_core::World &world);

  /**
   * @brief Route a primary click to winter HUD controls or fall through to map.
   * @param window_x Horizontal click position in window coordinates.
   * @param window_y Vertical click position in window coordinates.
   * @param session Playable winter session updated when clicking HUD controls.
   * @return False on conversion error or an unregistered matched map region.
   */
  [[nodiscard]] bool handle_session_click(float window_x, float window_y,
                                          game_core::WinterSession &session);

  /**
   * @brief Forward a key press addressed to this window to the focused control.
   * @param key SDL keycode from SDL_EVENT_KEY_DOWN.
   * @param session Playable winter session edited while paused.
   */
  void handle_session_key(SDL_Keycode key, game_core::WinterSession &session);

  /**
   * @brief Present a complete valley map with optional winter HUD controls.
   * @param world Read-only valley snapshot.
   * @param session Optional winter session for drawing HUD controls.
   * @return False after reporting and cleaning up an SDL failure.
   */
  [[nodiscard]] bool present(const game_core::World &world,
                             const game_core::WinterSession *session);

  friend void
  detail::set_coordinate_mapper(DesktopWindow &window,
                                detail::WindowToLogicalFn mapper) noexcept;

  SDL_Window *window_{nullptr};
  SDL_Renderer *renderer_{nullptr};
  SDL_WindowID id_{0U};
  std::optional<game_core::RegionId> selected_{};
  WinterControlField focused_{WinterControlField::None};
  detail::WindowToLogicalFn coordinate_mapper_{
      &SDL_RenderCoordinatesFromWindow};
  bool owns_sdl_{false};
  bool minimized_{false};
  bool redraw_{false};
  bool input_error_{false};
};

/**
 * @brief Run the window loop or perform a display-free startup check.
 * @param argc Argument count including the program name.
 * @param argv Program name and an optional --check-runtime switch.
 * @return EXIT_SUCCESS on readiness or normal close, EXIT_FAILURE on error.
 */
[[nodiscard]] int run_desktop(int argc, char **argv);

} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP
