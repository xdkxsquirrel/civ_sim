#include "alder_valley.hpp"
#include "desktop.hpp"
#include "valley_labels.hpp"
#include "valley_view.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace {

using game_core::RegionId;
using game_core::SeasonState;
using game_core::World;
using platform_sdl3::DesktopWindow;
using platform_sdl3::WindowStep;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

// Pin highlight gold and South Ford river blue independently of the renderer.
constexpr Uint32 gold{0xffd549};
constexpr Uint32 river_blue{0x2487a6};

/** @brief Independently known logical marker footprint for one valley site. */
struct ExpectedSite {
  RegionId id{};
  float left{};
  float top{};
  float width{};
  float height{};
};

// Pin all four Alder Valley sites independently of valley_layout.
constexpr std::array<ExpectedSite, 4> expected_sites{
    ExpectedSite{{1U}, 120.0F, 135.0F, 84.0F, 84.0F},
    ExpectedSite{{2U}, 420.0F, 198.0F, 84.0F, 84.0F},
    ExpectedSite{{3U}, 747.0F, 123.0F, 84.0F, 84.0F},
    ExpectedSite{{4U}, 555.0F, 357.0F, 84.0F, 84.0F}};

/** @brief Independently calculated letterbox projection for one window shape.
 */
struct LayoutView {
  int width{};
  int height{};
  float left{};
  float top{};
  float map_width{};
  float map_height{};
};

// Starting 16:9 canvas, wider 1440x600 with 187px side bars (1066x600 map),
// and taller 640x640 with 140px top/bottom bars (640x360 map).
constexpr LayoutView starting_view{960, 540, 0.0F, 0.0F, 960.0F, 540.0F};
constexpr LayoutView wide_view{1440, 600, 187.0F, 0.0F, 1066.0F, 600.0F};
constexpr LayoutView tall_view{640, 640, 0.0F, 140.0F, 640.0F, 360.0F};

/** @brief Deterministic test fixture simulating pixel density != 1.0. */
struct ScaledMapperState {
  SDL_Renderer *output_renderer{nullptr};
  float scale_x{1.0F};
  float scale_y{1.0F};
  int calls{0};
};

ScaledMapperState *active_scaled_mapper{nullptr};

/**
 * @brief Scale window coordinates into a higher-density offscreen SDL renderer
 *        and delegate to real SDL_RenderCoordinatesFromWindow.
 * @param live_renderer Active DesktopWindow renderer (checked non-null).
 * @param window_x Raw horizontal click position in window coordinates.
 * @param window_y Raw vertical click position in window coordinates.
 * @param logical_x Receives converted logical X coordinate.
 * @param logical_y Receives converted logical Y coordinate.
 * @return Result of SDL_RenderCoordinatesFromWindow on the scaled renderer.
 */
[[nodiscard]] bool map_high_dpi_coordinates(SDL_Renderer *live_renderer,
                                            float window_x, float window_y,
                                            float *logical_x,
                                            float *logical_y) {
  if (live_renderer == nullptr || active_scaled_mapper == nullptr ||
      active_scaled_mapper->output_renderer == nullptr) {
    return SDL_SetError("Missing high-DPI test renderer");
  }
  ++active_scaled_mapper->calls;
  return SDL_RenderCoordinatesFromWindow(
      active_scaled_mapper->output_renderer,
      window_x * active_scaled_mapper->scale_x,
      window_y * active_scaled_mapper->scale_y, logical_x, logical_y);
}

/**
 * @brief Always fail coordinate conversion with an explicit SDL diagnostic.
 * @return Always false.
 */
[[nodiscard]] bool fail_coordinate_mapping(SDL_Renderer *, float, float,
                                           float *, float *) {
  return SDL_SetError("Simulated coordinate conversion error");
}

/**
 * @brief Compare two optional region IDs by their stable numeric keys.
 * @param lhs First optional region key.
 * @param rhs Second optional region key.
 * @return True when both are empty or hold the same RegionId value.
 */
[[nodiscard]] bool same_region(std::optional<RegionId> lhs,
                               std::optional<RegionId> rhs) noexcept {
  return lhs.has_value() == rhs.has_value() &&
         (!lhs || lhs->value == rhs->value);
}

/**
 * @brief Project a logical map point to displayed window pixels for a layout.
 * @param view Independently computed letterbox projection.
 * @param logical_x Logical X in [0, 960).
 * @param logical_y Logical Y in [0, 540).
 * @return Displayed position on the output window.
 */
[[nodiscard]] SDL_FPoint project(LayoutView view, float logical_x,
                                 float logical_y) noexcept {
  return {view.left + logical_x * (view.map_width / 960.0F),
          view.top + logical_y * (view.map_height / 540.0F)};
}

/**
 * @brief Compute the logical center of a reference marker rectangle.
 * @param site Expected site bounds.
 * @return Center coordinates in logical map space.
 */
[[nodiscard]] SDL_FPoint site_center(const ExpectedSite &site) noexcept {
  return {site.left + site.width / 2.0F, site.top + site.height / 2.0F};
}

/**
 * @brief Read one RGB pixel from a surface using SDL format conversion.
 * @param image Flushed or loaded surface.
 * @param x Pixel column.
 * @param y Pixel row.
 * @return Packed RGB value, or no value on read failure.
 */
