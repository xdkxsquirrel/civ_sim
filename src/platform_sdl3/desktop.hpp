#ifndef CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP
#define CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP

namespace platform_sdl3 {

/**
 * @brief Check the desktop runtime and starting valley without opening a
 * window.
 * @param argc Argument count including the program name.
 * @param argv Program name and an optional --check-runtime switch.
 * @return EXIT_SUCCESS on readiness, EXIT_FAILURE on invalid input or startup.
 */
[[nodiscard]] int run_desktop(int argc, char **argv);

} // namespace platform_sdl3

#endif // CIV_SIM_PLATFORM_SDL3_DESKTOP_HPP
