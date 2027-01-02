#include "valley_labels.hpp"
#include "valley_view.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using game_core::RegionId;
using game_core::World;
using platform_sdl3::draw_labels;
using platform_sdl3::draw_valley;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

// Pin the plaque, type and selection colors independently of the renderer.
constexpr Uint32 navy{0x173755};
constexpr Uint32 ivory{0xfff1cb};
constexpr Uint32 gold{0xffd549};

/** @brief Independent whole-word masks, marker centers and first letter
 * positions. */
struct Word {
  RegionId id{};
  SDL_Point center{};
  SDL_Point origin{};  // In the map's 320 by 180 artwork grid.
  SDL_Point compact{}; // In output pixels on the 240 by 180 window.
  std::array<std::string_view, 7> lines{}; // Seven rows including ascenders.
};

// A hash is a lit dot. Spaces separate the letters. The sixth cell in the
// last word is entirely blank, including its normal inter-letter gap.
constexpr Word words[]{
    // Reedbank
    {{1U},
     {162, 177},
     {30, 81},
     {17, 82},
     {"####. ..... ..... ....# #.... ..... ..... #....",
      "#...# ..... ..... ....# #.... ..... ..... #....",
      "#...# .###. .###. .#### ####. .###. ####. #..#.",
      "####. #...# #...# #...# #...# ....# #...# #.#..",
      "#.#.. ##### ##### #...# #...# .#### #...# ##...",
      "#..#. #.... #.... #...# #...# #...# #...# #.#..",
      "#...# .###. .###. .#### ####. .#### #...# #..#."}},
    // Crosswater
    {{2U},
     {462, 240},
     {124, 102},
     {86, 98},
     {".###. ..... ..... ..... ..... ..... ..... .#... ..... .....",
      "#...# ..... ..... ..... ..... ..... ..... .#... ..... .....",
      "#.... #.##. .###. .#### .#### #...# .###. ####. .###. #.##.",
      "#.... ##..# #...# #.... #.... #...# ....# .#... #...# ##..#",
      "#.... #.... #...# .###. .###. #.#.# .#### .#... ##### #....",
      "#...# #.... #...# ....# ....# #.#.# #...# .#..# #.... #....",
      ".###. #.... .###. ####. ####. .#.#. .#### ..##. .###. #...."}},
    // Ironfell
    {{3U},
     {789, 165},
     {239, 77},
     {173, 79},
     {".###. ..... ..... ..... ..##. ..... .##.. .##..",
      "..#.. ..... ..... ..... .#..# ..... ..#.. ..#..",
      "..#.. #.##. .###. ####. .#... .###. ..#.. ..#..",
      "..#.. ##..# #...# #...# ###.. #...# ..#.. ..#..",
      "..#.. #.... #...# #...# .#... ##### ..#.. ..#..",
      "..#.. #.... #...# #...# .#... #.... ..#.. ..#..",
      ".###. #.... .###. #...# .#... .###. .###. .###."}},
    // South Ford
    {{4U},
     {597, 399},
     {169, 155},
     {119, 137},
     {".#### ..... ..... .#... #.... ..... ##### ..... ..... ....#",
      "#.... ..... ..... .#... #.... ..... #.... ..... ..... ....#",
      "#.... .###. #...# ####. ####. ..... #.... .###. #.##. .####",
      ".###. #...# #...# .#... #...# ..... ####. #...# ##..# #...#",
      "....# #...# #...# .#... #...# ..... #.... #...# #.... #...#",
      "....# #...# #..## .#..# #...# ..... #.... #...# #.... #...#",
      "####. .###. .##.# ..##. #...# ..... #.... .###. #.... .####"}}};

/** @brief Output dimensions and independently expected map viewport. */
struct Output {
  int width{};
  int height{};
  int left{};
  int top{};
  int map_width{};
  int map_height{};
};

/**
 * @brief Read one flushed RGB pixel using SDL format conversion.
 * @param image Software renderer target.
 * @param x Output column.
 * @param y Output row.
 * @return Packed RGB, or no value on readback failure.
 */
[[nodiscard]] std::optional<Uint32> pixel(SDL_Surface &image, int x, int y) {
  Uint8 r{0U};
  Uint8 g{0U};
  Uint8 b{0U};
  if (!SDL_ReadSurfacePixel(&image, x, y, &r, &g, &b, nullptr)) {
    std::cerr << "Readback failed at " << x << ", " << y << '\n';
    return std::nullopt;
  }
  return (Uint32{r} << 16U) | (Uint32{g} << 8U) | Uint32{b};
}

/**
 * @brief Compare every dot and gap against an independent picture of a name.
 * @param image Flushed, labeled output.
 * @param out Expected map projection, including the compact window.
 * @param word Reference picture with both origins.
 * @return False if any covered pixel differs or cannot be read.
 */