[[nodiscard]] std::optional<Uint32> read_pixel(SDL_Surface &image, int x,
                                               int y) {
  Uint8 r{0U};
  Uint8 g{0U};
  Uint8 b{0U};
  if (!SDL_ReadSurfacePixel(&image, x, y, &r, &g, &b, nullptr)) {
    std::cerr << "Pixel read failed at " << x << ", " << y << '\n';
    return std::nullopt;
  }
  return (Uint32{r} << 16U) | (Uint32{g} << 8U) | Uint32{b};
}

/**
 * @brief Compare two same-size surfaces pixel-for-pixel in XRGB8888 format.
 * @param actual Presented frame loaded from the dummy driver.
 * @param expected Offscreen software reference frame.
 * @return False on conversion failure, dimension mismatch or differing pixels.
 */
[[nodiscard]] bool same_image(SDL_Surface &actual, SDL_Surface &expected) {
  if (actual.w != expected.w || actual.h != expected.h) {
    return false;
  }
  const Surface a{SDL_ConvertSurface(&actual, SDL_PIXELFORMAT_XRGB8888),
                  SDL_DestroySurface};
  const Surface b{SDL_ConvertSurface(&expected, SDL_PIXELFORMAT_XRGB8888),
                  SDL_DestroySurface};
  if (!a || !b) {
    return false;
  }
  // Compare every active pixel column per row, ignoring any stride padding.
  const auto row_bytes = static_cast<std::size_t>(a->w) * sizeof(Uint32);
  const auto *pa = static_cast<const Uint8 *>(a->pixels);
  const auto *pb = static_cast<const Uint8 *>(b->pixels);
  for (int y = 0; y < a->h; ++y) {
    if (SDL_memcmp(pa + static_cast<std::size_t>(y) *
                            static_cast<std::size_t>(a->pitch),
                   pb + static_cast<std::size_t>(y) *
                            static_cast<std::size_t>(b->pitch),
                   row_bytes) != 0) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Render an independent reference image via the 05.4 software path.
 * @param world Read-only valley snapshot.
 * @param view Target output dimensions.
 * @param selected Expected highlighted region, if any.
 * @return Flushed software surface, or null on SDL error.
 */
[[nodiscard]] Surface render_reference(const World &world, LayoutView view,
                                       std::optional<RegionId> selected) {
  Surface image{
      SDL_CreateSurface(view.width, view.height, SDL_PIXELFORMAT_XRGB8888),
      SDL_DestroySurface};
  if (!image) {
    return image;
  }
  const Renderer renderer{SDL_CreateSoftwareRenderer(image.get()),
                          SDL_DestroyRenderer};
  if (!renderer ||
      !SDL_SetRenderDrawColor(renderer.get(), 0x17, 0x37, 0x55,
                              SDL_ALPHA_OPAQUE) ||
      !SDL_RenderClear(renderer.get()) ||
      !platform_sdl3::draw_valley(*renderer, world) ||
      !platform_sdl3::draw_labels(*renderer, world, selected) ||
      !SDL_FlushRenderer(renderer.get())) {
    return Surface{nullptr, SDL_DestroySurface};
  }
  return image;
}

/**
 * @brief Confirm an unselected image contains zero highlight gold pixels.
 * @param image Loaded window frame.
 * @return False if any pixel matches highlight gold or conversion fails.
 */
[[nodiscard]] bool has_no_gold_pixels(SDL_Surface &image) {
  const Surface rgb{SDL_ConvertSurface(&image, SDL_PIXELFORMAT_XRGB8888),
                    SDL_DestroySurface};
  if (!rgb) {
    return false;
  }
  const auto *base = static_cast<const Uint8 *>(rgb->pixels);
  for (int y = 0; y < rgb->h; ++y) {
    const auto *row = reinterpret_cast<const Uint32 *>(
        base +
        static_cast<std::size_t>(y) * static_cast<std::size_t>(rgb->pitch));
    for (int x = 0; x < rgb->w; ++x) {
      if ((row[x] & 0x00ffffffU) == gold) {
        std::cerr << "Unexpected gold pixel at " << x << ", " << y
                  << " in unselected frame\n";
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Check highlight corner pixels directly and guard against stray gold.
 * @param image Loaded window frame.
 * @param view Active letterbox projection.
 * @param selected Expected selected site, or empty for no brackets.
 * @return False if expected gold brackets are absent, misplaced or duplicated.
 */
[[nodiscard]] bool check_highlight_pixels(SDL_Surface &image, LayoutView view,
                                          std::optional<RegionId> selected) {
  // Top-left and bottom-right bracket arm centers are gold iff selected.
  for (const auto &site : expected_sites) {
    const auto tl = project(view, site.left + 1.5F, site.top - 6.0F);
    const auto br = project(view, site.left + site.width - 1.5F,
                            site.top + site.height + 6.0F);
    const auto tl_color =
        read_pixel(image, static_cast<int>(tl.x), static_cast<int>(tl.y));
    const auto br_color =
        read_pixel(image, static_cast<int>(br.x), static_cast<int>(br.y));
    const bool is_chosen = selected && selected->value == site.id.value;
    if (!tl_color || !br_color || (*tl_color == gold) != is_chosen ||
        (*br_color == gold) != is_chosen) {
      std::cerr << "Bracket pixel mismatch for site " << site.id.value << " on "
                << view.width << " x " << view.height << '\n';
      return false;
    }
  }
  // Selecting vacant South Ford must leave its open river diamond visible.
  if (selected && selected->value == 4U) {
    const auto ford = project(view, 597.0F, 399.0F);
    if (read_pixel(image, static_cast<int>(ford.x), static_cast<int>(ford.y)) !=
        river_blue) {
      std::cerr << "South Ford vacancy water obscured by selection\n";
      return false;
    }
  }
  return selected.has_value() || has_no_gold_pixels(image);
}

/**
 * @brief Require zero newly presented dummy-driver frame files.
 * @return False if any unexpected BMP exists in the scratch directory.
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
 * @brief Consume and remove exactly one presented BMP, optionally verifying
 *        its dimensions and rendered highlight against the software path.
 * @param world World snapshot rendered by the window.
 * @param view Expected layout dimensions, or nullopt to only discard one frame.
 * @param selected Expected active highlight when view is supplied.
 * @return False on missing/extra frames, failed cleanup or pixel mismatch.
 */
[[nodiscard]] bool consume_frame(const World &world,
                                 std::optional<LayoutView> view,
                                 std::optional<RegionId> selected) {
  int count{0};
  auto **files = SDL_GlobDirectory(".", "SDL_window*.bmp", 0U, &count);
  if (files == nullptr || count != 1) {
    std::cerr << "Expected 1 frame, got " << count << '\n';
    SDL_free(files);
    return false;
  }
  const std::string path{files[0]};
  SDL_free(files);
  const Surface frame{SDL_LoadBMP(path.c_str()), SDL_DestroySurface};
  const bool removed = SDL_RemovePath(path.c_str());
  if (!frame || !removed) {
    std::cerr << "Failed to load or remove frame " << path << '\n';
    return false;
  }
  if (!view) {
    return true;
  }
  const Surface reference = render_reference(world, *view, selected);
  if (!reference || !same_image(*frame, *reference) ||
      !check_highlight_pixels(*frame, *view, selected)) {
    std::cerr << "Presented frame mismatch on " << view->width << " x "
              << view->height << '\n';
    return false;
  }
  return true;
}

/**
 * @brief Resolve the single live SDL window without reaching into adapter
 *        internals.
 * @return Borrowed SDL window handle, or null on missing or duplicate windows.
 */
[[nodiscard]] SDL_Window *only_window() {
  int count{0};
  auto **windows = SDL_GetWindows(&count);
  SDL_Window *window = windows != nullptr && count == 1 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}

/**
 * @brief Push a real SDL mouse button press or release onto the event queue.
 * @param id Target SDL window ID.
 * @param type SDL_EVENT_MOUSE_BUTTON_DOWN or SDL_EVENT_MOUSE_BUTTON_UP.
 * @param button SDL button constant (e.g. SDL_BUTTON_LEFT).
 * @param x Window X coordinate.
 * @param y Window Y coordinate.
 * @return False if SDL rejects the queued event.
 */
[[nodiscard]] bool push_mouse(SDL_WindowID id, SDL_EventType type, Uint8 button,
                              float x, float y) {
  SDL_Event event{};
  event.button.type = type;
  event.button.windowID = id;
  event.button.button = button;
  event.button.down = (type == SDL_EVENT_MOUSE_BUTTON_DOWN);
  event.button.clicks = 1U;
  event.button.x = x;
  event.button.y = y;
  return SDL_PushEvent(&event);
}

/**
 * @brief Push a window lifecycle event onto the real SDL event queue.
 * @param id Target SDL window ID.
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
 * @brief Pin exact left, top, right and bottom edges plus 1-ULP neighbors on
 *        all four markers directly through platform_sdl3::pick_location.
 * @return False if any inclusive edge misses or any exclusive edge hits.
 */
[[nodiscard]] bool check_site_edges() {
  using platform_sdl3::pick_location;
  for (const auto &site : expected_sites) {
    const float right = site.left + site.width;
    const float bottom = site.top + site.height;
    const auto c = site_center(site);
    const float just_in_x = std::nextafter(right, 0.0F);
    const float just_in_y = std::nextafter(bottom, 0.0F);
    const float just_out_l = std::nextafter(site.left, 0.0F);
    const float just_out_t = std::nextafter(site.top, 0.0F);
    if (!same_region(pick_location(c.x, c.y), site.id) ||
        !same_region(pick_location(site.left, c.y), site.id) ||
        !same_region(pick_location(c.x, site.top), site.id) ||
        !same_region(pick_location(site.left, site.top), site.id) ||
        !same_region(pick_location(just_in_x, c.y), site.id) ||
        !same_region(pick_location(c.x, just_in_y), site.id) ||
        !same_region(pick_location(just_in_x, just_in_y), site.id) ||
        !same_region(pick_location(site.left + 0.25F, site.top + 0.75F),
                     site.id)) {
      std::cerr << "Expected hit failed for site " << site.id.value << '\n';
      return false;
    }
    if (pick_location(just_out_l, c.y).has_value() ||
        pick_location(c.x, just_out_t).has_value() ||
        pick_location(right, c.y).has_value() ||
        pick_location(c.x, bottom).has_value() ||
        pick_location(right, site.top).has_value() ||
        pick_location(site.left, bottom).has_value() ||
        pick_location(right, bottom).has_value()) {
      std::cerr << "Expected miss failed for site " << site.id.value << '\n';
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify negatives, out-of-map points, nameplates and non-finite inputs
 *        all miss in platform_sdl3::pick_location.
 * @return False if any invalid or background coordinate returns a site.
 */
[[nodiscard]] bool check_invalid_picks() {
  using platform_sdl3::pick_location;
  const float qnan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  const std::array<SDL_FPoint, 16> misses{
      {{-1.0F, 177.0F},
       {162.0F, -1.0F},
       {-0.001F, -0.001F},
       {960.0F, 177.0F},
       {162.0F, 540.0F},
       {960.0F, 540.0F},
       {0.0F, 0.0F},
       {300.0F, 300.0F},
       {959.5F, 539.5F},
       // Below Reedbank's marker: hits its nameplate, not its marker rect.
       {162.0F, 240.0F},
       {qnan, 177.0F},
       {162.0F, qnan},
       {qnan, qnan},
       {inf, 177.0F},
       {-inf, 177.0F},
       {162.0F, -inf}}};
  for (const auto &pt : misses) {
    if (pick_location(pt.x, pt.y).has_value()) {
      std::cerr << "Expected background/invalid miss failed\n";
      return false;
    }
  }
  return true;
}

/**
 * @brief Click all four projected marker centers for a layout and verify both
 *        selected_region() and actual presented highlight frames.
 * @param view Open DesktopWindow at layout's size.
 * @param id Target SDL window ID.
 * @param world Valley snapshot.
 * @param layout Active window layout projection.
 * @return False on selection mismatch or rendered highlight mismatch.
 */
[[nodiscard]] bool pick_all_four(DesktopWindow &view, SDL_WindowID id,
                                 const World &world, LayoutView layout) {
  for (const auto &site : expected_sites) {
    const auto center = site_center(site);
    const auto pos = project(layout, center.x, center.y);
    const bool already_selected = same_region(view.selected_region(), site.id);
    if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, pos.x,
                    pos.y) ||
        view.pump(world) != WindowStep::Running ||
        !same_region(view.selected_region(), site.id)) {
      std::cerr << "Failed selecting site " << site.id.value << " on "
                << layout.width << " x " << layout.height << '\n';
      return false;
    }
    if (already_selected) {
      if (!expect_no_frame()) {
        return false;
      }
    } else if (!consume_frame(world, layout, site.id)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify starting-size selection of all four sites, repeat clicks and
 *        real SDL edge clicks on an open 960x540 window.
 * @param view Open DesktopWindow at starting_view dimensions.
 * @param id Live SDL window ID.
 * @param world Valley snapshot.
 * @return False if any selection or highlight check fails.
 */
[[nodiscard]] bool check_starting_picks_and_edges(DesktopWindow &view,
                                                  SDL_WindowID id,
                                                  const World &world) {
  if (!pick_all_four(view, id, world, starting_view)) {
    return false;
  }
  // Repeating a click on South Ford must neither toggle nor duplicate brackets.
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 597.0F,
                  399.0F) ||
      view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), RegionId{4U}) ||
      !expect_no_frame() || !push_window(id, SDL_EVENT_WINDOW_EXPOSED) ||
      view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), RegionId{4U}) ||
      !consume_frame(world, starting_view, RegionId{4U})) {
    std::cerr << "Repeat click toggled or altered highlight\n";
    return false;
  }
  // Drive exact inclusive top-left and exclusive right edges through SDL.
  return push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 120.0F,
                    135.0F) &&
         view.pump(world) == WindowStep::Running &&
         same_region(view.selected_region(), RegionId{1U}) &&
         consume_frame(world, starting_view, RegionId{1U}) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 204.0F,
                    177.0F) &&
         view.pump(world) == WindowStep::Running &&
         !view.selected_region().has_value() &&
         consume_frame(world, starting_view, std::nullopt);
}

/**
 * @brief Verify ignored buttons, releases, foreign windows and out-of-map
 *        clicks leave the active selection and frame untouched.
 * @param view Open DesktopWindow at starting_view dimensions.
 * @param id Live SDL window ID.
 * @param world Valley snapshot.
 * @return False if any ignored input alters selection or triggers a redraw.
 */
[[nodiscard]] bool check_ignored_inputs(DesktopWindow &view, SDL_WindowID id,
                                        const World &world) {
  const SDL_WindowID other_id = id == 1U ? 2U : 1U;
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 462.0F,
                  240.0F) ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{2U}) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 162.0F,
                  177.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_MIDDLE, 789.0F,
                  165.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_X1, 597.0F,
                  399.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 162.0F,
                  177.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 10.0F,
                  10.0F) ||
      !push_mouse(other_id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  162.0F, 177.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, -10.0F,
                  177.0F) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 960.0F,
                  177.0F) ||
      view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), RegionId{2U}) ||
      !expect_no_frame()) {
    std::cerr << "Ignored input altered selection or triggered redraw\n";
    return false;
  }
  return true;
}

