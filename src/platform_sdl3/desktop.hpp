#ifndef CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP
#define CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP

#include <SDL3/SDL_render.h>

namespace game_core {
struct World;
}

namespace platform_sdl3 {

/** @brief Outcome of processing one batch of window events. */
enum class WindowStep { Running, Closed, Failed };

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
   * @return Running, Closed after quit, or Failed on misuse or drawing error.
   */
  [[nodiscard]] WindowStep pump(const game_core::World &world);

  /** @brief Release resources in reverse order. Safe to call repeatedly. */
  void close() noexcept;

private:
  /**
   * @brief Report the failed SDL operation and release resources.
   * @param operation Name of the call that set the SDL diagnostic.
   * @return Always false.
   */
  [[nodiscard]] bool fail(const char *operation);

  /**
   * @brief Present a complete valley map or defer an empty drawable.
   * @param world Read-only valley snapshot.
   * @return False after reporting and cleaning up an SDL failure.
   */
  [[nodiscard]] bool present(const game_core::World &world);

  SDL_Window *window_{nullptr};
  SDL_Renderer *renderer_{nullptr};
  SDL_WindowID id_{0U};
  bool owns_sdl_{false};
  bool minimized_{false};
  bool redraw_{false};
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
