#include "game/multiplayer/jak2/wire/packets/traffic_spawn_batch_packet.h"

#include <algorithm>

#include "game/multiplayer/jak2/core/validation.h"

namespace multiplayer::jak2::wire {

bool validate_packet(const TrafficSpawnBatchPacket& packet) {
  return packet.pedestrians.size() <= core::kMaxPedestrians &&
         packet.vehicles.size() <= core::kMaxVehicles &&
         std::ranges::all_of(
             packet.pedestrians,
             [](const auto& pedestrian) {
               return core::valid_traffic_pedestrian_net_id(pedestrian.net_id) &&
                      pedestrian.hit_points >= 0 && pedestrian.hit_points <= 255 &&
                      pedestrian.level_id <= 255 &&
                      (pedestrian.vehicle_net_id == 0 ||
                       core::valid_traffic_vehicle_net_id(pedestrian.vehicle_net_id));
             }) &&
         std::ranges::all_of(packet.vehicles, [](const auto& vehicle) {
           return core::valid_traffic_vehicle_net_id(vehicle.net_id) && vehicle.level_id <= 255;
         });
}

TrafficSpawnBatchPacket to_packet(const core::TrafficSpawnBatch& batch) {
  TrafficSpawnBatchPacket packet;
  packet.pedestrians = batch.pedestrians;
  packet.vehicles = batch.vehicles;
  std::ranges::sort(packet.pedestrians, {}, &core::PedestrianSpawn::net_id);
  std::ranges::sort(packet.vehicles, {}, &core::VehicleSpawn::net_id);
  return packet;
}

void from_packet(const TrafficSpawnBatchPacket& packet, core::TrafficSpawnBatch& batch) {
  batch = {.pedestrians = packet.pedestrians, .vehicles = packet.vehicles};
}

}  // namespace multiplayer::jak2::wire