/**
 * @brief Verify minimized state, empty 1x1 projection and background clearing.
 * @param view Open DesktopWindow at starting_view dimensions with site 2.
 * @param window Borrowed SDL window handle.
 * @param id Live SDL window ID.
 * @param world Valley snapshot.
 * @return False if minimized/empty clicks alter selection or clearing fails.
 */
[[nodiscard]] bool check_minimized_empty_and_clearing(DesktopWindow &view,
                                                      SDL_Window *window,
                                                      SDL_WindowID id,
                                                      const World &world) {
  if (!push_window(id, SDL_EVENT_WINDOW_MINIMIZED) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 162.0F,
                  177.0F) ||
      view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), RegionId{2U}) ||
      !expect_no_frame() || !push_window(id, SDL_EVENT_WINDOW_RESTORED) ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{2U}) ||
      !SDL_SetWindowSize(window, 1, 1) || !SDL_SyncWindow(window) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 0.0F,
                  0.0F) ||
      view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), RegionId{2U}) ||
      !expect_no_frame() ||
      !SDL_SetWindowSize(window, starting_view.width, starting_view.height) ||
      !SDL_SyncWindow(window) || view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{2U})) {
    std::cerr << "Minimized or empty-window handling failed\n";
    return false;
  }
  // Empty map click clears selection; repeating when unselected is a no-op.
  return push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 300.0F,
                    300.0F) &&
         view.pump(world) == WindowStep::Running &&
         !view.selected_region().has_value() &&
         consume_frame(world, starting_view, std::nullopt) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 300.0F,
                    300.0F) &&
         view.pump(world) == WindowStep::Running &&
         !view.selected_region().has_value() && expect_no_frame();
}

