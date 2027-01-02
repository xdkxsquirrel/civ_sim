#include "winter_results.hpp"

#include "alder_valley.hpp"
#include "valley_view.hpp"
#include "winter_hud.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace platform_sdl3 {
namespace {

namespace valley = game_core::alder_valley;

// Fit "Delivered" + 10-digit UINT32_MAX at hud_dot = 2 with 14 units gap.
constexpr float panel_width{258.0F};
constexpr float panel_height{128.0F};
constexpr float panel_shadow{3.0F};
constexpr float panel_pad{10.0F};
constexpr float row_start_y{38.0F};
constexpr float row_pitch{22.0F};
constexpr float hud_dot{2.0F};
constexpr int glyph_cols{5};

// Safe interior bounds inside the 12-unit map border and below the top HUD bar.
constexpr float safe_left{12.0F};
constexpr float safe_top{90.0F};
constexpr float safe_right{948.0F};
constexpr float safe_bottom{528.0F};

// Palette matches the HUD bar while strictly avoiding highlight gold 0xffd549.
constexpr SDL_Color color_shadow{0x10, 0x26, 0x39, SDL_ALPHA_OPAQUE};
constexpr SDL_Color color_border{0xff, 0xed, 0xb6, SDL_ALPHA_OPAQUE};
constexpr SDL_Color color_fill{0x17, 0x37, 0x55, SDL_ALPHA_OPAQUE};
constexpr SDL_Color color_rule{0x24, 0x4c, 0x6b, SDL_ALPHA_OPAQUE};
constexpr SDL_Color ink_ivory{0xff, 0xf1, 0xcb, SDL_ALPHA_OPAQUE};
constexpr SDL_Color ink_label{0x9c, 0xb3, 0xc2, SDL_ALPHA_OPAQUE};
constexpr SDL_Color ink_missing{0xf2, 0xa7, 0x7b, SDL_ALPHA_OPAQUE};

/** @brief Fixed logical panel anchor keyed by Alder Valley RegionId. */
struct PanelAnchor {
  game_core::RegionId region{};
  SDL_FRect bounds{};
};

// Place each panel beside its town while staying clear of all four markers,
// selection brackets, nameplates and the top control bar.
constexpr std::array panel_anchors{
    PanelAnchor{valley::reedbank, {36.0F, 290.0F, panel_width, panel_height}},
    PanelAnchor{valley::crosswater,
                {204.0F, 354.0F, panel_width, panel_height}},
    PanelAnchor{valley::ironfell, {678.0F, 278.0F, panel_width, panel_height}},
    PanelAnchor{valley::south_ford,
                {672.0F, 316.0F, panel_width, panel_height}}};

/**
 * @brief Test whether two axis-aligned rectangles overlap.
 * @param a First rectangle.
 * @param b Second rectangle.
 * @return True when their interiors intersect.
 */
[[nodiscard]] constexpr bool overlaps(SDL_FRect a, SDL_FRect b) noexcept {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
         b.y < a.y + a.h;
}

/**
 * @brief Compute a valley site's nameplate footprint (including shadow).
 * @param marker Site marker from valley_layout.
 * @param name_len Character count of the site's permanent label.
 * @return Nameplate bounds with its 3-unit lower shadow at 3-unit map scale.
 */
[[nodiscard]] constexpr SDL_FRect
nameplate_bounds(SDL_FRect marker, std::size_t name_len) noexcept {
  // Match valley_labels.cpp: dot = 3, advance = 18, 4-dot side padding,
  // 5-dot gap below marker, 13-dot plate height plus 1-dot shadow.
  constexpr float map_dot{3.0F};
  const float width = static_cast<float>(name_len) * 6.0F * map_dot;
  const float text_x = marker.x + (marker.w - width) / 2.0F;
  return {text_x - 4.0F * map_dot, marker.y + marker.h + 5.0F * map_dot,
          width - map_dot + 8.0F * map_dot, 14.0F * map_dot};
}

/**
 * @brief Verify at compile time that all four panel anchors sit in the safe
 *        zone, stay distinct and never overlap any HUD, marker, bracket or
 *        nameplate rectangle.
 * @return True only when every geometric invariant holds.
 */
[[nodiscard]] constexpr bool valid_results_layout() noexcept {
  const auto &bar = winter_hud_layout.bar;
  const SDL_FRect bar_shadow{bar.x, bar.y, bar.w, bar.h + panel_shadow};
  for (std::size_t i = 0U; i < panel_anchors.size(); ++i) {
    const auto &p = panel_anchors[i].bounds;
    const SDL_FRect ps{p.x, p.y, p.w, p.h + panel_shadow};
    if (p.w <= 0.0F || p.h <= 0.0F || ps.x < safe_left || ps.y < safe_top ||
        ps.x + ps.w > safe_right || ps.y + ps.h > safe_bottom ||
        overlaps(ps, bar_shadow)) {
      return false;
    }
    for (std::size_t j = 0U; j < i; ++j) {
      if (panel_anchors[i].region.value == panel_anchors[j].region.value ||
          (p.x == panel_anchors[j].bounds.x &&
           p.y == panel_anchors[j].bounds.y)) {
        return false;
      }
    }
    for (std::size_t k = 0U; k < valley_layout.size(); ++k) {
      const auto &m = valley_layout[k].bounds;
      const SDL_FRect halo{m.x - 12.0F, m.y - 12.0F, m.w + 24.0F, m.h + 24.0F};
      const SDL_FRect plate =
          nameplate_bounds(m, valley::locations[k].name.size());
      if (overlaps(ps, halo) || overlaps(ps, plate)) {
        return false;
      }
    }
  }
  return panel_anchors.size() == valley::locations.size();
}
static_assert(valid_results_layout(),
              "Invalid or overlapping winter results panel layout");

/**
 * @brief Resolve the display name for a stable Alder Valley RegionId.
 * @param region Region key to search in alder_valley::locations.
 * @return Site name view, or empty view if unknown.
 */
[[nodiscard]] std::string_view
site_name_for(const game_core::RegionId region) noexcept {
  for (const auto &site : valley::locations) {
    if (site.region.value == region.value) {
      return site.name;
    }
  }
  return {};
}

/**
 * @brief Format an unsigned whole-sack count into a fixed stack buffer.
 * @param amount Whole sacks in [0, UINT32_MAX].
 * @param buffer Caller-owned stack buffer (at least 16 chars).
 * @return String view covering at least one digit (zero renders as "0").
 */
[[nodiscard]] std::string_view
format_sacks(std::uint32_t amount, std::array<char, 16> &buffer) noexcept {
  std::size_t pos = buffer.size();
  do {
    buffer[--pos] = static_cast<char>('0' + (amount % 10U));
    amount /= 10U;
  } while (amount > 0U && pos > 0U);
  return std::string_view{buffer.data() + pos, buffer.size() - pos};
}

/**
 * @brief Paint a filled rectangle with a 2-unit border and lower drop shadow.
 * @param renderer Logical map renderer.
 * @param rect Outer panel coordinates.
 * @return False on any SDL error.
 */
[[nodiscard]] bool draw_panel_frame(SDL_Renderer &renderer,
                                    const SDL_FRect rect) {
  constexpr float edge{2.0F};
  const SDL_FRect shadow{rect.x + panel_shadow, rect.y + rect.h,
                         rect.w - 2.0F * panel_shadow, panel_shadow};
  const SDL_FRect inner{rect.x + edge, rect.y + edge, rect.w - 2.0F * edge,
                        rect.h - 2.0F * edge};
  const SDL_FRect rule{rect.x + panel_pad, rect.y + 30.0F,
                       rect.w - 2.0F * panel_pad, edge};
  return SDL_SetRenderDrawColor(&renderer, color_shadow.r, color_shadow.g,
                                color_shadow.b, color_shadow.a) &&
         SDL_RenderFillRect(&renderer, &shadow) &&
         SDL_SetRenderDrawColor(&renderer, color_border.r, color_border.g,
                                color_border.b, color_border.a) &&
         SDL_RenderFillRect(&renderer, &rect) &&
         SDL_SetRenderDrawColor(&renderer, color_fill.r, color_fill.g,
                                color_fill.b, color_fill.a) &&
         SDL_RenderFillRect(&renderer, &inner) &&
         SDL_SetRenderDrawColor(&renderer, color_rule.r, color_rule.g,
                                color_rule.b, color_rule.a) &&
         SDL_RenderFillRect(&renderer, &rule);
}

/**
 * @brief Paint one left-labeled, right-aligned whole-sack row inside panel.
 * @param renderer Logical map renderer.
 * @param panel Outer panel rectangle.
 * @param row_y Logical top coordinate for the row's 5x7 bitmap text.
 * @param label Row name ("Eaten", "Held", "Delivered" or "Missing").
 * @param amount Exact whole-sack value from TownWinterSummary.
 * @param value_color Ink color for the numeric value.
 * @param step Active HUD bitmap dot size matching draw_hud_text.
 * @return False on any SDL drawing error.
 */
[[nodiscard]] bool draw_result_row(SDL_Renderer &renderer,
                                   const SDL_FRect panel, const float row_y,
                                   const std::string_view label,
                                   const std::uint32_t amount,
                                   const SDL_Color value_color,
                                   const float step) {
  std::array<char, 16> digits{};
  const std::string_view text = format_sacks(amount, digits);
  const float advance = static_cast<float>(glyph_cols + 1) * step;
  const float value_w = static_cast<float>(text.size()) * advance - step;
  const float value_x = panel.x + panel.w - panel_pad - value_w;
  return draw_hud_text(renderer, {panel.x + panel_pad, row_y}, label,
                       ink_label) &&
         draw_hud_text(renderer, {value_x, row_y}, text, value_color);
}

} // namespace

