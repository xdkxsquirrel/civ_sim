#include "valley_view.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <utility>

namespace platform_sdl3 {
namespace {

namespace valley = game_core::alder_valley;

// Three logical units per texel keep the illustrated map crisp even at the
// small 320 x 180 window size. All artwork below uses these texel coordinates.
constexpr int scale{3};
constexpr int width{valley_width / scale};
constexpr int height{valley_height / scale};
constexpr Uint32 ink{0x173755};   // Crosswater blue continues into the margins.
constexpr Uint32 cream{0xffedb6}; // Sunlit edges of buildings and marker rims.
constexpr Uint32 gold{0xffc454};  // Reserve a unique amber for ferry dashes.

/** @brief One point in the fixed illustration grid. */
struct Point {
  int x{};
  int y{};
};

/** @brief Bounded RGB drawing surface, independent of the output pixel size. */
struct Canvas {
  std::array<Uint32, width * height> pixels{};

  /**
   * @brief Paint a horizontal span, clipping artwork at the map edges.
   * @param x First column.
   * @param y Row to paint.
   * @param count Number of texels in the span.
   * @param color Packed RGB color.
   */
  void span(int x, int y, int count, Uint32 color) {
    if (y < 0 || y >= height || count <= 0 || x >= width || x + count <= 0) {
      return;
    }
    const auto row = pixels.begin() + y * width;
    std::fill(row + std::max(0, x), row + std::min(width, x + count), color);
  }