/**
 * @brief Run starting-size selection, edge and ignored-event suites.
 * @param world Founding Alder Valley snapshot.
 * @return False on any starting-size failure.
 */
[[nodiscard]] bool check_initial_size_session(const World &world) {
  DesktopWindow view{};
  if (view.selected_region().has_value() ||
      !view.open(starting_view.width, starting_view.height) ||
      view.selected_region().has_value()) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  return id != 0U && view.pump(world) == WindowStep::Running &&
         !view.selected_region().has_value() &&
         consume_frame(world, starting_view, std::nullopt) &&
         check_starting_picks_and_edges(view, id, world) &&
         check_ignored_inputs(view, id, world) &&
         check_minimized_empty_and_clearing(view, window, id, world);
}

/**
 * @brief Verify one resize transition preserves selection, ignores letterbox
 *        bars, misses a stale coordinate and picks all four new positions.
 * @param view Open DesktopWindow.
 * @param window Borrowed live SDL window.
 * @param id Live SDL window ID.
 * @param world Valley snapshot.
 * @param target New window layout shape.
 * @param preserved Expected selection carried across the resize.
 * @param bars Four letterbox coordinates that must be ignored.
 * @param stale Former marker coordinate that now maps to empty map space.
 * @return False on any resize or picking failure.
 */
