#include "world.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

/**
 * @brief Check the starting values independently of the World member defaults.
 * @param world State to inspect without advancing the simulation.
 * @return The first unmet requirement, or an empty view on success.
 */
[[nodiscard]] std::string_view
initial_state_error(const game_core::World &world) noexcept {
  // No residents exist before the first settlements are populated.
  if (world.population != 0U) {
    return "expected zero residents";
  }
  // The calendar starts at year one, even in an empty world.
  if (world.date.year != 1U) {
    return "expected year one";
  }
  // Compare the named season independently of its underlying representation.
  if (world.date.season != game_core::Season::Spring) {
    return "expected spring";
  }
  return {};
}

/**
 * @brief Report a failed expectation to CTest even when NDEBUG is defined.
 * @param world Factory result to inspect.
 * @param context Which instance and point in the test produced the result.
 * @return True when all starting values match, false after a diagnostic.
 */
[[nodiscard]] bool expect_initial(const game_core::World &world,
                                  std::string_view context) {
  const auto error = initial_state_error(world);
  // Include the instance so a shared-state regression is easy to locate.
  if (!error.empty()) {
    std::cerr << context << " - " << error << '\n';
    return false;
  }
  return true;
}

} // namespace

/**
 * @brief Test the real factory, isolated field changes and world independence.
 * @return EXIT_SUCCESS on success or EXIT_FAILURE on the first mismatch.
 */
int main() {
  static_assert(noexcept(game_core::make_world()));
  auto first = game_core::make_world();
  const auto second = game_core::make_world();

  // Establish a valid baseline before changing one field per local copy.
  if (!expect_initial(first, "First world") ||
      !expect_initial(second, "Second world")) {
    return EXIT_FAILURE;
  }

  // One resident is the smallest change from an empty world.
  auto populated = first;
  populated.population = 1U;
  if (initial_state_error(populated).empty()) {
    std::cerr << "Accepted a starting population of one\n";
    return EXIT_FAILURE;
  }

  // Year zero falls immediately below the first playable year.
  auto undated = first;
  undated.date.year = 0U;
  if (initial_state_error(undated).empty()) {
    std::cerr << "Accepted year zero\n";
    return EXIT_FAILURE;
  }

  // A valid season other than spring must also fail the starting-state check.
  auto summer = first;
  summer.date.season = game_core::Season::Summer;
  if (initial_state_error(summer).empty()) {
    std::cerr << "Accepted a summer start\n";
    return EXIT_FAILURE;
  }

  // A valid later date and population must stay local to the first world.
  first.population = populated.population;
  first.date.year = 2U; // The next playable year.
  first.date.season = summer.date.season;
  if (!expect_initial(second, "Second world after changing the first") ||
      !expect_initial(game_core::make_world(), "Fresh world")) {
    return EXIT_FAILURE;
  }

  // Creating another world must not reset the one we already changed.
  if (first.population != 1U || first.date.year != 2U ||
      first.date.season != game_core::Season::Summer) {
    std::cerr << "Creating a fresh world reset the first world\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