  /**
   * @brief Stamp a round brush for hills, river bends and town emblems.
   * @param p Center in map texels.
   * @param radius Inclusive brush radius.
   * @param color Packed RGB color.
   */
  void disk(Point p, int radius, Uint32 color) {
    for (int y = -radius; y <= radius; ++y) {
      int x = radius;
      while (x > 0 && x * x + y * y > radius * radius) {
        --x;
      }
      span(p.x - x, p.y + y, 2 * x + 1, color);
    }
  }
};

/**
 * @brief Interpolate one evenly spaced brush position along a map segment.
 * @param a First point.
 * @param b Last point.
 * @param step Current interval.
 * @param steps Positive number of intervals.
 * @return Point with integer coordinates on the segment.
 */
[[nodiscard]] Point along(Point a, Point b, int step, int steps) {
  return {a.x + (b.x - a.x) * step / steps, a.y + (b.y - a.y) * step / steps};
}

/**
 * @brief Paint distant hills, meadow grass and grain fields.
 * @param map Destination for decorative terrain without simulation state.
 */
void landscape(Canvas &map) {
  map.pixels.fill(0x95bf70);
  // Overlapping contours give the meadow a lighter center and shaded rim.
  for (const Point p : std::array{Point{8, 7}, Point{105, -12}, Point{297, 12},
                                  Point{31, 182}, Point{263, 204}}) {
    map.disk(p, 72, 0x80b26b);
    map.disk(p, 64, 0x67a06a);
  }
  // Sparse pairs of highlights break up the grass. Uneven strides stagger
  // the tufts, independent of the world seed and of the order of redraws.
  for (int i = 0; i < 360; ++i) {
    const int x = (i * 137 + i * i) % width;
    const int y = (i * 53 + i / 7) % height;
    map.span(x, y, 2, 0x77a967);
    map.span(x + 2, y - 1, 1, i % 5 == 0 ? 0xfee798 : 0xaaca75);
  }
  // Alternating rows of grain and narrow field boundaries west of the port.
  for (int y = 0; y < 39; ++y) {
    const int x = 27 + y / 2;
    map.span(x, 98 + y, 65, 0xc6974c);
    // Leave two rows of earth between the upper and lower plots.
    if (y != 18 && y != 19) {
      map.span(x + 1, 98 + y, 32, y % 4 == 0 ? 0xe2af51 : 0xf3cf66);
      map.span(x + 35, 98 + y, 29, y % 4 == 0 ? 0xcd8e45 : 0xe7b95e);
    }
  }
}

/**
 * @brief Layer the northern ridgeline and stands of firs over the grass.
 * @param map Destination for decorative silhouettes.
 */
void woodland(Canvas &map) {
  // East-facing shadows and stepped snowlines on the Ironfell ridge.
  for (const Point p : std::array{Point{230, 7}, Point{304, 9}, Point{249, 16},
                                  Point{289, 18}, Point{210, 22}}) {
    for (int y = 0; y < 27; ++y) {
      const int half = y * 4 / 5;
      map.span(p.x - half - 1, p.y + y, 2 * half + 3, 0x405660);
      map.span(p.x - half, p.y + y, half + 1, y < 9 ? 0xfff2cf : 0xc69977);
      map.span(p.x + 1, p.y + y, half, y < 7 ? 0xc3d6cd : 0x795665);
      map.span(p.x - half, p.y + y, half / 3, y < 12 ? 0xfff2cf : 0xecbd87);
      map.span(p.x + half / 2, p.y + y, half / 4, y < 10 ? 0xc3d6cd : 0x634e61);
    }
  }
  // Place small stands of two-tone firs without consuming gameplay draws.
  for (const Point grove : std::array{
           Point{12, 7}, Point{83, 8}, Point{128, 15}, Point{162, 25},
           Point{202, 33}, Point{270, 36}, Point{0, 108}, Point{76, 140},
           Point{125, 103}, Point{222, 143}, Point{276, 127}, Point{300, 51}}) {
    for (int i = 0; i < 15; ++i) {
      // Offset each grove differently within a 41-texel canopy.
      const int x = grove.x + (i * (grove.y + 11) + i * i) % 41;
      const int y = grove.y + i * 2;
      map.span(x - 3, y + 10, 8, 0x538d61);
      map.span(x - 1, y + 9, 2, 0x553f38);
      for (int j = 0; j < 9; ++j) {
        const int half = j / 3 + j % 3;
        map.span(x - half, y + j, half + 1, j % 3 == 2 ? 0x236553 : 0x378463);
        map.span(x + 1, y + j, half, 0x194f4a);
        map.span(x - half, y + j, 1, 0x5eaa65);
      }
    }
  }
}

/**
 * @brief Follow the channel in successive bank, shallows and current layers.
 * @param map Illustrated valley to receive the river.
 */
void river(Canvas &map) {
  // The river bends back below Ironfell and leaves through the southern ford.
  constexpr Point course[]{
      {-8, 29},   {27, 39},   {58, 61},   {81, 60},   {117, 77},  {154, 80},
      {186, 66},  {216, 68},  {247, 56},  {277, 55},  {295, 72},  {294, 90},
      {275, 105}, {235, 112}, {199, 133}, {169, 136}, {148, 148}, {124, 190}};
  // Narrower concentric strokes leave the previous color visible as a bank.
  for (const auto &[radius, color] :
       std::array{std::pair{15, 0x528969U}, std::pair{13, 0xf1d78dU},
                  std::pair{11, 0x82d9ccU}, std::pair{9, 0x36abb9U},
                  std::pair{6, 0x2487a6U}}) {
    for (std::size_t i = 1; i < std::size(course); ++i) {
      const auto a = course[i - 1];
      const auto b = course[i];
      const int steps = std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
      for (int j = 0; j < steps; ++j) {
        map.disk(along(a, b, j, steps), radius, color);
      }
    }
  }
  // Short broken reflections follow the current, including the southern reach.
  for (std::size_t i = 1; i < std::size(course); ++i) {
    const auto p = along(course[i - 1], course[i], 1, 2);
    map.span(p.x - 3, p.y - 4, 5, 0x63c7cc);
    map.span(p.x + 3, p.y - 3, 2, 0x63c7cc);
    map.span(p.x + 5, p.y + 4, 3, 0x54baca);
  }
}

/**
 * @brief Draw one dashed ferry service between resolved river sites.
 * @param map Canvas containing the river.
 * @param a One endpoint.
 * @param b Other endpoint.
 */
void ferry(Canvas &map, Point a, Point b) {
  // Four-texel dashes with a dark keyline remain visible over shallow water.
  const int steps = std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
  for (int i = 0; i < steps; i += 8) {
    const auto p = along(a, b, i, steps);
    for (int y = -1; y <= 2; ++y) {
      map.span(p.x - 1, p.y + y, 6, ink);
    }
    map.span(p.x, p.y, 4, gold);
    map.span(p.x, p.y + 1, 4, gold);
  }
}

/**
 * @brief Center a cottage seal or hollow crossing diamond on a site.
 * @param map Canvas containing the routes.
 * @param p Center of the shared 28-texel footprint.
 * @param occupied Whether the supplied world has a town at this site.
 * @param region Stable site key for the local roof color.
 */
void emblem(Canvas &map, Point p, bool occupied, game_core::RegionId region) {
  // An open diamond keeps the river visible through the vacant site.
  if (!occupied) {
    for (const auto color : {ink, cream}) {
      for (int y = -11; y <= 11; ++y) {
        const int dx = 11 - std::abs(y);
        for (const int x : {p.x - dx, p.x + dx}) {
          map.disk({x, p.y + y}, color == ink ? 2 : 1, color);
        }
      }
    }
    return;
  }
  // A radius of 13 fits both inclusive edges inside the 28-texel footprint.
  map.disk(p, 13, ink);
  map.disk(p, 11, cream);
  map.disk(p, 10, 0x244354);
  // The port uses river blue, the mining town uses violet, and farms use clay.
  const Uint32 roof = region.value == valley::crosswater.value ? 0x5cbddc
                      : region.value == valley::ironfell.value ? 0xc28acb
                                                               : 0xff8458;
  for (int y = 0; y < 7; ++y) {
    map.span(p.x - 5, p.y + y, 11, cream);
    map.span(p.x + 3, p.y + y, 3, 0xd49a59);
    map.span(p.x - y - 1, p.y + y - 7, 2 * y + 3, roof);
    map.span(p.x - y - 1, p.y + y - 7, 1, cream);
  }
  for (int y = 2; y <= 6; ++y) {
    map.span(p.x - 1, p.y + y, 3, ink);
  }
}

/**
 * @brief Resolve each unique location by key before any renderer writes.
 * @param id Scenario region key.
 * @return Index of its only marker, or the array size for missing/duplicate
 * IDs.
 */
[[nodiscard]] constexpr std::size_t index_of(game_core::RegionId id) {
  auto found = valley_layout.size();
  for (std::size_t i = 0; i < valley_layout.size(); ++i) {
    if (valley_layout[i].region.value == id.value) {
      if (found != valley_layout.size()) {
        return valley_layout.size();
      }
      found = i;
    }
  }
  return found;
}

/**
 * @brief Validate the immutable scenario-to-map mapping at build time.
 * @return False for invalid sites, overlapping footprints or missing endpoints.
 */
[[nodiscard]] constexpr bool valid_layout() {
  std::array<bool, valley_layout.size()> seen{};
  // Each scenario key must map to exactly one drawable, disjoint footprint.
  for (const auto &site : valley::locations) {
    const auto index = index_of(site.region);
    if (index == seen.size() || seen[index]) {
      return false;
    }
    const auto &a = valley_layout[index].bounds;
    // The 28-texel symbols need their full bounds inside the logical canvas.
    if (a.x < 0 || a.y < 0 || a.w != 28 * scale || a.h != 28 * scale ||
        a.x + a.w > valley_width || a.y + a.h > valley_height) {
      return false;
    }
    for (std::size_t j = 0; j < index; ++j) {
      const auto &b = valley_layout[j].bounds;
      if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h &&
          b.y < a.y + a.h) {
        return false;
      }
    }
    seen[index] = true;
  }
  // Reject unresolved links before the renderer can index either endpoint.
  for (const auto &link : valley::ferry_links) {
    if (index_of(link.from) == seen.size() ||
        index_of(link.to) == seen.size()) {
      return false;
    }
  }
  return valley::locations.size() == seen.size();
}
static_assert(valid_layout(), "Invalid valley marker layout or ferry endpoint");

} // namespace