[[nodiscard]] bool check_resize_shape(DesktopWindow &view, SDL_Window *window,
                                      SDL_WindowID id, const World &world,
                                      LayoutView target, RegionId preserved,
                                      const std::array<SDL_FPoint, 4> &bars,
                                      SDL_FPoint stale) {
  if (!SDL_SetWindowSize(window, target.width, target.height) ||
      !SDL_SyncWindow(window) || view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), preserved) ||
      !consume_frame(world, target, preserved)) {
    std::cerr << "Resize preservation failed for " << target.width << " x "
              << target.height << '\n';
    return false;
  }
  // Clicks inside letterbox margins must leave the active selection intact.
  for (const auto &bar : bars) {
    if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, bar.x,
                    bar.y)) {
      return false;
    }
  }
  if (view.pump(world) != WindowStep::Running ||
      !same_region(view.selected_region(), preserved) || !expect_no_frame()) {
    std::cerr << "Letterbox margin click was not ignored\n";
    return false;
  }
  // A former marker coordinate now falls on empty map space and clears.
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, stale.x,
                  stale.y) ||
      view.pump(world) != WindowStep::Running ||
      view.selected_region().has_value() ||
      !consume_frame(world, target, std::nullopt)) {
    std::cerr << "Stale marker coordinate did not miss after resize\n";
    return false;
  }
  return pick_all_four(view, id, world, target);
}

/**
 * @brief Resize through wider (1440x600) and taller (640x640) windows and
 *        verify selection retention across redraws.
 * @param world Founding Alder Valley snapshot.
 * @return False on any projection, margin or redraw mismatch.
 */
[[nodiscard]] bool check_resizing_and_margins(const World &world) {
  DesktopWindow view{};
  if (!view.open(starting_view.width, starting_view.height)) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  if (view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, std::nullopt) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 162.0F,
                  177.0F) ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{1U})) {
    return false;
  }
  // Wide 1440x600 has side bars [0, 187) and [1253, 1440); old Crosswater
  // center (462, 240) now maps to empty map space (~248, 216).
  const std::array<SDL_FPoint, 4> side_bars{{{50.0F, 300.0F},
                                             {186.5F, 300.0F},
                                             {1253.0F, 300.0F},
                                             {1400.0F, 300.0F}}};
  // Tall 640x640 has top/bottom bars [0, 140) and [500, 640); old Reedbank
  // center (162, 177) now maps to empty map space (243, 55.5).
  const std::array<SDL_FPoint, 4> top_bottom_bars{
      {{320.0F, 50.0F}, {320.0F, 139.5F}, {320.0F, 500.0F}, {320.0F, 600.0F}}};
  return check_resize_shape(view, window, id, world, wide_view, RegionId{1U},
                            side_bars, {462.0F, 240.0F}) &&
         check_resize_shape(view, window, id, world, tall_view, RegionId{4U},
                            top_bottom_bars, {162.0F, 177.0F}) &&
         push_window(id, SDL_EVENT_WINDOW_EXPOSED) &&
         view.pump(world) == WindowStep::Running &&
         same_region(view.selected_region(), RegionId{4U}) &&
         consume_frame(world, tall_view, RegionId{4U});
}

