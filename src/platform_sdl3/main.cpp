#include "desktop.hpp"

#include <SDL3/SDL_main.h>

/**
 * @brief Keep SDL's platform entry point in the executable.
 * @param argc Argument count supplied by the runtime.
 * @param argv Command line supplied by the runtime.
 * @return The desktop startup status, including any failure.
 */
int main(int argc, char **argv) {
  return platform_sdl3::run_desktop(argc, argv);
}
