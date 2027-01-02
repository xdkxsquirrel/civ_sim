#include "valley_view.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string_view>

namespace {

using game_core::World;
using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

/** @brief Independent expected origin and pixel scale for one output shape. */
struct Output {
  int width{};
  int height{};
  int left{};
  int top{};
  int zoom{};
};

/** @brief An independently chosen pixel in the 320 by 180 illustration. */
struct Sample {
  int x{};
  int y{};
  Uint32 color{};
};

/**
 * @brief Read a pixel using SDL's surface format conversion.
 * @param image Flushed software output.
 * @param x Output column.
 * @param y Output row.
 * @return Packed RGB or no value on read failure.
 */
[[nodiscard]] std::optional<Uint32> pixel(SDL_Surface &image, int x, int y) {
  Uint8 r{0U};
  Uint8 g{0U};
  Uint8 b{0U};
  if (!SDL_ReadSurfacePixel(&image, x, y, &r, &g, &b, nullptr)) {
    std::cerr << "Readback failed at " << x << ", " << y << '\n';
    return std::nullopt;
  }
  // Pack the three 8-bit channels in display order, independent of endianness.
  return (Uint32{r} << 16U) | (Uint32{g} << 8U) | Uint32{b};
}

/**
 * @brief Pin the river, buildings and open crossing at each output size.
 * @param image Rendered starting map.
 * @param out Expected projection, independent of the production layout.
 * @return False on a missing feature, incorrect margin or failed read.
 */
[[nodiscard]] bool check_map(SDL_Surface &image, Output out) {
  constexpr Sample samples[]{
      // Each occupied marker has a distinctive roof and a cream facade.
      {54, 55, 0xff8458},
      {54, 59, 0xffedb6},
      {154, 76, 0x5cbddc},
      {154, 80, 0xffedb6},
      {263, 51, 0xc28acb},
      {263, 55, 0xffedb6},
      // The open diamond has two visible tips with water in the middle.
      {188, 133, 0xffedb6},
      {199, 122, 0xffedb6},
      {199, 133, 0x2487a6},
      // Both reaches of the river, the east bend, meadow and western fields.
      {10, 32, 0x2487a6},
      {294, 90, 0x2487a6},
      {235, 112, 0x2487a6},
      {111, 102, 0x95bf70},
      {50, 110, 0xe2af51},
      // Ferry strokes on opposite sides of the port and the outer frame.
      {103, 69, 0xffc454},
      {211, 68, 0xffc454},
      {0, 0, 0x173755},
      {319, 179, 0x173755}};
  for (const auto &sample : samples) {
    const int x = out.left + sample.x * out.zoom;
    const int y = out.top + sample.y * out.zoom;
    if (pixel(image, x, y) != sample.color) {
      std::cerr << "Incorrect map pixel at " << x << ", " << y << " on "
                << out.width << " x " << out.height << '\n';
      return false;
    }
  }
  // The contrasting clear color must survive outside the map.
  if (out.left > 0 && (pixel(image, out.left - 1, 0) != 0x381741 ||
                       pixel(image, out.width - out.left, 0) != 0x381741)) {
    return false;
  }
  return out.top == 0 || (pixel(image, 0, out.top - 1) == 0x381741 &&
                          pixel(image, 0, out.height - out.top) == 0x381741);
}

/**
 * @brief Check the complete ferry footprint, including the absence of
 * shortcuts.
 * @param image Reference-size map.
 * @return False for a missing or extra amber stroke or failed read.
 */
[[nodiscard]] bool check_routes(SDL_Surface &image) {
  // Upper-left corners of the visible dashes on each bank of Crosswater.
  // The last dash is partly hidden by the Ironfell marker.
  constexpr SDL_Point dashes[]{{70, 62},  {78, 64},  {86, 65},  {94, 67},
                               {102, 69}, {110, 70}, {118, 72}, {126, 74},
                               {134, 75}, {170, 77}, {178, 75}, {186, 73},
                               {194, 71}, {202, 69}, {210, 68}, {218, 66},
                               {226, 64}, {234, 62}, {242, 60}, {250, 58}};
  for (int y = 0; y < 180; ++y) {
    for (int x = 0; x < 320; ++x) {
      bool expected{false};
      // Full dashes are four by two texels. Only one column of the last
      // remains.
      for (const auto &d : dashes) {
        const int length = d.x == 250 ? 1 : 4;
        if (x >= d.x && x < d.x + length && y >= d.y && y < d.y + 2) {
          expected = true;
          break;
        }
      }
      // Sample the center of every three-pixel cell, including the empty ford.
      const auto color = pixel(image, x * 3 + 1, y * 3 + 1);
      if (!color || (*color == 0xffc454) != expected) {
        std::cerr << "Ferry mismatch at " << x << ", " << y << '\n';
        return false;
      }
    }
  }
  return true;
}

/**
 * @brief Verify redraws, late validation failures and independent occupancy.
 * @param renderer Software renderer on the reference canvas.
 * @param image Original output surface.
 * @param world Unchanged founding world.
 * @return False on a partial frame, wrong occupancy or replay difference.
 */
[[nodiscard]] bool check_copy(SDL_Renderer &renderer, SDL_Surface &image,
                              const World &world) {
  const Surface original{SDL_DuplicateSurface(&image), SDL_DestroySurface};
  if (!original) {
    return false;
  }
  // Leave only the last region unregistered to test a late validation failure.
  World missing{};
  for (const auto &site : game_core::alder_valley::locations) {
    if (site.region.value != game_core::alder_valley::south_ford.value &&
        missing.records.add_region(site.region) !=
            game_core::RecordStatus::Added) {
      return false;
    }
  }
  // The tightly packed 32-bit reference surface has no row padding.
  const auto bytes =
      static_cast<std::size_t>(image.pitch) * static_cast<std::size_t>(image.h);
  SDL_ClearError();
  if (original->pitch != image.pitch ||
      platform_sdl3::draw_valley(renderer, missing) ||
      std::string_view{SDL_GetError()}.find("region 4") ==
          std::string_view::npos ||
      !SDL_FlushRenderer(&renderer) ||
      SDL_memcmp(image.pixels, original->pixels, bytes) != 0) {
    std::cerr << "Incomplete valley was not rejected atomically\n";
    return false;
  }
  // Discard only the expected rejection diagnostic before the next SDL call.
  SDL_ClearError();
  // Crosswater founds town four on a copy. Only the ford changes appearance.
  auto copy = world;
  if (copy.records.place_settlement(
          {{4U}, game_core::alder_valley::south_ford, {2U}}) !=
          game_core::PlacementStatus::Placed ||
      !platform_sdl3::draw_valley(renderer, copy) ||
      !SDL_FlushRenderer(&renderer) || pixel(image, 597, 399) != 0xffedb6 ||
      pixel(image, 597, 387) != 0xff8458) {
    std::cerr << "Settled ford missing\n";
    return false;
  }
  // Compare every pixel outside the ford's 84-unit marker box.
  for (int y = 0; y < image.h; ++y) {
    for (int x = 0; x < image.w; ++x) {
      if (x >= 555 && x < 639 && y >= 357 && y < 441) {
        continue;
      }
      const auto color = pixel(image, x, y);
      if (!color || pixel(*original, x, y) != color) {
        std::cerr << "Unexpected change outside South Ford at " << x << ", "
                  << y << '\n';
        return false;
      }
    }
  }
  return platform_sdl3::draw_valley(renderer, world) &&
         SDL_FlushRenderer(&renderer) &&
         SDL_memcmp(image.pixels, original->pixels, bytes) == 0;
}

/**
 * @brief Draw the real valley into an independent software surface.
 * @param world Starting simulation to display.
 * @param out Expected sizing for this case.
 * @return False on an SDL error or mismatched frame.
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
  // Clear with a color absent from the illustration to expose viewport errors.
  if (!renderer ||
      !SDL_SetRenderDrawColor(renderer.get(), 0x38, 0x17, 0x41, 255) ||
      !SDL_RenderClear(renderer.get()) ||
      !platform_sdl3::draw_valley(*renderer, world) ||
      !SDL_FlushRenderer(renderer.get()) || !check_map(*image, out)) {
    return false;
  }
  // The exact route and replay fixtures use the unscaled logical canvas.
  return out.width != 960 ||
         (check_routes(*image) && check_copy(*renderer, *image, world));
}

/**
 * @brief Compare world records and the gameplay stream against a pristine copy.
 * @param actual World after every redraw.
 * @param before Baseline world captured before rendering.
 * @return False if display work altered the simulation.
 */
[[nodiscard]] bool unchanged(World actual, World before) {
  // Resolve the original owners and check the empty crossing independently.
  for (const auto &site : game_core::alder_valley::locations) {
    const auto town = actual.records.settlement_in(site.region);
    const auto prior = before.records.settlement_in(site.region);
    if (!actual.records.region(site.region) ||
        town.has_value() != prior.has_value() ||
        (town && (!actual.records.civilization(town->owner) ||
                  town->owner.value != prior->owner.value ||
                  town->id.value != prior->id.value))) {
      return false;
    }
  }
  // Compare two consecutive draws on copies to preserve the original stream.
  return actual.records.civilization_count() ==
             before.records.civilization_count() &&
         actual.records.settlement_count() ==
             before.records.settlement_count() &&
         actual.population == before.population && actual.seed == before.seed &&
         actual.random_engine == before.random_engine &&
         game_core::compare_dates(actual.date, before.date) ==
             game_core::DateOrder::Same &&
         game_core::next_random(actual) == game_core::next_random(before) &&
         game_core::next_random(actual) == game_core::next_random(before);
}

} // namespace

/**
 * @brief Exercise the normal canvas and both letterbox orientations.
 * @return EXIT_SUCCESS only if every rendering and independence check passes.
 */
int main(int, char **) {
  const auto valley = game_core::make_alder_valley(World{}.seed);
  if (!valley) {
    std::cerr << "Alder Valley setup failed\n";
    return EXIT_FAILURE;
  }
  const auto &world = valley->world;
  const World before = world;
  // Reference at 3x, wide at 4x with 200-pixel side bars and tall at 2x
  // with 140-pixel top and bottom bars around the 320 x 180 artwork.
  if (!check_output(world, {960, 540, 0, 0, 3}) ||
      !check_output(world, {1680, 720, 200, 0, 4}) ||
      !check_output(world, {640, 640, 0, 140, 2}) ||
      !unchanged(world, before)) {
    std::cerr << "Valley rendering or replay failed: " << SDL_GetError()
              << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
