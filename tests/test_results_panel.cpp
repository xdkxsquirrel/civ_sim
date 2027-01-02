#include "alder_valley.hpp"
#include "desktop.hpp"
#include "valley_labels.hpp"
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
#include <cstring>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace valley = game_core::alder_valley;

using game_core::RegionId;
using game_core::WinterPhase;
using game_core::WinterRunStatus;
using game_core::WinterSession;
using game_core::World;
using game_core::WorldRecords;
using platform_sdl3::DesktopWindow;
using platform_sdl3::WindowStep;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

// Independently pinned panel, text and highlight colors.
constexpr Uint32 panel_border{0xffedb6};
constexpr Uint32 ink_ivory{0xfff1cb};
constexpr Uint32 ink_label{0x9cb3c2};
constexpr Uint32 ink_missing{0xf2a77b};
constexpr Uint32 highlight_gold{0xffd549};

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

/** @brief Expected title and four row strings for one town's results panel. */
struct PanelExpectation {
  RegionId region{};
  std::string_view title{};
  std::string_view eaten{};
  std::string_view held{};
  std::string_view delivered{};
  std::string_view missing{};
  bool missing_nonzero{false};
};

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
 * @brief Independently return the lit dot count for one 5x7 HUD character.
 * @param ch Character appearing in site names, row labels or digits.
 * @return Lit dot count in the 5x7 glyph, or 0 for spaces/unknown chars.
 */
[[nodiscard]] int glyph_dots(char ch) noexcept {
  switch (ch) {
  case '0':
    return 19;
  case '1':
    return 10;
  case '2':
  case '3':
  case '4':
  case 'F':
  case 'a':
  case 'e':
  case 'g':
  case 'h':
    return 14;
  case '5':
  case '8':
  case 'H':
    return 17;
  case '6':
  case '9':
  case 'S':
    return 15;
  case '7':
  case 'I':
  case 'f':
    return 11;
  case 'C':
  case 's':
    return 13;
  case 'D':
  case 'b':
  case 'd':
    return 16;
  case 'E':
  case 'M':
  case 'R':
    return 18;
  case 'i':
  case 'r':
  case 'v':
    return 9;
  case 'l':
    return 10;
  case 'k':
  case 'n':
  case 'o':
  case 't':
  case 'u':
  case 'w':
    return 12;
  default:
    return 0;
  }
}

/**
 * @brief Sum the 5x7 lit dot count for an entire text string.
 * @param text Label, site name or whole-sack string.
 * @return Total lit 5x7 dots.
 */