/**
 * @brief Assemble a complete frame before submitting it to the renderer.
 * @param renderer Cleared output, left in logical space for further passes.
 * @param world Read-only source of registered regions and settlement occupancy.
 * @return False with an SDL diagnostic on invalid input or rendering failure.
 */
bool draw_valley(SDL_Renderer &renderer, const game_core::World &world) {
  std::array<Point, valley_layout.size()> centers{};
  std::array<bool, valley_layout.size()> occupied{};
  for (const auto &site : valley::locations) {
    // Absence of a town only means vacancy at a registered location.
    if (!world.records.region(site.region)) {
      return SDL_SetError("Missing Alder Valley region %u",
                          static_cast<unsigned>(site.region.value));
    }
    const auto i = index_of(site.region);
    const auto &r = valley_layout[i].bounds;
    centers[i] = {static_cast<int>((r.x + r.w / 2) / scale),
                  static_cast<int>((r.y + r.h / 2) / scale)};
    occupied[i] = world.records.settlement_in(site.region).has_value();
  }
  Canvas map{};
  landscape(map);
  woodland(map);
  river(map);
  // Route endpoints sit underneath the seals, including on reoccupied sites.
  for (const auto &link : valley::ferry_links) {
    ferry(map, centers[index_of(link.from)], centers[index_of(link.to)]);
  }
  for (std::size_t i = 0; i < centers.size(); ++i) {
    emblem(map, centers[i], occupied[i], valley_layout[i].region);
  }
  // Keep a four-texel inset frame continuous with the letterbox margins.
  for (int y = 0; y < height; ++y) {
    const int edge = std::min(y, height - 1 - y);
    const int inset = edge < 4 ? width : 4;
    map.span(0, y, inset, ink);
    map.span(width - inset, y, inset, ink);
  }
  // Upload only the finished image. Nearest sampling keeps pixel art sharp.
  const std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> image{
      SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_XRGB8888,
                        SDL_TEXTUREACCESS_STATIC, width, height),
      SDL_DestroyTexture};
  return image && SDL_SetTextureScaleMode(image.get(), SDL_SCALEMODE_NEAREST) &&
         SDL_UpdateTexture(image.get(), nullptr, map.pixels.data(),
                           width * sizeof(Uint32)) &&
         SDL_SetRenderLogicalPresentation(&renderer, valley_width,
                                          valley_height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX) &&
         SDL_RenderTexture(&renderer, image.get(), nullptr, nullptr);
}

} // namespace platform_sdl3