/**
 * @brief Create an offscreen software surface and renderer configured for
 *        Alder Valley's letterboxed logical coordinates.
 * @param width Output pixel width.
 * @param height Output pixel height.
 * @param surface Receives the owning surface.
 * @param renderer Receives the owning software renderer.
 * @return False if surface creation, renderer setup or logical mode fails.
 */
[[nodiscard]] bool make_scaled_renderer(int width, int height, Surface &surface,
                                        Renderer &renderer) {
  surface.reset(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_XRGB8888));
  renderer.reset(surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr);
  return renderer &&
         SDL_SetRenderLogicalPresentation(
             renderer.get(), platform_sdl3::valley_width,
             platform_sdl3::valley_height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

/**
 * @brief Verify sub-pixel left edge, 2x bar ignore and sub-pixel miss on an
 *        active 2x wide-letterbox session.
 * @param view Open 720x300 DesktopWindow wired to 1440x600 output pixels.
 * @param id Live SDL window ID.
 * @param world Founding Alder Valley snapshot.
 * @param mapper Active call counter for single-conversion assertions.
 * @return False if any sub-pixel edge or 2x letterbox bar check fails.
 */
[[nodiscard]] bool check_high_dpi_wide_edges(DesktopWindow &view,
                                             SDL_WindowID id,
                                             const World &world,
                                             ScaledMapperState &mapper) {
  // 160.125 hits Reedbank (output 320.25 -> logical 120.0), 93.25 hits the 2x
  // left bar (< 187) and is ignored, and 160.0 misses (logical 119.77).
  mapper.calls = 0;
  return push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 160.125F,
                    98.33333F) &&
         view.pump(world) == WindowStep::Running && mapper.calls == 1 &&
         same_region(view.selected_region(), RegionId{1U}) &&
         consume_frame(world, std::nullopt, std::nullopt) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 93.25F,
                    150.0F) &&
         view.pump(world) == WindowStep::Running && mapper.calls == 2 &&
         same_region(view.selected_region(), RegionId{1U}) &&
         expect_no_frame() &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 160.0F,
                    98.33333F) &&
         view.pump(world) == WindowStep::Running && mapper.calls == 3 &&
         !view.selected_region().has_value() &&
         consume_frame(world, std::nullopt, std::nullopt);
}

/**
 * @brief Verify 2x Retina-style wide-letterbox coordinate conversion (720x300
 *        window backed by 1440x600 output pixels) using a real SDL renderer.
 * @param world Founding Alder Valley snapshot.
 * @return False if coordinates are rounded, double-converted or mishandled.
 */
[[nodiscard]] bool check_high_dpi_wide(const World &world) {
  DesktopWindow view{};
  if (!view.open(720, 300)) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr || view.pump(world) != WindowStep::Running ||
      !consume_frame(world, std::nullopt, std::nullopt)) {
    return false;
  }
  Surface hi_surface{nullptr, SDL_DestroySurface};
  Renderer hi_renderer{nullptr, SDL_DestroyRenderer};
  if (!make_scaled_renderer(wide_view.width, wide_view.height, hi_surface,
                            hi_renderer)) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  ScaledMapperState mapper{hi_renderer.get(), 2.0F, 2.0F, 0};
  active_scaled_mapper = &mapper;
  platform_sdl3::detail::set_coordinate_mapper(view, &map_high_dpi_coordinates);
  bool ok{true};
  for (const auto &site : expected_sites) {
    const auto c = site_center(site);
    const auto out_pt = project(wide_view, c.x, c.y);
    mapper.calls = 0;
    if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                    out_pt.x / 2.0F, out_pt.y / 2.0F) ||
        view.pump(world) != WindowStep::Running || mapper.calls != 1 ||
        !same_region(view.selected_region(), site.id) ||
        !consume_frame(world, std::nullopt, std::nullopt)) {
      std::cerr << "2x high-DPI pick failed for site " << site.id.value << '\n';
      ok = false;
      break;
    }
  }
  if (ok && !check_high_dpi_wide_edges(view, id, world, mapper)) {
    std::cerr << "2x high-DPI sub-pixel edge or bar check failed\n";
    ok = false;
  }
  platform_sdl3::detail::set_coordinate_mapper(view, nullptr);
  active_scaled_mapper = nullptr;
  return ok;
}

/**
 * @brief Verify anisotropic window-vs-output pixel scaling (480x480 window
 *        backed by 960x540 output pixels, dpi_scale = 2.0 x 1.125).
 * @param world Founding Alder Valley snapshot.
 * @return False if DesktopWindow pre-clips against window coords or mis-maps.
 */