[[nodiscard]] int text_dots(std::string_view text) noexcept {
  int total{0};
  for (const char ch : text) {
    total += glyph_dots(ch);
  }
  return total;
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
 * @brief Push a primary mouse press at the projected center of a logical rect.
 * @param id Live SDL window ID.
 * @param view Active window layout.
 * @param rect Logical rectangle to click.
 * @return False if SDL rejects the event.
 */
[[nodiscard]] bool click_rect(SDL_WindowID id, LayoutView view,
                              SDL_FRect rect) {
  const auto pt = project(view, center_of(rect).x, center_of(rect).y);
  SDL_Event event{};
  event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.windowID = id;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.down = true;
  event.button.clicks = 1U;
  event.button.x = pt.x;
  event.button.y = pt.y;
  return SDL_PushEvent(&event);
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
 * @brief Verify one text band has exact (960x540) or sufficient (resized) ink.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param band Logical rectangle tightly containing the text.
 * @param text Expected rendered string.
 * @param color Expected RGB ink color.
 * @return False if observed pixel count mismatches.
 */
[[nodiscard]] bool verify_text_band(SDL_Surface &image, LayoutView view,
                                    SDL_FRect band, std::string_view text,
                                    Uint32 color) {
  const auto pixels = count_color_in_rect(image, view, band, color);
  const int dots = text_dots(text);
  if (!pixels || (view.width == 960 && *pixels != dots * 4) ||
      (view.width != 960 && *pixels < dots)) {
    std::cerr << "Text pixel mismatch for '" << text << "' at " << view.width
              << "x" << view.height << ": got " << (pixels ? *pixels : -1)
              << " (dots=" << dots << ")\n";
    return false;
  }
  return true;
}

/**
 * @brief Test whether two axis-aligned rectangles overlap.
 * @param a First rectangle.
 * @param b Second rectangle.
 * @return True if their interiors intersect.
 */
[[nodiscard]] bool rects_overlap(SDL_FRect a, SDL_FRect b) noexcept {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
         b.y < a.y + a.h;
}

/**
 * @brief Independently verify geometric and pixel non-overlap between a
 *        results panel and the HUD bar, selected marker, brackets and
 *        nameplate.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param exp Expected site and title.
 * @return False on any safe-area, geometric overlap or occluded-pixel error.
 */
[[nodiscard]] bool verify_non_overlap(SDL_Surface &image, LayoutView view,
                                      const PanelExpectation &exp) {
  const SDL_FRect p = platform_sdl3::results_panel_bounds(exp.region);
  const SDL_FRect ps{p.x, p.y, p.w, p.h + 3.0F};
  const auto &bar = platform_sdl3::winter_hud_layout.bar;
  const SDL_FRect bar_s{bar.x, bar.y, bar.w, bar.h + 3.0F};
  const SDL_FRect m = marker_of(exp.region);
  const SDL_FRect halo{m.x - 12.0F, m.y - 12.0F, m.w + 24.0F, m.h + 24.0F};
  const float plate_w = static_cast<float>(exp.title.size()) * 18.0F;
  const float plate_x = m.x + (m.w - plate_w) / 2.0F - 12.0F;
  const SDL_FRect plate{plate_x, m.y + m.h + 15.0F, plate_w + 21.0F, 42.0F};
  if (p.w <= 0.0F || ps.x < 12.0F || ps.y < 90.0F || ps.x + ps.w > 948.0F ||
      ps.y + ps.h > 528.0F || rects_overlap(ps, bar_s) ||
      rects_overlap(ps, halo) || rects_overlap(ps, plate)) {
    std::cerr << "Geometric safe-area or overlap check failed for " << exp.title
              << '\n';
    return false;
  }
  const auto panel_gold = count_color_in_rect(image, view, p, highlight_gold);
  const auto bracket_gold =
      count_color_in_rect(image, view, halo, highlight_gold);
  const auto plate_ink = count_color_in_rect(image, view, plate, ink_ivory);
  const auto border_px = count_color_in_rect(image, view, p, panel_border);
  return border_px && *border_px > 0 && panel_gold && *panel_gold == 0 &&
         bracket_gold && *bracket_gold > 0 && plate_ink && *plate_ink > 0;
}

/**
 * @brief Verify rendered panel frame, title, four labeled rows, zero panel gold
 *        and intact gold selection brackets around the selected marker.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param exp Expected site, title and four whole-sack strings.
 * @return False on any pixel, color, overlap or bracket failure.
 */
[[nodiscard]] bool verify_panel(SDL_Surface &image, LayoutView view,
                                const PanelExpectation &exp) {
  if (image.w != view.width || image.h != view.height ||
      !verify_non_overlap(image, view, exp)) {
    return false;
  }
  const SDL_FRect p = platform_sdl3::results_panel_bounds(exp.region);
  const SDL_FRect hdr{p.x + 8.0F, p.y + 8.0F, p.w - 16.0F, 18.0F};
  if (!verify_text_band(image, view, hdr, exp.title, ink_ivory)) {
    return false;
  }
  const std::string_view labels[4]{"Eaten", "Held", "Delivered", "Missing"};
  const std::string_view values[4]{exp.eaten, exp.held, exp.delivered,
                                   exp.missing};
  for (int i = 0; i < 4; ++i) {
    const float y = p.y + 36.0F + static_cast<float>(i) * 22.0F;
    const SDL_FRect lbl_band{p.x + 8.0F, y, 114.0F, 18.0F};
    const SDL_FRect val_band{p.x + 126.0F, y, p.w - 134.0F, 18.0F};
    const Uint32 val_color =
        (i == 3 && exp.missing_nonzero) ? ink_missing : ink_ivory;
    if (!verify_text_band(image, view, lbl_band, labels[i], ink_label) ||
        !verify_text_band(image, view, val_band, values[i], val_color)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Confirm no panel border is rendered inside a logical rectangle.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param rect Logical rectangle expected to contain zero panel border pixels.
 * @return True only when zero panel_border pixels exist inside rect.
 */
[[nodiscard]] bool verify_rect_no_border(SDL_Surface &image, LayoutView view,
                                         SDL_FRect rect) {
  const auto px = count_color_in_rect(image, view, rect, panel_border);
  return px.has_value() && *px == 0;
}

/**
 * @brief Confirm no panel border is rendered at a site's panel anchor.
 * @param image Loaded window frame.
 * @param view Active window layout.
 * @param region Site whose panel anchor must be empty of border pixels.
 * @return True only when zero panel_border pixels exist in that anchor.
 */
[[nodiscard]] bool verify_panel_hidden(SDL_Surface &image, LayoutView view,
                                       RegionId region) {
  return verify_rect_no_border(image, view,
                               platform_sdl3::results_panel_bounds(region));
}

/**
 * @brief Verify the results panel stays hidden while Paused (even with a
 *        selected site) and while Completed with no selected site.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Active paused Run A winter session (completed on return).
 * @return False if any panel border renders while hidden.
 */
[[nodiscard]] bool check_hidden_states(DesktopWindow &view, SDL_WindowID id,
                                       WinterSession &session) {
  if (!click_rect(id, starting_view, marker_of(valley::reedbank)) ||
      view.pump(session) != WindowStep::Running ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != valley::reedbank.value) {
    return false;
  }
  const Surface paused_sel = take_frame();
  if (!paused_sel ||
      !verify_panel_hidden(*paused_sel, starting_view, valley::reedbank)) {
    std::cerr << "Panel drew while session was still Paused\n";
    return false;
  }
  const SDL_FRect empty_grass{70.0F, 470.0F, 20.0F, 20.0F};
  if (!click_rect(id, starting_view, empty_grass) ||
      !click_rect(id, starting_view,
                  platform_sdl3::winter_hud_layout.run_button) ||
      view.pump(session) != WindowStep::Running ||
      session.phase != WinterPhase::Completed ||
      view.selected_region().has_value()) {
    return false;
  }
  const Surface completed_none = take_frame();
  if (!completed_none) {
    return false;
  }
  for (const auto &site : valley::locations) {
    if (!verify_panel_hidden(*completed_none, starting_view, site.region)) {
      std::cerr << "Panel drew with no town selected\n";
      return false;
    }
  }
  return true;
}

/**
 * @brief Verify Run A across all four valley sites, panel-click selection
 *        preservation, panel relocation and empty-map clearing at 960x540.
 * @param view Open DesktopWindow at starting_view.
 * @param id Live SDL window ID.
 * @param session Completed Run A winter session.
 * @return False if any site panel, panel click or clear fails.
 */
[[nodiscard]] bool check_run_a_all_sites(DesktopWindow &view, SDL_WindowID id,
                                         WinterSession &session) {
  const PanelExpectation run_a[]{
      {valley::reedbank, "Reedbank", "80", "10", "30", "0", false},
      {valley::crosswater, "Crosswater", "0", "0", "30", "0", false},
      {valley::ironfell, "Ironfell", "0", "0", "30", "0", false},
      {valley::south_ford, "South Ford", "0", "0", "0", "0", false}};
  for (std::size_t i = 0U; i < 4U; ++i) {
    if (!click_rect(id, starting_view, marker_of(run_a[i].region)) ||
        view.pump(session) != WindowStep::Running ||
        !view.selected_region().has_value() ||
        view.selected_region()->value != run_a[i].region.value) {
      return false;
    }
    const Surface frame = take_frame();
    if (!frame || !verify_panel(*frame, starting_view, run_a[i])) {
      return false;
    }
    if (i > 0U) {
      // Check the prior panel's top border moved away (disjoint from current).
      const SDL_FRect prev =
          platform_sdl3::results_panel_bounds(run_a[i - 1U].region);
      const SDL_FRect curr =
          platform_sdl3::results_panel_bounds(run_a[i].region);
      const SDL_FRect probe =
          prev.y < curr.y ? SDL_FRect{prev.x, prev.y, prev.w, 4.0F} : prev;
      if (!verify_rect_no_border(*frame, starting_view, probe)) {
        std::cerr << "Previous panel border remained after switching to "
                  << run_a[i].title << '\n';
        return false;
      }
    }
    // Clicking inside the visible panel must keep the current town selected.
    const SDL_FRect panel =
        platform_sdl3::results_panel_bounds(run_a[i].region);
    if (!click_rect(id, starting_view, panel) ||
        view.pump(session) != WindowStep::Running ||
        !view.selected_region().has_value() ||
        view.selected_region()->value != run_a[i].region.value ||
        !expect_no_frame()) {
      std::cerr << "Click inside panel altered selection or caused redraw\n";
      return false;
    }
  }
  const SDL_FRect empty_grass{70.0F, 470.0F, 20.0F, 20.0F};
  if (!click_rect(id, starting_view, empty_grass) ||
      view.pump(session) != WindowStep::Running ||
      view.selected_region().has_value()) {
    return false;
  }
  const Surface cleared = take_frame();
  return cleared &&
         verify_panel_hidden(*cleared, starting_view, valley::south_ford);
}

/**
 * @brief Verify Run B (100/10) at wide 1440x600 across Ironfell and Reedbank,
 *        including clicking inside the visible panel.
 * @param view Open DesktopWindow.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @return False if wide Run B rendering or panel-click preservation fails.
 */
[[nodiscard]] bool check_wide_run_b(DesktopWindow &view, SDL_Window *window,
                                    SDL_WindowID id) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  auto run_b = game_core::make_winter_session(World{}.seed);
  if (!run_b || !SDL_SetWindowSize(window, wide_view.width, wide_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.harvest_minus) ||
      !click_rect(id, wide_view, hud.run_button) ||
      !click_rect(id, wide_view, marker_of(valley::ironfell)) ||
      view.pump(*run_b) != WindowStep::Running) {
    return false;
  }
  const Surface wide_inf = take_frame();
  const PanelExpectation b_inf{
      valley::ironfell, "Ironfell", "0", "0", "10", "20", true};
  if (!wide_inf || !verify_panel(*wide_inf, wide_view, b_inf) ||
      !click_rect(id, wide_view,
                  platform_sdl3::results_panel_bounds(valley::ironfell)) ||
      view.pump(*run_b) != WindowStep::Running ||
      !view.selected_region().has_value() ||
      view.selected_region()->value != valley::ironfell.value ||
      !expect_no_frame() ||
      !click_rect(id, wide_view, marker_of(valley::reedbank)) ||
      view.pump(*run_b) != WindowStep::Running) {
    return false;
  }
  const Surface wide_rb = take_frame();
  const PanelExpectation b_rb{
      valley::reedbank, "Reedbank", "80", "10", "10", "0", false};
  return wide_rb && verify_panel(*wide_rb, wide_view, b_rb);
}

/**
 * @brief Verify Run C (100/0) at tall 640x640 across Ironfell and Reedbank.
 * @param view Open DesktopWindow.
 * @param window Borrowed SDL window.
 * @param id Live SDL window ID.
 * @return False if tall Run C panels mismatch.
 */
[[nodiscard]] bool check_tall_run_c(DesktopWindow &view, SDL_Window *window,
                                    SDL_WindowID id) {
  const auto &hud = platform_sdl3::winter_hud_layout;
  auto run_c = game_core::make_winter_session(World{}.seed);
  if (!run_c || !SDL_SetWindowSize(window, tall_view.width, tall_view.height) ||
      !SDL_SyncWindow(window) ||
      !click_rect(id, tall_view, hud.harvest_minus) ||
      !click_rect(id, tall_view, hud.harvest_minus) ||
      !click_rect(id, tall_view, hud.reserve_minus) ||
      !click_rect(id, tall_view, hud.run_button) ||
      !click_rect(id, tall_view, marker_of(valley::ironfell)) ||
      view.pump(*run_c) != WindowStep::Running) {
    return false;
  }
  const Surface tall_inf = take_frame();
  const PanelExpectation c_inf{
      valley::ironfell, "Ironfell", "0", "0", "20", "10", true};
  if (!tall_inf || !verify_panel(*tall_inf, tall_view, c_inf) ||
      !click_rect(id, tall_view, marker_of(valley::reedbank)) ||
      view.pump(*run_c) != WindowStep::Running) {
    return false;
  }
  const Surface tall_rb = take_frame();
  const PanelExpectation c_rb{
      valley::reedbank, "Reedbank", "80", "0", "20", "0", false};
  return tall_rb && verify_panel(*tall_rb, tall_view, c_rb);
}

/**
 * @brief Verify draw_winter_results fails closed for zero, unknown and
 *        unregistered selections without mutating a single prior frame pixel.
 * @return False if any invalid call succeeds or alters rendered pixels.
 */
[[nodiscard]] bool check_fail_closed_offscreen() {
  if (platform_sdl3::results_panel_bounds(RegionId{0U}).w != 0.0F ||
      platform_sdl3::results_panel_bounds(RegionId{99U}).w != 0.0F) {
    return false;
  }
  auto session = game_core::make_winter_session(World{}.seed);
  if (!session ||
      game_core::run_one_winter(*session) != WinterRunStatus::Completed) {
    return false;
  }
  const Surface target{SDL_CreateSurface(960, 540, SDL_PIXELFORMAT_XRGB8888),
                       SDL_DestroySurface};
  const Renderer renderer{target ? SDL_CreateSoftwareRenderer(target.get())
                                 : nullptr,
                          SDL_DestroyRenderer};
  if (!renderer ||
      !platform_sdl3::draw_valley(*renderer, session->state.world) ||
      !platform_sdl3::draw_labels(*renderer, session->state.world,
                                  std::nullopt) ||
      !platform_sdl3::draw_winter_controls(
          *renderer, *session, platform_sdl3::WinterControlField::None)) {
    return false;
  }
  const std::size_t bytes = static_cast<std::size_t>(target->h) *
                            static_cast<std::size_t>(target->pitch);
  std::vector<Uint8> before(bytes);
  std::memcpy(before.data(), target->pixels, bytes);
  for (const RegionId bad : {RegionId{0U}, RegionId{99U}}) {
    SDL_ClearError();
    if (platform_sdl3::draw_winter_results(*renderer, *session, bad) ||
        std::string_view{SDL_GetError()}.empty() ||
        std::memcmp(before.data(), target->pixels, bytes) != 0) {
      std::cerr << "Invalid region ID did not fail closed cleanly\n";
      return false;
    }
  }
  // Remove Ironfell from records and verify draw_winter_results fails closed.
  WorldRecords partial{};
  if (partial.add_region(valley::reedbank) != game_core::RecordStatus::Added) {
    return false;
  }
  session->state.world.records = partial;
  SDL_ClearError();
  return !platform_sdl3::draw_winter_results(*renderer, *session,
                                             valley::ironfell) &&
         !std::string_view{SDL_GetError()}.empty() &&
         std::memcmp(before.data(), target->pixels, bytes) == 0;
}

} // namespace

/**
 * @brief Verify rendered per-town results panels across runs, sizes, clicks
 *        and fail-closed invalid selections.
 * @return EXIT_SUCCESS only when every invariant passes even under NDEBUG.
 */
int main(int, char **) {
  const char *video = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const char *renderer = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
  if (video == nullptr || std::string_view{video} != "dummy" ||
      renderer == nullptr || std::string_view{renderer} != "software" ||
      !SDL_GetHintBoolean(SDL_HINT_VIDEO_DUMMY_SAVE_FRAMES, false) ||
      !expect_no_frame()) {
    std::cerr << "Run results_panel through CTest in its clean scratch "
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
    if (!check_hidden_states(view, id, *session) ||
        !check_run_a_all_sites(view, id, *session) ||
        !check_wide_run_b(view, window, id) ||
        !check_tall_run_c(view, window, id)) {
      return EXIT_FAILURE;
    }
  }
  if (SDL_WasInit(0U) != 0U || !expect_no_frame() ||
      !check_fail_closed_offscreen()) {
    std::cerr << "Results panel verification failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
