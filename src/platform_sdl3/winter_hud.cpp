#include "winter_hud.hpp"

#include "valley_view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>

namespace platform_sdl3 {
namespace {

// Two logical units per HUD dot fit 10-digit UINT32_MAX values inside the
// 138-unit boxes while remaining >= 1.33 output pixels at 640x640 and crisp
// at 960x540 and 1440x600.
constexpr float hud_dot{2.0F};
constexpr int glyph_cols{5};
constexpr int glyph_rows{7};
// Bound stack-allocated dot batches to cover labels and 10-digit numbers.
constexpr std::size_t max_hud_chars{24U};
// Match the 10-sack intervals used across README winter runs A, B and C.
constexpr std::int64_t step_sacks{10};

// Palette harmonizes with the valley frame and avoids highlight gold 0xffd549.
constexpr SDL_Color ink_ivory{0xff, 0xf1, 0xcb, SDL_ALPHA_OPAQUE};
constexpr SDL_Color ink_muted{0x9c, 0xb3, 0xc2, SDL_ALPHA_OPAQUE};
constexpr SDL_Color ink_missing{0xf2, 0xa7, 0x7b, SDL_ALPHA_OPAQUE};

/** @brief Compact 5-by-7 bitmap glyph with the leftmost column in bit 4. */
struct HudGlyph {
  char ch{};
  std::array<Uint8, glyph_rows> rows{};
};

// Complete ASCII subset required for HUD controls, digits and future results.
constexpr HudGlyph hud_atlas[]{{' ', {}},
                               {'+', {0, 4, 4, 31, 4, 4, 0}},
                               {'-', {0, 0, 0, 31, 0, 0, 0}},
                               {'/', {1, 2, 2, 4, 8, 8, 16}},
                               {':', {0, 0, 4, 0, 0, 4, 0}},
                               {'0', {14, 17, 19, 21, 25, 17, 14}},
                               {'1', {4, 12, 4, 4, 4, 4, 14}},
                               {'2', {14, 17, 1, 2, 4, 8, 31}},
                               {'3', {14, 17, 1, 6, 1, 17, 14}},
                               {'4', {2, 6, 10, 18, 31, 2, 2}},
                               {'5', {31, 16, 30, 1, 1, 17, 14}},
                               {'6', {6, 8, 16, 30, 17, 17, 14}},
                               {'7', {31, 1, 2, 4, 8, 8, 8}},
                               {'8', {14, 17, 17, 14, 17, 17, 14}},
                               {'9', {14, 17, 17, 15, 1, 2, 12}},
                               {'A', {14, 17, 17, 31, 17, 17, 17}},
                               {'B', {30, 17, 17, 30, 17, 17, 30}},
                               {'C', {14, 17, 16, 16, 16, 17, 14}},
                               {'D', {28, 18, 17, 17, 17, 18, 28}},
                               {'E', {31, 16, 16, 30, 16, 16, 31}},
                               {'F', {31, 16, 16, 30, 16, 16, 16}},
                               {'G', {14, 17, 16, 23, 17, 17, 15}},
                               {'H', {17, 17, 17, 31, 17, 17, 17}},
                               {'I', {14, 4, 4, 4, 4, 4, 14}},
                               {'K', {17, 18, 20, 24, 20, 18, 17}},
                               {'L', {16, 16, 16, 16, 16, 16, 31}},
                               {'M', {17, 27, 21, 21, 17, 17, 17}},
                               {'N', {17, 25, 21, 19, 17, 17, 17}},
                               {'O', {14, 17, 17, 17, 17, 17, 14}},
                               {'P', {30, 17, 17, 30, 16, 16, 16}},
                               {'R', {30, 17, 17, 30, 20, 18, 17}},
                               {'S', {15, 16, 16, 14, 1, 1, 30}},
                               {'T', {31, 4, 4, 4, 4, 4, 4}},
                               {'U', {17, 17, 17, 17, 17, 17, 14}},
                               {'V', {17, 17, 17, 17, 17, 10, 4}},
                               {'W', {17, 17, 17, 21, 21, 27, 17}},
                               {'Y', {17, 17, 10, 4, 4, 4, 4}},
                               {'a', {0, 0, 14, 1, 15, 17, 15}},
                               {'b', {16, 16, 30, 17, 17, 17, 30}},
                               {'c', {0, 0, 14, 17, 16, 17, 14}},
                               {'d', {1, 1, 15, 17, 17, 17, 15}},
                               {'e', {0, 0, 14, 17, 31, 16, 14}},
                               {'f', {6, 9, 8, 28, 8, 8, 8}},
                               {'g', {0, 0, 15, 17, 15, 1, 14}},
                               {'h', {16, 16, 30, 17, 17, 17, 17}},
                               {'i', {4, 0, 12, 4, 4, 4, 14}},
                               {'k', {16, 16, 18, 20, 24, 20, 18}},
                               {'l', {12, 4, 4, 4, 4, 4, 14}},
                               {'m', {0, 0, 26, 21, 21, 21, 17}},
                               {'n', {0, 0, 30, 17, 17, 17, 17}},
                               {'o', {0, 0, 14, 17, 17, 17, 14}},
                               {'p', {0, 0, 30, 17, 30, 16, 16}},
                               {'r', {0, 0, 22, 25, 16, 16, 16}},
                               {'s', {0, 0, 15, 16, 14, 1, 30}},
                               {'t', {8, 8, 30, 8, 8, 9, 6}},
                               {'u', {0, 0, 17, 17, 17, 19, 13}},
                               {'v', {0, 0, 17, 17, 17, 10, 4}},
                               {'w', {0, 0, 17, 17, 21, 21, 10}},
                               {'x', {0, 0, 17, 10, 4, 10, 17}},
                               {'y', {0, 0, 17, 17, 15, 1, 14}}};

/**
 * @brief Test half-open membership [x, x + w) x [y, y + h).
 * @param rect Axis-aligned logical rectangle.
 * @param x Logical horizontal coordinate.
 * @param y Logical vertical coordinate.
 * @return True if (x, y) lies inside rect.
 */
[[nodiscard]] constexpr bool contains(SDL_FRect rect, float x,
                                      float y) noexcept {
  return x >= rect.x && x < rect.x + rect.w && y >= rect.y &&
         y < rect.y + rect.h;
}

/**
 * @brief Check whether two axis-aligned rectangles overlap.
 * @param a First rectangle.
 * @param b Second rectangle.
 * @return True when their interiors intersect.
 */
[[nodiscard]] constexpr bool overlaps(SDL_FRect a, SDL_FRect b) noexcept {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
         b.y < a.y + a.h;
}

/**
 * @brief Verify at compile time that all HUD rectangles fit inside the bar,
 *        do not overlap each other and stay clear of all map markers/brackets.
 * @return True when the immutable HUD layout satisfies every invariant.
 */
[[nodiscard]] constexpr bool valid_hud_layout() noexcept {
  const auto &bar = winter_hud_layout.bar;
  if (bar.x < 0.0F || bar.y < 0.0F ||
      bar.x + bar.w > static_cast<float>(valley_width) ||
      bar.y + bar.h + 3.0F > static_cast<float>(valley_height)) {
    return false;
  }
  const std::array controls{
      winter_hud_layout.status_badge,    winter_hud_layout.harvest_minus,
      winter_hud_layout.harvest_value,   winter_hud_layout.harvest_plus,
      winter_hud_layout.reserve_minus,   winter_hud_layout.reserve_value,
      winter_hud_layout.reserve_plus,    winter_hud_layout.run_button,
      winter_hud_layout.try_again_button};
  for (std::size_t i = 0; i < controls.size(); ++i) {
    const auto &c = controls[i];
    if (c.w <= 0.0F || c.h <= 0.0F || c.x < bar.x || c.y < bar.y ||
        c.x + c.w > bar.x + bar.w || c.y + c.h > bar.y + bar.h) {
      return false;
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (overlaps(c, controls[j])) {
        return false;
      }
    }
  }
  // Reserve a 12-unit margin around every marker for gold selection brackets.
  const SDL_FRect bar_with_shadow{bar.x, bar.y, bar.w, bar.h + 3.0F};
  for (const auto &marker : valley_layout) {
    const SDL_FRect halo{marker.bounds.x - 12.0F, marker.bounds.y - 12.0F,
                         marker.bounds.w + 24.0F, marker.bounds.h + 24.0F};
    if (overlaps(bar_with_shadow, halo)) {
      return false;
    }
  }
  return true;
}
static_assert(valid_hud_layout(), "Invalid or overlapping winter HUD layout");

/**
 * @brief Snap both glyph dot edges to the output pixel grid without seams.
 * @param x Logical left edge of the dot.
 * @param y Logical top edge of the dot.
 * @param step Logical width and height of one dot.
 * @param scale Output pixels per logical unit on each axis.
 * @return Logical rectangle covering the rounded output pixel interval.
 */
[[nodiscard]] SDL_FRect bitmap_dot(float x, float y, float step,
                                   SDL_FPoint scale) noexcept {
  const float left = std::round(x * scale.x);
  const float top = std::round(y * scale.y);
  const float width = std::round((x + step) * scale.x) - left;
  const float height = std::round((y + step) * scale.y) - top;
  // Bias by 1/8 output pixel so SDL software truncation preserves rounded
  // intervals without shifting hardware pixel centers.
  constexpr float bias{0.125F};
  return {(left + bias) / scale.x, (top + bias) / scale.y,
          (width + bias) / scale.x, (height + bias) / scale.y};
}

/**
 * @brief Query the active letterboxed output scale for edge-snapped HUD text.
 * @param renderer Renderer prepared by draw_valley.
 * @param scale Receives output pixels per logical unit.
 * @return False with an SDL diagnostic if logical output is unavailable/empty.
 */
[[nodiscard]] bool hud_scale(SDL_Renderer &renderer, SDL_FPoint &scale) {
  SDL_FRect output{};
  if (!SDL_GetRenderLogicalPresentationRect(&renderer, &output)) {
    return false;
  }
  if (output.w <= 0.0F || output.h <= 0.0F) {
    return SDL_SetError("Empty winter HUD output");
  }
  scale = {output.w / static_cast<float>(valley_width),
           output.h / static_cast<float>(valley_height)};
  return true;
}

/**
 * @brief Compute the HUD dot size for the current output scale.
 * @param scale Output pixels per logical unit.
 * @return Logical dot width/height clamped between hud_dot and 3 logical units.
 */
[[nodiscard]] float hud_step(SDL_FPoint scale) noexcept {
  return std::clamp(1.0F / std::min(scale.x, scale.y), hud_dot, 3.0F);
}

/**
 * @brief Center a short HUD label inside an axis-aligned control rectangle.
 * @param renderer Logical map renderer.
 * @param rect Enclosing button or value box.
 * @param text Label to draw centered.
 * @param color Ink color.
 * @return False on any SDL drawing error.
 */
[[nodiscard]] bool draw_centered_text(SDL_Renderer &renderer, SDL_FRect rect,
                                      std::string_view text, SDL_Color color) {
  SDL_FPoint scale{};
  if (!hud_scale(renderer, scale)) {
    return false;
  }
  const float step = hud_step(scale);
  const float advance = static_cast<float>(glyph_cols + 1) * step;
  const float text_w = static_cast<float>(text.size()) * advance - step;
  const float text_h = static_cast<float>(glyph_rows) * step;
  const SDL_FPoint origin{rect.x + (rect.w - text_w) / 2.0F,
                          rect.y + (rect.h - text_h) / 2.0F};
  return draw_hud_text(renderer, origin, text, color);
}

/**
 * @brief Paint a filled rectangle with a 2-unit inset border.
 * @param renderer Logical map renderer.
 * @param rect Outer box coordinates.
 * @param border Border color.
 * @param fill Interior fill color.
 * @return False on any SDL error.
 */
[[nodiscard]] bool draw_box(SDL_Renderer &renderer, SDL_FRect rect,
                            SDL_Color border, SDL_Color fill) {
  constexpr float edge{2.0F};
  const SDL_FRect inner{rect.x + edge, rect.y + edge, rect.w - 2.0F * edge,
                        rect.h - 2.0F * edge};
  return SDL_SetRenderDrawColor(&renderer, border.r, border.g, border.b,
                                border.a) &&
         SDL_RenderFillRect(&renderer, &rect) &&
         SDL_SetRenderDrawColor(&renderer, fill.r, fill.g, fill.b, fill.a) &&
         SDL_RenderFillRect(&renderer, &inner);
}

/**
 * @brief Format an optional whole-sack count into a fixed stack buffer.
 * @param value Optional signed sack count from WinterInputDraft.
 * @param buffer Caller-owned stack buffer (at least 16 chars).
 * @return String view into buffer or literal "Missing" when absent.
 */
[[nodiscard]] std::string_view
format_sacks(const std::optional<std::int64_t> value,
             std::array<char, 16> &buffer) noexcept {
  if (!value || *value < 0) {
    return "Missing";
  }
  std::int64_t n = *value;
  std::size_t pos = buffer.size();
  // Emit at least one digit so explicit zero renders as "0".
  do {
    buffer[--pos] = static_cast<char>('0' + (n % 10));
    n /= 10;
  } while (n > 0 && pos > 0U);
  return std::string_view{buffer.data() + pos, buffer.size() - pos};
}

/**
 * @brief Paint one labeled Harvest or Reserve stepper + value group.
 * @param renderer Logical map renderer.
 * @param title Field title painted above the controls.
 * @param minus Left decrement button rectangle.
 * @param box Center editable value box rectangle.
 * @param plus Right increment button rectangle.
 * @param value Current optional sack count.
 * @param paused Whether controls are currently interactive.
 * @param focused Whether this value box owns keyboard focus.
 * @return False on any SDL drawing error.
 */
[[nodiscard]] bool draw_field_group(SDL_Renderer &renderer,
                                    std::string_view title, SDL_FRect minus,
                                    SDL_FRect box, SDL_FRect plus,
                                    std::optional<std::int64_t> value,
                                    bool paused, bool focused) {
  const SDL_Color btn_border = paused ? SDL_Color{0xff, 0xed, 0xb6, 255}
                                      : SDL_Color{0x5f, 0x7c, 0x91, 255};
  const SDL_Color btn_fill = paused ? SDL_Color{0x24, 0x4c, 0x6b, 255}
                                    : SDL_Color{0x1e, 0x35, 0x47, 255};
  const SDL_Color btn_ink = paused ? ink_ivory : ink_muted;
  const SDL_Color box_border = focused  ? SDL_Color{0xff, 0xed, 0xb6, 255}
                               : paused ? SDL_Color{0x83, 0xbc, 0xf4, 255}
                                        : SDL_Color{0x5f, 0x7c, 0x91, 255};
  const SDL_Color box_fill{0x10, 0x26, 0x39, SDL_ALPHA_OPAQUE};
  std::array<char, 16> digits{};
  const std::string_view text = format_sacks(value, digits);
  const SDL_Color value_ink = !value   ? ink_missing
                              : paused ? ink_ivory
                                       : ink_muted;
  return draw_hud_text(renderer, {minus.x, winter_hud_layout.bar.y + 4.0F},
                       title, paused ? ink_ivory : ink_muted) &&
         draw_box(renderer, minus, btn_border, btn_fill) &&
         draw_centered_text(renderer, minus, "-10", btn_ink) &&
         draw_box(renderer, box, box_border, box_fill) &&
         draw_centered_text(renderer, box, text, value_ink) &&
         draw_box(renderer, plus, btn_border, btn_fill) &&
         draw_centered_text(renderer, plus, "+10", btn_ink);
}

/**
 * @brief Paint the Run Winter and Try Again buttons plus inline input error.
 * @param renderer Logical map renderer.
 * @param paused Whether the session can currently submit and run.
 * @param input_error True when a prior submit failed validation while paused.
 * @return False on any SDL drawing error.
 */
[[nodiscard]] bool draw_run_controls(SDL_Renderer &renderer, const bool paused,
                                     const bool input_error) {
  // Use pine green for the primary action while avoiding map highlight gold.
  const SDL_Color border = paused ? SDL_Color{0x86, 0xc8, 0x9e, 255}
                                  : SDL_Color{0x5f, 0x7c, 0x91, 255};
  const SDL_Color fill = paused ? SDL_Color{0x17, 0x3c, 0x2c, 255}
                                : SDL_Color{0x1e, 0x35, 0x47, 255};
  const SDL_Color ink = paused ? ink_ivory : ink_muted;
  // Emphasize Try Again after completion; keep it subtle while paused.
  const SDL_Color reset_border = paused ? SDL_Color{0x83, 0xbc, 0xf4, 255}
                                        : SDL_Color{0xff, 0xed, 0xb6, 255};
  const SDL_Color reset_fill = paused ? SDL_Color{0x1c, 0x3f, 0x5c, 255}
                                      : SDL_Color{0x24, 0x4c, 0x6b, 255};
  const auto &btn = winter_hud_layout.run_button;
  const auto &try_btn = winter_hud_layout.try_again_button;
  if (!draw_box(renderer, btn, border, fill) ||
      !draw_centered_text(renderer, btn, "Run Winter", ink) ||
      !draw_box(renderer, try_btn, reset_border, reset_fill) ||
      !draw_centered_text(renderer, try_btn, "Try Again", ink_ivory)) {
    return false;
  }
  // Place inline error directly above Run Winter on the field-title baseline.
  if (paused && input_error) {
    return draw_hud_text(renderer, {btn.x, winter_hud_layout.bar.y + 4.0F},
                         "Fix missing input", ink_missing);
  }
  return true;
}

/**
 * @brief Reset the winter session to pre-harvest on a primary Try Again click.
 * @param session Active winter session reset with ResetInputs::KeepDraft.
 * @param focused Active control box, cleared on reset.
 * @param input_error Stale inline error indicator, cleared on reset.
 * @return ConsumedChanged when visual state changed, Consumed when already
 *         cleanly paused, or ResetFailed on valley rebuild failure.
 */
[[nodiscard]] WinterHudClickResult
handle_try_again_click(game_core::WinterSession &session,
                       WinterControlField &focused,
                       bool &input_error) noexcept {
  const bool visual_change = session.phase != game_core::WinterPhase::Paused ||
                             session.ledger.has_value() ||
                             session.committed_inputs.has_value() ||
                             focused != WinterControlField::None || input_error;
  if (!game_core::reset_winter_session(session,
                                       game_core::ResetInputs::KeepDraft)) {
    return WinterHudClickResult::ResetFailed;
  }
  focused = WinterControlField::None;
  input_error = false;
  return visual_change ? WinterHudClickResult::ConsumedChanged
                       : WinterHudClickResult::Consumed;
}

/**
 * @brief Submit the current winter session on a primary Run Winter click.
 * @param session Active winter session passed to game_core::run_one_winter.
 * @param focused Active control box, cleared on submit or completion.
 * @param input_error Set on invalid submit and cleared on valid completion.
 * @return Consumed, ConsumedChanged or SeasonFailed.
 */
[[nodiscard]] WinterHudClickResult
handle_run_button_click(game_core::WinterSession &session,
                        WinterControlField &focused,
                        bool &input_error) noexcept {
  switch (game_core::run_one_winter(session)) {
  case game_core::WinterRunStatus::Completed:
    focused = WinterControlField::None;
    input_error = false;
    return WinterHudClickResult::ConsumedChanged;
  case game_core::WinterRunStatus::InvalidInputs: {
    bool changed{false};
    if (focused != WinterControlField::None) {
      focused = WinterControlField::None;
      changed = true;
    }
    if (!input_error) {
      input_error = true;
      changed = true;
    }
    return changed ? WinterHudClickResult::ConsumedChanged
                   : WinterHudClickResult::Consumed;
  }
  case game_core::WinterRunStatus::AlreadyCompleted: {
    bool changed{false};
    if (focused != WinterControlField::None) {
      focused = WinterControlField::None;
      changed = true;
    }
    if (input_error) {
      input_error = false;
      changed = true;
    }
    return changed ? WinterHudClickResult::ConsumedChanged
                   : WinterHudClickResult::Consumed;
  }
  case game_core::WinterRunStatus::SeasonFailed:
    return WinterHudClickResult::SeasonFailed;
  }
  return WinterHudClickResult::SeasonFailed;
}

/**
 * @brief Step one paused draft field by a signed sack delta without inventing
 *        a default when the field is currently missing.
 * @param session Active winter session.
 * @param field Field to edit (Harvest or Reserve).
 * @param delta Signed adjustment (+10 or -10).
 * @return True if the draft value changed.
 */
[[nodiscard]] bool step_field(game_core::WinterSession &session,
                              WinterControlField field,
                              std::int64_t delta) noexcept {
  const auto current = field == WinterControlField::Harvest
                           ? session.draft.harvest
                           : session.draft.reserve_target;
  // Never invent a default value when stepping an explicitly missing field.
  if (!current) {
    return false;
  }
  const std::int64_t next =
      delta < 0 && *current < -delta ? 0 : *current + delta;
  if (next == *current) {
    return false;
  }
  const auto status = field == WinterControlField::Harvest
                          ? game_core::set_winter_harvest(session, next)
                          : game_core::set_winter_reserve_target(session, next);
  return status == game_core::WinterEditStatus::Applied;
}

/**
 * @brief Map an SDL digit keycode (top row or numpad) to 0..9.
 * @param key SDL keycode from SDL_EVENT_KEY_DOWN.
 * @return Digit 0..9 or std::nullopt for non-digit keys.
 */
[[nodiscard]] std::optional<std::int64_t> key_digit(SDL_Keycode key) noexcept {
  if (key >= SDLK_0 && key <= SDLK_9) {
    return static_cast<std::int64_t>(key - SDLK_0);
  }
  switch (key) {
  case SDLK_KP_0:
    return 0;
  case SDLK_KP_1:
    return 1;
  case SDLK_KP_2:
    return 2;
  case SDLK_KP_3:
    return 3;
  case SDLK_KP_4:
    return 4;
  case SDLK_KP_5:
    return 5;
  case SDLK_KP_6:
    return 6;
  case SDLK_KP_7:
    return 7;
  case SDLK_KP_8:
    return 8;
  case SDLK_KP_9:
    return 9;
  default:
    return std::nullopt;
  }
}

} // namespace

bool draw_hud_text(SDL_Renderer &renderer, const SDL_FPoint origin,
                   const std::string_view text, const SDL_Color color) {
  if (text.empty() || text.size() > max_hud_chars) {
    return SDL_SetError("Invalid winter HUD text length");
  }
  SDL_FPoint scale{};
  if (!hud_scale(renderer, scale)) {
    return false;
  }
  const float step = hud_step(scale);
  const float advance = static_cast<float>(glyph_cols + 1) * step;
  std::array<SDL_FRect, max_hud_chars * glyph_cols * glyph_rows> dots{};
  int count{0};
  float x = origin.x;
  for (const char ch : text) {
    const auto *glyph =
        std::find_if(std::begin(hud_atlas), std::end(hud_atlas),
                     [ch](const HudGlyph &entry) { return entry.ch == ch; });
    if (glyph == std::end(hud_atlas)) {
      return SDL_SetError(
          "Unsupported winter HUD glyph %u",
          static_cast<unsigned>(static_cast<unsigned char>(ch)));
    }
    for (int row = 0; row < glyph_rows; ++row) {
      for (int col = 0; col < glyph_cols; ++col) {
        if ((glyph->rows[row] & (1U << (glyph_cols - 1 - col))) != 0U) {
          dots[count++] = bitmap_dot(x + static_cast<float>(col) * step,
                                     origin.y + static_cast<float>(row) * step,
                                     step, scale);
        }
      }
    }
    x += advance;
  }
  if (count == 0) {
    return SDL_SetError("Blank winter HUD text");
  }
  return SDL_SetRenderDrawColor(&renderer, color.r, color.g, color.b,
                                color.a) &&
         SDL_RenderFillRects(&renderer, dots.data(), count);
}

bool draw_winter_controls(SDL_Renderer &renderer,
                          const game_core::WinterSession &session,
                          const WinterControlField focused,
                          const bool input_error) {
  const auto &bar = winter_hud_layout.bar;
  const SDL_FRect shadow{bar.x + 3.0F, bar.y + bar.h, bar.w - 6.0F, 3.0F};
  const bool paused = session.phase == game_core::WinterPhase::Paused;
  const SDL_Color bar_border{0xff, 0xed, 0xb6, SDL_ALPHA_OPAQUE};
  const SDL_Color bar_fill{0x17, 0x37, 0x55, SDL_ALPHA_OPAQUE};
  const SDL_Color badge_border = paused ? SDL_Color{0x83, 0xbc, 0xf4, 255}
                                        : SDL_Color{0x5f, 0x7c, 0x91, 255};
  const SDL_Color badge_fill = paused ? SDL_Color{0x24, 0x43, 0x54, 255}
                                      : SDL_Color{0x2a, 0x3b, 0x47, 255};
  return SDL_SetRenderDrawColor(&renderer, 0x10, 0x26, 0x39,
                                SDL_ALPHA_OPAQUE) &&
         SDL_RenderFillRect(&renderer, &shadow) &&
         draw_box(renderer, bar, bar_border, bar_fill) &&
         draw_box(renderer, winter_hud_layout.status_badge, badge_border,
                  badge_fill) &&
         draw_centered_text(renderer, winter_hud_layout.status_badge,
                            paused ? "PAUSED" : "DONE",
                            paused ? ink_ivory : ink_muted) &&
         draw_field_group(renderer, "Harvest", winter_hud_layout.harvest_minus,
                          winter_hud_layout.harvest_value,
                          winter_hud_layout.harvest_plus, session.draft.harvest,
                          paused,
                          paused && focused == WinterControlField::Harvest) &&
         draw_field_group(renderer, "Reserve", winter_hud_layout.reserve_minus,
                          winter_hud_layout.reserve_value,
                          winter_hud_layout.reserve_plus,
                          session.draft.reserve_target, paused,
                          paused && focused == WinterControlField::Reserve) &&
         draw_run_controls(renderer, paused, input_error);
}

WinterHudClickResult handle_winter_hud_click(const float logical_x,
                                             const float logical_y,
                                             game_core::WinterSession &session,
                                             WinterControlField &focused,
                                             bool &input_error) noexcept {
  if (!contains(winter_hud_layout.bar, logical_x, logical_y)) {
    return WinterHudClickResult::Outside;
  }
  if (contains(winter_hud_layout.run_button, logical_x, logical_y)) {
    return handle_run_button_click(session, focused, input_error);
  }
  if (contains(winter_hud_layout.try_again_button, logical_x, logical_y)) {
    return handle_try_again_click(session, focused, input_error);
  }
  bool changed{false};
  // Ignore all HUD edits once the winter has already completed.
  if (session.phase != game_core::WinterPhase::Paused) {
    if (focused != WinterControlField::None) {
      focused = WinterControlField::None;
      changed = true;
    }
    if (input_error) {
      input_error = false;
      changed = true;
    }
    return changed ? WinterHudClickResult::ConsumedChanged
                   : WinterHudClickResult::Consumed;
  }
  const auto set_focus = [&](const WinterControlField next) {
    if (focused != next) {
      focused = next;
      changed = true;
    }
  };
  const auto apply_step = [&](const WinterControlField field,
                              const std::int64_t delta) {
    set_focus(WinterControlField::None);
    if (step_field(session, field, delta)) {
      input_error = false;
      changed = true;
    }
  };
  if (contains(winter_hud_layout.harvest_value, logical_x, logical_y)) {
    set_focus(WinterControlField::Harvest);
  } else if (contains(winter_hud_layout.reserve_value, logical_x, logical_y)) {
    set_focus(WinterControlField::Reserve);
  } else if (contains(winter_hud_layout.harvest_minus, logical_x, logical_y)) {
    apply_step(WinterControlField::Harvest, -step_sacks);
  } else if (contains(winter_hud_layout.harvest_plus, logical_x, logical_y)) {
    apply_step(WinterControlField::Harvest, step_sacks);
  } else if (contains(winter_hud_layout.reserve_minus, logical_x, logical_y)) {
    apply_step(WinterControlField::Reserve, -step_sacks);
  } else if (contains(winter_hud_layout.reserve_plus, logical_x, logical_y)) {
    apply_step(WinterControlField::Reserve, step_sacks);
  } else {
    set_focus(WinterControlField::None);
  }
  return changed ? WinterHudClickResult::ConsumedChanged
                 : WinterHudClickResult::Consumed;
}

bool handle_winter_hud_key(const SDL_Keycode key,
                           game_core::WinterSession &session,
                           WinterControlField &focused,
                           bool &input_error) noexcept {
  if (session.phase != game_core::WinterPhase::Paused) {
    bool changed{false};
    if (focused != WinterControlField::None) {
      focused = WinterControlField::None;
      changed = true;
    }
    if (input_error) {
      input_error = false;
      changed = true;
    }
    return changed;
  }
  if (focused == WinterControlField::None) {
    return false;
  }
  if (key == SDLK_ESCAPE) {
    focused = WinterControlField::None;
    return true;
  }
  const auto current = focused == WinterControlField::Harvest
                           ? session.draft.harvest
                           : session.draft.reserve_target;
  const auto write_value = [&](const std::optional<std::int64_t> next) {
    const auto status =
        focused == WinterControlField::Harvest
            ? game_core::set_winter_harvest(session, next)
            : game_core::set_winter_reserve_target(session, next);
    if (status == game_core::WinterEditStatus::Applied) {
      // Editing a field clears any stale submit validation error.
      input_error = false;
      return true;
    }
    return false;
  };
  if (key == SDLK_BACKSPACE) {
    if (!current) {
      return false;
    }
    // Deleting the last digit clears to std::nullopt, distinct from zero.
    const std::optional<std::int64_t> next =
        *current < 10 ? std::nullopt
                      : std::optional<std::int64_t>{*current / 10};
    return write_value(next);
  }
  const auto digit = key_digit(key);
  if (!digit) {
    return false;
  }
  // Safe in signed 64-bit because current <= UINT32_MAX (4.29e9 * 10 < 9.2e18).
  const std::int64_t next =
      (!current || *current == 0) ? *digit : (*current * 10 + *digit);
  if (current && *current == next) {
    return false;
  }
  return write_value(next);
}

} // namespace platform_sdl3