[[nodiscard]] bool check_high_dpi_anisotropic(const World &world) {
  DesktopWindow view{};
  if (!view.open(480, 480)) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr || view.pump(world) != WindowStep::Running ||
      !consume_frame(world, std::nullopt, std::nullopt)) {
    return false;
  }
  Surface aniso_surface{nullptr, SDL_DestroySurface};
  Renderer aniso_renderer{nullptr, SDL_DestroyRenderer};
  if (!make_scaled_renderer(starting_view.width, starting_view.height,
                            aniso_surface, aniso_renderer)) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  ScaledMapperState mapper{aniso_renderer.get(), 2.0F, 540.0F / 480.0F, 0};
  active_scaled_mapper = &mapper;
  platform_sdl3::detail::set_coordinate_mapper(view, &map_high_dpi_coordinates);
  // South Ford at (298.5, 354.67) hits, and empty map at (81, 40) (above the
  // 480x480 dummy letterbox top 105!) clears, proving DesktopWindow never
  // pre-clips raw window coordinates against the unscaled window rectangle.
  const bool ok = push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                             298.5F, 399.0F / (540.0F / 480.0F)) &&
                  view.pump(world) == WindowStep::Running &&
                  mapper.calls == 1 &&
                  same_region(view.selected_region(), RegionId{4U}) &&
                  consume_frame(world, std::nullopt, std::nullopt) &&
                  push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                             81.0F, 40.0F) &&
                  view.pump(world) == WindowStep::Running &&
                  mapper.calls == 2 && !view.selected_region().has_value() &&
                  consume_frame(world, std::nullopt, std::nullopt);
  if (!ok) {
    std::cerr << "Anisotropic DPI pick or clear failed\n";
  }
  platform_sdl3::detail::set_coordinate_mapper(view, nullptr);
  active_scaled_mapper = nullptr;
  return ok;
}

/**
 * @brief Run one failing pump, capturing stderr and confirming an error
 *        diagnostic without altering selection or presenting a frame.
 * @param view Live DesktopWindow.
 * @param world Snapshot supplied to pump.
 * @param expected_selected Selection expected to remain intact on failure.
 * @param expected_text Substring expected in the stderr diagnostic.
 * @return False if pump succeeds, changes selection or omits a diagnostic.
 */
[[nodiscard]] bool expect_failed_pump(DesktopWindow &view, const World &world,
                                      std::optional<RegionId> expected_selected,
                                      std::string_view expected_text) {
  std::ostringstream captured{};
  auto *previous = std::cerr.rdbuf(captured.rdbuf());
  const WindowStep step = view.pump(world);
  std::cerr.rdbuf(previous);
  const std::string log = captured.str();
  if (step != WindowStep::Failed ||
      !same_region(view.selected_region(), expected_selected) ||
      log.find(expected_text) == std::string::npos || !expect_no_frame()) {
    std::cerr << "Expected Failed pump mentioning '" << expected_text
              << "', got log: " << log << '\n';
    return false;
  }
  SDL_ClearError();
  return true;
}

/**
 * @brief Verify absent-region and coordinate-conversion failures reject clicks
 *        via WindowStep::Failed without committing a false selection.
 * @param view Open DesktopWindow at starting_view dimensions.
 * @param window Borrowed live SDL window.
 * @param id Live SDL window ID.
 * @param world Complete Alder Valley snapshot.
 * @return False on silent failure, false selection or failed recovery.
 */
