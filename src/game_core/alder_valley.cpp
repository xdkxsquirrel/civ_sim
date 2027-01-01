#include "alder_valley.hpp"

namespace game_core {

/**
 * @brief Register the valley without advancing its clock or random stream.
 * @param seed Starting seed for this world's independent gameplay stream.
 * @return The complete state or no value if a site, owner or town is rejected.
 */
std::optional<SeasonState>
make_alder_valley(const std::uint32_t seed) noexcept {
  SeasonState candidate{make_world(seed)};
  auto &records = candidate.world.records;

  // Register even the open crossing so vacancy differs from an unknown site.
  for (const auto &location : alder_valley::locations) {
    const auto site = location.region;
    if (records.add_region(site) != RecordStatus::Added) {
      return std::nullopt;
    }
    // South Ford has neither a founding town nor its own government.
    if (site.value == alder_valley::south_ford.value) {
      continue;
    }

    // Each founding town and government reuse their site's numeric key.
    const CivilizationId owner{site.value};
    if (records.add_civilization(owner) != RecordStatus::Added) {
      return std::nullopt;
    }
    const Settlement town{SettlementId{site.value}, site, owner};
    if (records.place_settlement(town) != PlacementStatus::Placed) {
      return std::nullopt;
    }
  }
  return candidate;
}

} // namespace game_core
