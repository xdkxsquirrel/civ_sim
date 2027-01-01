#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <utility>

namespace {

using game_core::make_world;
using game_core::next_random;
using game_core::Season;
using game_core::World;

// Pin the standard MT19937 default independently of the simulation's engine.
constexpr std::uint32_t default_seed{5489U};

/**
 * @brief Check the original seed and the game's starting state.
 * @param world Simulation to inspect without consuming a draw.
 * @param seed Expected seed supplied at creation.
 * @return True if all non-engine fields match the starting world.
 */
[[nodiscard]] bool has_starting_state(const World &world,
                                      const std::uint32_t seed) noexcept {
  return world.seed == seed && world.population == 0U &&
         world.date.year == 1U && world.date.season == Season::Spring;
}

/**
 * @brief Check the first raw draws against independent reference values.
 * @param world Fresh world from one of the default-seed construction paths.
 * @return False if the seed, state or any draw differs.
 */
[[nodiscard]] bool check_default_stream(World world) noexcept {
  // The first five outputs for the standard seed include high-bit values.
  constexpr std::array expected{3499211612U, 581869302U, 3890346734U,
                                3586334585U, 545404204U};
  if (!has_starting_state(world, default_seed)) {
    return false;
  }
  // Compare every draw to detect both skipped and repeated results.
  for (const auto value : expected) {
    if (next_random(world) != value ||
        !has_starting_state(world, default_seed)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Interleave worlds seeded with zero and its immediate neighbor.
 * @return False if zero selects a default or one world advances the other.
 */
[[nodiscard]] bool check_interleaving() noexcept {
  auto zero = make_world(0U);
  auto one = make_world(1U);
  if (!has_starting_state(zero, 0U) || !has_starting_state(one, 1U)) {
    return false;
  }

  // Alternate the known MT19937 prefixes at different rates to expose sharing.
  const auto zero_first = next_random(zero);
  const auto one_first = next_random(one);
  const auto one_second = next_random(one);
  const auto zero_second = next_random(zero);
  return zero_first == 2357136044U && one_first == 1791095845U &&
         one_second == 4282876139U && zero_second == 2546248239U &&
         has_starting_state(zero, 0U) && has_starting_state(one, 1U);
}

/**
 * @brief Compare copying a running world with restarting from its seed.
 * @return False for divergence, incorrect boundary draws or unrelated writes.
 */
[[nodiscard]] bool check_copy_and_replay() noexcept {
  constexpr auto seed = std::numeric_limits<std::uint32_t>::max();
  // MT19937 refreshes its state after 624 draws. Test across that boundary.
  constexpr std::size_t block_size{624U};
  constexpr std::uint32_t first{419326371U}; // First draw for the largest seed.
  auto original = make_world(seed);
  if (!has_starting_state(original, seed)) {
    return false;
  }
  if (next_random(original) != first) {
    return false;
  }

  // A copy must resume at draw two. A replay must start again at draw one.
  auto copy = original;
  auto replay = make_world(original.seed);
  if (next_random(replay) != first) {
    return false;
  }

  // Use a populated world in its second year to detect resets to defaults.
  original.population = 1U;
  original.date = {2U, Season::Winter};
  // Compare all three streams from their second draw through the refresh.
  for (std::size_t draw = 2U; draw <= block_size + 1U; ++draw) {
    const auto value = next_random(original);
    const auto copied = next_random(copy);
    const auto replayed = next_random(replay);
    if (copied != value || replayed != value) {
      return false;
    }
    // Pin the last output of the first block and the first of the next.
    if ((draw == block_size && value != 1027084080U) ||
        (draw == block_size + 1U && value != 3860652269U)) {
      return false;
    }
    // Only engine state may change, even when the world has been edited.
    if (original.seed != seed || original.population != 1U ||
        original.date.year != 2U || original.date.season != Season::Winter ||
        !has_starting_state(copy, seed) || !has_starting_state(replay, seed)) {
      return false;
    }
  }
  return true;
}

} // namespace

/**
 * @brief Run the stream checks even when assertions are disabled.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE with a diagnostic.
 */
int main() {
  static_assert(noexcept(make_world()));
  static_assert(noexcept(make_world(0U)));
  static_assert(noexcept(next_random(std::declval<World &>())));

  // Direct construction and both factory overloads must agree on the stream.
  if (!check_default_stream(World{}) || !check_default_stream(make_world()) ||
      !check_default_stream(make_world(default_seed))) {
    std::cerr << "Unexpected initial state or sequence for seed 5489\n";
    return EXIT_FAILURE;
  }
  if (!check_interleaving()) {
    std::cerr << "Interleaved streams for seeds 0 and 1 diverged\n";
    return EXIT_FAILURE;
  }
  if (!check_copy_and_replay()) {
    std::cerr << "Maximum-seed copy or replay changed the stream or state\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