[[nodiscard]] bool check_error_rejection(DesktopWindow &view,
                                         SDL_Window *window, SDL_WindowID id,
                                         const World &world) {
  // Build a world missing only South Ford (region 4).
  World missing{};
  for (const auto &site : expected_sites) {
    if (site.id.value != 4U &&
        missing.records.add_region(site.id) != game_core::RecordStatus::Added) {
      return false;
    }
  }
  // Absent region fails both when unselected and when another town is active.
  if (!push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 597.0F,
                  399.0F) ||
      !expect_failed_pump(view, missing, std::nullopt, "region 4") ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 162.0F,
                  177.0F) ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{1U}) ||
      !push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 597.0F,
                  399.0F) ||
      !expect_failed_pump(view, missing, RegionId{1U}, "region 4")) {
    return false;
  }
  // Verify conversion errors: SDL returning false, non-finite coords and
  // disabled logical presentation all fail while preserving Reedbank (1).
  const float qnan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  auto *renderer = SDL_GetRenderer(window);
  if (renderer == nullptr) {
    return false;
  }
  platform_sdl3::detail::set_coordinate_mapper(view, &fail_coordinate_mapping);
  const bool sdl_fail_ok =
      push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 462.0F,
                 240.0F) &&
      expect_failed_pump(view, world, RegionId{1U},
                         "Simulated coordinate conversion error");
  platform_sdl3::detail::set_coordinate_mapper(view, nullptr);
  return sdl_fail_ok &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, qnan,
                    177.0F) &&
         expect_failed_pump(view, world, RegionId{1U}, "Non-finite") &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 162.0F,
                    inf) &&
         expect_failed_pump(view, world, RegionId{1U}, "Non-finite") &&
         SDL_SetRenderLogicalPresentation(renderer, 0, 0,
                                          SDL_LOGICAL_PRESENTATION_DISABLED) &&
         push_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 462.0F,
                    240.0F) &&
         expect_failed_pump(view, world, RegionId{1U},
                            "logical presentation") &&
         SDL_SetRenderLogicalPresentation(renderer, platform_sdl3::valley_width,
                                          platform_sdl3::valley_height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

/**
 * @brief Verify error rejection, reopen clearing and per-window isolation.
 * @param world Complete Alder Valley snapshot.
 * @return False if errors corrupt state or selection survives reopen.
 */
[[nodiscard]] bool check_errors_and_reopen(const World &world) {
  DesktopWindow view{};
  if (!view.open(starting_view.width, starting_view.height)) {
    return false;
  }
  auto *window = only_window();
  if (window == nullptr) {
    return false;
  }
  const auto id = SDL_GetWindowID(window);
  if (view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, std::nullopt)) {
    std::cerr << "errors_and_reopen: initial frame failed\n";
    return false;
  }
  if (!check_error_rejection(view, window, id, world)) {
    std::cerr << "errors_and_reopen: check_error_rejection failed\n";
    return false;
  }
  // Explicit close and reopen must clear selection.
  view.close();
  if (view.selected_region().has_value() || SDL_WasInit(0U) != 0U ||
      !view.open(starting_view.width, starting_view.height) ||
      view.selected_region().has_value() ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, std::nullopt)) {
    std::cerr << "Reopening window did not start unselected\n";
    return false;
  }
  // Closing via SDL_EVENT_QUIT must clear selection and isolate a fresh window.
  window = only_window();
  if (window == nullptr) {
    return false;
  }
  const auto reopened_id = SDL_GetWindowID(window);
  SDL_Event quit{};
  quit.quit.type = SDL_EVENT_QUIT;
  if (!push_mouse(reopened_id, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT,
                  789.0F, 165.0F) ||
      view.pump(world) != WindowStep::Running ||
      !consume_frame(world, starting_view, RegionId{3U}) ||
      !SDL_PushEvent(&quit) || view.pump(world) != WindowStep::Closed ||
      view.selected_region().has_value() || SDL_WasInit(0U) != 0U) {
    std::cerr << "errors_and_reopen: quit clear failed\n";
    return false;
  }
  DesktopWindow fresh{};
  if (fresh.selected_region().has_value() ||
      !fresh.open(starting_view.width, starting_view.height) ||
      fresh.selected_region().has_value() ||
      fresh.pump(world) != WindowStep::Running ||
      fresh.selected_region().has_value() ||
      !consume_frame(world, starting_view, std::nullopt)) {
    std::cerr << "errors_and_reopen: fresh window failed\n";
    return false;
  }
  return true;
}

/**
 * @brief Confirm date, population, records, pending commands, history and the
 *        random stream all remained untouched across every pick and resize.
 * @param actual SeasonState used across the test session.
 * @param before Pristine copy captured before any UI activity.
 * @return False if any simulation field or future random draw diverged.
 */
[[nodiscard]] bool simulation_unchanged(const SeasonState &actual,
                                        const SeasonState &before) {
  for (const auto &site : expected_sites) {
    const auto town = actual.world.records.settlement_in(site.id);
    const auto prior = before.world.records.settlement_in(site.id);
    if (!actual.world.records.region(site.id) ||
        town.has_value() != prior.has_value() ||
        (town && (!actual.world.records.civilization(town->owner) ||
                  town->owner.value != prior->owner.value ||
                  town->id.value != prior->id.value))) {
      return false;
    }
  }
  World actual_copy = actual.world;
  World before_copy = before.world;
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
         game_core::next_random(actual_copy) ==
             game_core::next_random(before_copy) &&
         game_core::next_random(actual_copy) ==
             game_core::next_random(before_copy) &&
         actual.pending.size() == before.pending.size() &&
         actual.history.size() == before.history.size() &&
         actual.history.truncated() == before.history.truncated();
}

} // namespace

/**
 * @brief Exercise location picking, resizing, DPI scaling, highlights and
 *        fail-closed errors even when NDEBUG is defined.
 * @return EXIT_SUCCESS only when every check passes with clean SDL teardown.
 */
int main(int, char **) {
  // Refuse to open a native display or reuse leftover dummy frames.
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !expect_no_frame()) {
    std::cerr << "Run location_picker through CTest in its clean scratch "
                 "directory\n";
    return EXIT_FAILURE;
  }
  const auto valley = game_core::make_alder_valley(World{}.seed);
  if (!valley) {
    std::cerr << "Alder Valley setup failed\n";
    return EXIT_FAILURE;
  }
  const SeasonState before = *valley;
  const auto stage = [](std::string_view name, bool ok) {
    if (!ok || SDL_WasInit(0U) != 0U) {
      std::cerr << "Stage failed: " << name << '\n';
      return false;
    }
    return true;
  };
  if (!stage("site_edges", check_site_edges()) ||
      !stage("invalid_picks", check_invalid_picks()) ||
      !stage("initial_size", check_initial_size_session(valley->world)) ||
      !stage("resizing_and_margins",
             check_resizing_and_margins(valley->world)) ||
      !stage("high_dpi_wide", check_high_dpi_wide(valley->world)) ||
      !stage("high_dpi_anisotropic",
             check_high_dpi_anisotropic(valley->world)) ||
      !stage("errors_and_reopen", check_errors_and_reopen(valley->world)) ||
      !expect_no_frame() || !simulation_unchanged(*valley, before)) {
    std::cerr << "Location picker verification failed: " << SDL_GetError()
              << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