[[nodiscard]] bool check_word(SDL_Surface &image, Output out,
                              const Word &word) {
  // The compact layout keeps a full pixel per dot by widening the plaques.
  const auto origin = out.width == 240 ? word.compact : word.origin;
  // Round positive rational edges to nearest, independently of SDL floats.
  const auto column = [out](int i) {
    return out.width == 240 ? i : out.left + (i * out.map_width + 160) / 320;
  };
  const auto scanline = [out](int i) {
    return out.width == 240 ? i : out.top + (i * out.map_height + 90) / 180;
  };
  int row{origin.y};
  for (const auto line : word.lines) {
    int col{origin.x};
    for (const char bit : line) {
      const auto expected = bit == '#' ? ivory : navy;
      for (int y = scanline(row); y < scanline(row + 1); ++y) {
        for (int x = column(col); x < column(col + 1); ++x) {
          if (pixel(image, x, y) != expected) {
            std::cerr << "Label " << word.id.value << " mismatch at " << x
                      << ", " << y << " on " << out.width << " x " << out.height
                      << '\n';
            return false;
          }
        }
      }
      ++col;
    }
    ++row;
  }
  return true;
}

/**
 * @brief Compare flushed, tightly packed reference frames.
 * @param image Current software surface.
 * @param expected Saved duplicate of the same surface.
 * @return True for identical layouts and all pixel bytes.
 */
[[nodiscard]] bool same(SDL_Surface &image, SDL_Surface &expected) {
  return image.pitch == expected.pitch && image.h == expected.h &&
         SDL_memcmp(image.pixels, expected.pixels,
                    static_cast<std::size_t>(image.pitch) *
                        static_cast<std::size_t>(image.h)) == 0;
}

/**
 * @brief Reject bad data before any label or bracket reaches the map.
 * @param renderer Renderer after the map pass.
 * @param image Current output with no names.
 * @param world Complete valley to use for otherwise valid cases.
 * @return False on a missing diagnostic, partial output or failed recovery.
 */
[[nodiscard]] bool invalid_inputs(SDL_Renderer &renderer, SDL_Surface &image,
                                  const World &world) {
  const Surface bare{SDL_DuplicateSurface(&image), SDL_DestroySurface};
  if (!bare) {
    return false;
  }
  // Every rejection must have its own diagnostic and preserve the bare map.
  const auto rejected = [&](bool result, std::string_view reason) {
    const bool ok = !result &&
                    std::string_view{SDL_GetError()}.find(reason) !=
                        std::string_view::npos &&
                    SDL_FlushRenderer(&renderer) && same(image, *bare);
    if (ok) {
      SDL_ClearError();
    }
    return ok;
  };
  SDL_ClearError();
  if (!rejected(draw_labels(renderer, world, RegionId{}), "selection 0") ||
      !rejected(draw_labels(renderer, world, RegionId{99U}), "selection 99")) {
    return false;
  }
  // Reject a missing last site even if all three preceding names are valid.
  World missing{};
  for (const auto &word : words) {
    if (word.id.value != 4U &&
        missing.records.add_region(word.id) != game_core::RecordStatus::Added) {
      return false;
    }
  }
  if (!rejected(draw_labels(renderer, missing, RegionId{4U}), "site 4") ||
      !rejected(draw_labels(renderer, missing, std::nullopt), "site 4")) {
    return false;
  }
  // Exercise the final glyph, an empty plate and the first overlong name.
  auto sites = game_core::alder_valley::locations;
  const auto reject_name = [&](std::string_view name, std::string_view reason) {
    sites.back().name = name;
    return rejected(platform_sdl3::detail::draw_site_labels(renderer, world,
                                                            words[0].id, sites),
                    reason);
  };
  return reject_name("South For?", "Unsupported valley glyph") &&
         reject_name("", "length") && reject_name(" ", "Blank") &&
         reject_name("South Fords", "length");
}

/**
 * @brief Match every corner and require all other pixels to stay unchanged.
 * @param image Selected reference frame.
 * @param plain Saved frame without selection.
 * @param center Center of the selected marker.
 * @return False on unexpected ink, read failure or damaged underlying artwork.
 */
