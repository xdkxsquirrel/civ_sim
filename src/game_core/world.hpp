#ifndef CIV_SIM_GAME_CORE_WORLD_HPP
#define CIV_SIM_GAME_CORE_WORLD_HPP

#include <cstdint>

namespace game_core {

/** @brief Seasons in calendar order, beginning with spring. */
enum class Season : std::uint8_t { Spring, Summer, Autumn, Winter };

/** @brief Shared simulation date, independent of the system clock. */
struct WorldDate {
  std::uint32_t year{1U}; // Years are one-based from the start of the world.
  Season season{Season::Spring};
};

/** @brief Population and calendar state owned by one simulation. */
struct World {
  std::uint32_t population{0U};
  WorldDate date{};
};

/**
 * @brief Create a world without external inputs or fallible operations.
 * @return An independent, empty world in spring of year one.
 */
[[nodiscard]] World make_world() noexcept;

} // namespace game_core

#endif // CIV_SIM_GAME_CORE_WORLD_HPP
