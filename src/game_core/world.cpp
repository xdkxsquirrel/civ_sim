#include "world.hpp"

namespace game_core {

/**
 * @brief Construct a fresh simulation using the world type's initial values.
 * @return A world by value, with no shared state or failure path.
 */
World make_world() noexcept { return World{}; }

} // namespace game_core