[[nodiscard]] bool check_brackets(SDL_Surface &image, SDL_Surface &plain,
                                  SDL_Point center) {
  for (int y = 0; y < image.h; ++y) {
    for (int x = 0; x < image.w; ++x) {
      // Reflect each quadrant about the half-open center. The L-shaped gold
      // arms reach 30 to 51 units from center, with a three-unit navy edge.
      const int dx = x < center.x ? center.x - x - 1 : x - center.x;
      const int dy = y < center.y ? center.y - y - 1 : y - center.y;
      const auto original = pixel(plain, x, y);
      if (!original || *original == gold) {
        std::cerr << "Invalid unselected frame\n";
        return false;
      }
      auto expected = *original;
      if (dx >= 30 && dy >= 30 && dx < 51 && dy < 51 &&
          (dx >= 45 || dy >= 45)) {
        expected = gold;
      } else if (dx >= 27 && dy >= 27 && dx < 54 && dy < 54 &&
                 (dx >= 42 || dy >= 42)) {
        expected = navy;
      }
      if (pixel(image, x, y) != expected) {
        std::cerr << "Selection mismatch at " << x << ", " << y << '\n';
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Move the brackets through the towns and the vacant crossing.
 * @param renderer Software renderer in logical map space.
 * @param image Labeled output with no selection.
 * @param world Snapshot for each replay.
 * @return False for stale brackets, changed names or replay differences.
 */
[[nodiscard]] bool check_selection(SDL_Renderer &renderer, SDL_Surface &image,
                                   const World &world) {
  const Surface plain{SDL_DuplicateSurface(&image), SDL_DestroySurface};
  if (!plain) {
    return false;
  }
  for (const auto &word : words) {
    if (!draw_valley(renderer, world) ||
        !draw_labels(renderer, world, word.id) ||
        !SDL_FlushRenderer(&renderer) ||
        !check_brackets(image, *plain, word.center)) {
      return false;
    }
  }
  // Clearing selection must reproduce the original image byte for byte.
  if (!draw_valley(renderer, world) ||
      !draw_labels(renderer, world, std::nullopt) ||
      !SDL_FlushRenderer(&renderer) || !same(image, *plain)) {
    return false;
  }
  // Swapping the first and last records must not move their labels.
  auto sites = game_core::alder_valley::locations;
  std::swap(sites.front(), sites.back());
  return draw_valley(renderer, world) &&
         platform_sdl3::detail::draw_site_labels(renderer, world, std::nullopt,
                                                 sites) &&
         SDL_FlushRenderer(&renderer) && same(image, *plain);
}

/**
 * @brief Exercise the production map and overlay passes on a real SDL surface.
 * @param world Read-only valley.
 * @param out Output shape and expected projection.
 * @return False on SDL failure or incorrect pixels.
 */
[[nodiscard]] bool check_output(const World &world, Output out) {
  const Surface image{
      SDL_CreateSurface(out.width, out.height, SDL_PIXELFORMAT_XRGB8888),
      SDL_DestroySurface};
  if (!image) {
    return false;
  }
  const Renderer renderer{SDL_CreateSoftwareRenderer(image.get()),
                          SDL_DestroyRenderer};
  if (!renderer || !draw_valley(*renderer, world) ||
      !SDL_FlushRenderer(renderer.get())) {
    return false;
  }
  // Test rejection against an unlabeled canvas before recovering on the same
  // renderer.
  if (out.width == 960 && !invalid_inputs(*renderer, *image, world)) {
    std::cerr << "Bad label input was not rejected cleanly\n";
    return false;
  }
  if (!draw_labels(*renderer, world, std::nullopt) ||
      !SDL_FlushRenderer(renderer.get())) {
    return false;
  }
  for (const auto &word : words) {
    if (!check_word(*image, out, word)) {
      return false;
    }
  }
  // Pin the three roofs and water inside the vacant diamond before selection.
  return out.width != 960 || (pixel(*image, 162, 165) == 0xff8458 &&
                              pixel(*image, 462, 228) == 0x5cbddc &&
                              pixel(*image, 789, 153) == 0xc28acb &&
                              pixel(*image, 597, 399) == 0x2487a6 &&
                              pixel(*image, 597, 366) == 0xffedb6 &&
                              check_selection(*renderer, *image, world));
}

/**
 * @brief Compare the simulation and all registered sites after rendering.
 * @param actual Snapshot used for the map and labels.
 * @param before Pristine copy.
 * @return False if any world state or future random sequence differs.
 */
[[nodiscard]] bool unchanged(const World &actual, const World &before) {
  for (const auto &word : words) {
    const auto now = actual.records.settlement_in(word.id);
    const auto prior = before.records.settlement_in(word.id);
    if (!actual.records.region(word.id) ||
        now.has_value() != prior.has_value() ||
        (now && (now->id.value != prior->id.value ||
                 now->owner.value != prior->owner.value ||
                 !actual.records.civilization(now->owner)))) {
      return false;
    }
  }
  return actual.records.region_count() == before.records.region_count() &&
         actual.records.settlement_count() ==
             before.records.settlement_count() &&
         actual.records.civilization_count() ==
             before.records.civilization_count() &&
         actual.population == before.population && actual.seed == before.seed &&
         actual.random_engine == before.random_engine &&
         game_core::compare_dates(actual.date, before.date) ==
             game_core::DateOrder::Same;
}

} // namespace

/**
 * @brief Verify complete names, spacing, rejection and selection independently
 * of a window.
 * @return EXIT_SUCCESS only if all rendering and replay checks pass.
 */
int main(int, char **) {
  const auto valley = game_core::make_alder_valley(World{}.seed);
  if (!valley) {
    std::cerr << "Valley setup failed\n";
    return EXIT_FAILURE;
  }
  const auto &world = valley->world;
  const auto before = world;
  // Reference, wide fractional zoom, tall letterbox and the narrow window
  // used by window_lifecycle. The compact origins already include its bars.
  // At height 600, the 16:9 map spans 1066 pixels, leaving 187 on each side.
  if (!check_output(world, {960, 540, 0, 0, 960, 540}) ||
      !check_output(world, {1440, 600, 187, 0, 1066, 600}) ||
      !check_output(world, {640, 640, 0, 140, 640, 360}) ||
      !check_output(world, {240, 180, 0, 22, 240, 135}) ||
      !unchanged(world, before)) {
    std::cerr << "Town label or replay check failed: " << SDL_GetError()
              << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
