#pragma once

#include <vector>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/platform/wire/packet_codec.h"

namespace multiplayer::jak2::wire {

inline constexpr size_t kTrafficSpawnBatchPacketMaxWireSize = 3226;

struct TrafficSpawnBatchPacket
    : platform::wire::Packet<TrafficSpawnBatchPacket, PacketType::TRAFFIC_SPAWN_BATCH> {
  static constexpr platform::GameMessagePolicy kPolicy = {
      .id = static_cast<uint8_t>(kPacketType),
      .name = "TRAFFIC_SPAWN_BATCH",
      .priority = platform::MessagePriority::BULK,
      .cadence = platform::CadenceMode::PERIODIC,
      .interval_ms = 66,
      .maximum_payload_bytes = kTrafficSpawnBatchPacketMaxWireSize};

  std::vector<core::PedestrianSpawn> pedestrians;
  std::vector<core::VehicleSpawn> vehicles;
};

template <typename Stream, typename PacketT>
  requires(std::is_same_v<std::remove_cvref_t<PacketT>, TrafficSpawnBatchPacket>)
bool serialize_fields(Stream& stream, PacketT&& packet) {
  if constexpr (Stream::IsReading) {
    packet = {};
  } else if (packet.pedestrians.size() > core::kMaxPedestrians ||
             packet.vehicles.size() > core::kMaxVehicles) {
    return false;
  }
  uint8_t pedestrian_count = static_cast<uint8_t>(packet.pedestrians.size());
  uint8_t vehicle_count = static_cast<uint8_t>(packet.vehicles.size());
  if (!platform::wire::serialize_u8(stream, pedestrian_count) ||
      !platform::wire::serialize_uint_bits(stream, vehicle_count, 7)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    if (pedestrian_count > core::kMaxPedestrians || vehicle_count > core::kMaxVehicles) {
      return false;
    }
    packet.pedestrians.resize(pedestrian_count);
    packet.vehicles.resize(vehicle_count);
  }
  uint32_t previous_net_id = 0;
  for (auto& pedestrian : packet.pedestrians) {
    bool boarded = pedestrian.vehicle_net_id != 0;
    bool transported = pedestrian.transport_id != 0 || pedestrian.transport_side != 0;
    if (!platform::wire::serialize_ascending_id(stream, pedestrian.net_id, previous_net_id) ||
        !platform::wire::serialize_u8(stream, pedestrian.object_type) ||
        !platform::wire::serialize_u32(stream, pedestrian.appearance_mask) ||
        !platform::wire::serialize_uint_bits(stream, pedestrian.hit_points, 8) ||
        !platform::wire::serialize_uint_bits(stream, boarded, 1) ||
        (boarded && !platform::wire::serialize_u32(stream, pedestrian.vehicle_net_id)) ||
        !platform::wire::serialize_uint_bits(stream, transported, 1) ||
        (transported && (!platform::wire::serialize_u32(stream, pedestrian.transport_id) ||
                         !platform::wire::serialize_u8(stream, pedestrian.transport_side))) ||
        !platform::wire::serialize_uint_bits(stream, pedestrian.level_id, 8)) {
      return false;
    }
  }
  previous_net_id = 0;
  for (auto& vehicle : packet.vehicles) {
    if (!platform::wire::serialize_ascending_id(stream, vehicle.net_id, previous_net_id) ||
        !platform::wire::serialize_u8(stream, vehicle.vehicle_type) ||
        !platform::wire::serialize_u8(stream, vehicle.color_index) ||
        !platform::wire::serialize_u8(stream, vehicle.hit_points) ||
        !platform::wire::serialize_uint_bits(stream, vehicle.level_id, 8)) {
      return false;
    }
  }
  return platform::wire::serialize_byte_align(stream);
}

bool validate_packet(const TrafficSpawnBatchPacket& packet);

TrafficSpawnBatchPacket to_packet(const core::TrafficSpawnBatch& batch);
void from_packet(const TrafficSpawnBatchPacket& packet, core::TrafficSpawnBatch& batch);

}  // namespace multiplayer::jak2::wire
