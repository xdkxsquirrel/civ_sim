#include "valley_labels.hpp"

#include "valley_view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <string_view>

namespace platform_sdl3 {
namespace {

// Match the three logical units per pixel in the map artwork. A blank column
// after each five-column glyph keeps neighboring letters visually separate.
constexpr float dot{3.0F};
constexpr int columns{5};
constexpr int rows{7};
// Crosswater and South Ford both occupy ten cells, including the space.
constexpr std::size_t max_letters{10U};

/** @brief Original 5-by-7 bitmap with the leftmost dot in bit four. */
struct Glyph {
  char letter{};
  std::array<Uint8, rows> bits{};
};

// Lowercase bodies use the last five rows, leaving two for ascenders.
constexpr Glyph atlas[]{{' ', {}},
                        {'C', {14, 17, 16, 16, 16, 17, 14}},
                        {'F', {31, 16, 16, 30, 16, 16, 16}},
                        {'I', {14, 4, 4, 4, 4, 4, 14}},
                        {'R', {30, 17, 17, 30, 20, 18, 17}},
                        {'S', {15, 16, 16, 14, 1, 1, 30}},
                        {'a', {0, 0, 14, 1, 15, 17, 15}},
                        {'b', {16, 16, 30, 17, 17, 17, 30}},
                        {'d', {1, 1, 15, 17, 17, 17, 15}},
                        {'e', {0, 0, 14, 17, 31, 16, 14}},
                        {'f', {6, 9, 8, 28, 8, 8, 8}},
                        {'h', {16, 16, 30, 17, 17, 17, 17}},
                        {'k', {16, 16, 18, 20, 24, 20, 18}},
                        {'l', {12, 4, 4, 4, 4, 4, 14}},
                        {'n', {0, 0, 30, 17, 17, 17, 17}},
                        {'o', {0, 0, 14, 17, 17, 17, 14}},
                        {'r', {0, 0, 22, 25, 16, 16, 16}},
                        {'s', {0, 0, 15, 16, 14, 1, 30}},
                        {'t', {8, 8, 30, 8, 8, 9, 6}},
                        {'u', {0, 0, 17, 17, 17, 19, 13}},
                        {'w', {0, 0, 17, 17, 21, 21, 10}}};

/** @brief A nameplate and its worst-case batch of fully inked glyphs. */
struct Caption {
  SDL_FRect plate{};
  std::array<SDL_FRect, max_letters * columns * rows> dots{};
  int count{};
};

/**
 * @brief Snap both edges to the same grid so fractional zoom leaves no seams.
 * @param x Logical left edge of the font pixel.
 * @param y Logical top edge of the font pixel.
 * @param step Logical width and height of the font pixel.
 * @param scale Output pixels per logical unit on each axis.
 * @return Logical rectangle covering the rounded output interval.
 */
[[nodiscard]] SDL_FRect bitmap_dot(float x, float y, float step,
                                   SDL_FPoint scale) {
  const float left = std::round(x * scale.x);
  const float top = std::round(y * scale.y);
  const float width = std::round((x + step) * scale.x) - left;
  const float height = std::round((y + step) * scale.y) - top;
  // SDL software truncates each scaled component independently. Bias by an
  // eighth of an output pixel to survive roundoff without crossing a pixel
  // center on hardware (the far edge moves by at most a quarter pixel).
  constexpr float bias{0.125F};
  return {(left + bias) / scale.x, (top + bias) / scale.y,
          (width + bias) / scale.x, (height + bias) / scale.y};
}

/**
 * @brief Lay out a complete name before any renderer writes.
 * @param caption Empty batch to populate.
 * @param bounds Marker to center above the name.
 * @param name Case-sensitive location name.
 * @param scale Physical scale of the current letterboxed map.
 * @return False with an SDL diagnostic on an invalid name or unsupported glyph.
 */
[[nodiscard]] bool prepare(Caption &caption, SDL_FRect bounds,
                           std::string_view name, SDL_FPoint scale) {
  if (name.empty() || name.size() > max_letters) {
    return SDL_SetError("Invalid valley label length");
  }
  // Four logical units give one full output pixel on the 240-wide window.
  // Cap the width there to keep ten-letter plaques clear of nearby sites.
  const float step = std::clamp(1.0F / std::min(scale.x, scale.y), dot, 4.0F);
  const float advance = (columns + 1) * step;
  // A five-dot gap clears the selection brackets. Center the variable-width
  // plaque with four dots of side padding, excluding the last blank column.
  const float width = static_cast<float>(name.size()) * advance;
  float x = bounds.x + (bounds.w - width) / 2.0F;
  // Keep the plate height fixed at seven rows plus two three-dot margins.
  caption.plate = {x - 4 * dot, bounds.y + bounds.h + 5 * dot,
                   width - step + 8 * dot, (rows + 6) * dot};
  const float y = caption.plate.y + (caption.plate.h - rows * step) / 2.0F;
  for (const char letter : name) {
    const auto *glyph = std::find_if(
        std::begin(atlas), std::end(atlas),
        [letter](const Glyph &entry) { return entry.letter == letter; });
    if (glyph == std::end(atlas)) {
      return SDL_SetError(
          "Unsupported valley glyph %u",
          static_cast<unsigned>(static_cast<unsigned char>(letter)));
    }
    // Each bit can add at most one rectangle to the fixed batch.
    for (int row = 0; row < rows; ++row) {
      for (int col = 0; col < columns; ++col) {
        if ((glyph->bits[row] & (1U << (columns - 1 - col))) != 0U) {
          caption.dots[caption.count++] =
              bitmap_dot(x + col * step, y + row * step, step, scale);
        }
      }
    }
    x += advance;
  }
  return caption.count > 0 || SDL_SetError("Blank valley label");
}

/**
 * @brief Paint a stepped navy plaque with a lower shadow and ivory lettering.
 * @param renderer Map renderer in logical coordinates.
 * @param caption Validated name and plate geometry.
 * @return False on the first SDL failure.
 */
[[nodiscard]] bool paint(SDL_Renderer &renderer, const Caption &caption) {
  const auto &p = caption.plate;
  // Overlapping strips cut two-pixel corners, echoing the pixel-art map.
  const SDL_FRect face[]{{p.x + 2 * dot, p.y, p.w - 4 * dot, p.h},
                         {p.x + dot, p.y + dot, p.w - 2 * dot, p.h - 2 * dot},
                         {p.x, p.y + 2 * dot, p.w, p.h - 4 * dot}};
  const SDL_FRect shadow{p.x + 2 * dot, p.y + p.h, p.w - 4 * dot, dot};
  return SDL_SetRenderDrawColor(&renderer, 0x10, 0x26, 0x39, 255) &&
         SDL_RenderFillRect(&renderer, &shadow) &&
         SDL_SetRenderDrawColor(&renderer, 0x17, 0x37, 0x55, 255) &&
         SDL_RenderFillRects(&renderer, face,
                             static_cast<int>(std::size(face))) &&
         SDL_SetRenderDrawColor(&renderer, 0xff, 0xf1, 0xcb, 255) &&
         SDL_RenderFillRects(&renderer, caption.dots.data(), caption.count);
}

/**
 * @brief Bracket all four corners without covering the marker or vacancy cue.
 * @param renderer Logical map renderer.
 * @param bounds Marker footprint for the selected region.
 * @return False on any SDL error.
 */
[[nodiscard]] bool highlight(SDL_Renderer &renderer, SDL_FRect bounds) {
  // Two seven-dot arms per corner. Surround the gold strokes with a one-dot
  // navy keyline to keep the shape visible on light banks and dark water.
  std::array<SDL_FRect, 8> arms{};
  std::size_t i{0U};
  for (const bool left : {true, false}) {
    for (const bool top : {true, false}) {
      const float x = left ? bounds.x - 3 * dot : bounds.x + bounds.w + dot;
      const float y = top ? bounds.y - 3 * dot : bounds.y + bounds.h + dot;
      arms[i++] = {left ? x : x - 5 * dot, y, 7 * dot, 2 * dot};
      arms[i++] = {x, top ? y : y - 5 * dot, 2 * dot, 7 * dot};
    }
  }
  auto outline = arms;
  for (auto &r : outline) {
    r = {r.x - dot, r.y - dot, r.w + 2 * dot, r.h + 2 * dot};
  }
  const int count = static_cast<int>(arms.size());
  return SDL_SetRenderDrawColor(&renderer, 0x17, 0x37, 0x55, 255) &&
         SDL_RenderFillRects(&renderer, outline.data(), count) &&
         SDL_SetRenderDrawColor(&renderer, 0xff, 0xd5, 0x49, 255) &&
         SDL_RenderFillRects(&renderer, arms.data(), count);
}

} // namespace

bool detail::draw_site_labels(
    SDL_Renderer &renderer, const game_core::World &world,
    std::optional<game_core::RegionId> selected,
    decltype(game_core::alder_valley::locations) &sites) {
  SDL_FRect output{};
  if (!SDL_GetRenderLogicalPresentationRect(&renderer, &output)) {
    return false;
  }
  if (output.w <= 0 || output.h <= 0) {
    return SDL_SetError("Empty valley label output");
  }
  const SDL_FPoint scale{output.w / valley_width, output.h / valley_height};
  std::array<Caption, valley_layout.size()> captions{};
  const SiteMarker *choice{nullptr};
  // Resolve by stable ID. A vacant ford still needs a name and can be selected.
  for (std::size_t i = 0; i < valley_layout.size(); ++i) {
    const auto &marker = valley_layout[i];
    const auto site =
        std::find_if(sites.begin(), sites.end(), [&marker](const auto &s) {
          return s.region.value == marker.region.value;
        });
    if (site == sites.end() || !world.records.region(marker.region)) {
      return SDL_SetError("Missing valley label site %u",
                          static_cast<unsigned>(marker.region.value));
    }
    if (!prepare(captions[i], marker.bounds, site->name, scale)) {
      return false;
    }
    if (selected && selected->value == marker.region.value) {
      choice = &marker;
    }
  }
  // Zero and unknown IDs are errors, distinct from a deliberate empty choice.
  if (selected && choice == nullptr) {
    return SDL_SetError("Invalid valley selection %u",
                        static_cast<unsigned>(selected->value));
  }
  for (const auto &caption : captions) {
    if (!paint(renderer, caption)) {
      return false;
    }
  }
  return choice == nullptr || highlight(renderer, choice->bounds);
}

bool draw_labels(SDL_Renderer &renderer, const game_core::World &world,
                 std::optional<game_core::RegionId> selected) {
  return detail::draw_site_labels(renderer, world, selected,
                                  game_core::alder_valley::locations);
}

} // namespace platform_sdl3
