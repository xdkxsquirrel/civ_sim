#include "desktop.hpp"

#include "alder_valley.hpp"

#include <SDL3/SDL_version.h>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace platform_sdl3 {

/**
 * @brief Verify the linked SDL runtime and create a fresh default scenario.
 * @param argc Argument count including the program name.
 * @param argv Program name and an optional --check-runtime switch.
 * @return EXIT_FAILURE with a diagnostic on error, otherwise EXIT_SUCCESS.
 */
int run_desktop(const int argc, char **argv) {
  // Both launch forms currently stop after the same display-free checks.
  if (argv == nullptr || argc < 1 || argc > 2 || argv[0] == nullptr ||
      (argc == 2 && (argv[1] == nullptr ||
                     std::string_view{argv[1]} != "--check-runtime"))) {
    std::cerr << "Usage: civ_sim [--check-runtime]\n";
    return EXIT_FAILURE;
  }

  // The desktop targets SDL's version 3 ABI. Check the loaded library because
  // the installed DLL can differ from the headers used to build the game.
  const int version = SDL_GetVersion();
  const int major = SDL_VERSIONNUM_MAJOR(version);
  if (major != 3) {
    std::cerr << "Expected SDL3 runtime, got version " << version << '\n';
    return EXIT_FAILURE;
  }

  const auto valley = game_core::make_alder_valley(game_core::World{}.seed);
  if (!valley) {
    std::cerr << "Failed to initialize Alder Valley\n";
    return EXIT_FAILURE;
  }
  std::cout << "SDL " << major << '.' << SDL_VERSIONNUM_MINOR(version) << '.'
            << SDL_VERSIONNUM_MICRO(version)
            << ", Alder Valley ready with seed " << valley->world.seed << '\n';
  return EXIT_SUCCESS;
}

} // namespace platform_sdl3