SDL_FRect results_panel_bounds(const game_core::RegionId region) noexcept {
  for (const auto &anchor : panel_anchors) {
    if (anchor.region.value == region.value) {
      return anchor.bounds;
    }
  }
  return SDL_FRect{};
}

bool winter_results_contains(const game_core::WinterSession &session,
                             const std::optional<game_core::RegionId> selected,
                             const float logical_x,
                             const float logical_y) noexcept {
  if (session.phase != game_core::WinterPhase::Completed || !session.ledger ||
      !session.committed_inputs || !selected) {
    return false;
  }
  const SDL_FRect panel = results_panel_bounds(*selected);
  return panel.w > 0.0F && panel.h > 0.0F && logical_x >= panel.x &&
         logical_x < panel.x + panel.w && logical_y >= panel.y &&
         logical_y < panel.y + panel.h;
}

bool draw_winter_results(SDL_Renderer &renderer,
                         const game_core::WinterSession &session,
                         const std::optional<game_core::RegionId> selected) {
  // Hide the panel until a winter has settled and a site is selected.
  if (session.phase != game_core::WinterPhase::Completed || !selected ||
      !session.ledger || !session.committed_inputs) {
    return true;
  }
  // Validate the selected region and renderer output before painting a pixel.
  const auto summary = game_core::summarize_town_winter(session, *selected);
  if (!summary) {
    return SDL_SetError("Invalid winter results selection %u",
                        static_cast<unsigned>(selected->value));
  }
  const std::string_view title = site_name_for(*selected);
  const SDL_FRect panel = results_panel_bounds(*selected);
  if (title.empty() || panel.w <= 0.0F || panel.h <= 0.0F) {
    return SDL_SetError("Missing winter results layout for region %u",
                        static_cast<unsigned>(selected->value));
  }
  SDL_FRect output{};
  if (!SDL_GetRenderLogicalPresentationRect(&renderer, &output)) {
    return false;
  }
  if (output.w <= 0.0F || output.h <= 0.0F) {
    return SDL_SetError("Empty winter results output");
  }
  const float scale_min =
      std::min(output.w / static_cast<float>(valley_width),
               output.h / static_cast<float>(valley_height));
  const float step = std::clamp(1.0F / scale_min, hud_dot, 3.0F);
  const SDL_Color missing_ink = summary->missing > 0U ? ink_missing : ink_ivory;
  return draw_panel_frame(renderer, panel) &&
         draw_hud_text(renderer, {panel.x + panel_pad, panel.y + panel_pad},
                       title, ink_ivory) &&
         draw_result_row(renderer, panel, panel.y + row_start_y, "Eaten",
                         summary->eaten, ink_ivory, step) &&
         draw_result_row(renderer, panel, panel.y + row_start_y + row_pitch,
                         "Held", summary->held, ink_ivory, step) &&
         draw_result_row(renderer, panel,
                         panel.y + row_start_y + 2.0F * row_pitch, "Delivered",
                         summary->delivered, ink_ivory, step) &&
         draw_result_row(renderer, panel,
                         panel.y + row_start_y + 3.0F * row_pitch, "Missing",
                         summary->missing, missing_ink, step);
}

} // namespace platform_sdl3
