#pragma once

#include <algorithm>
#include <array>
#include <ranges>
#include <vector>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/jak2/wire/wire_policy.h"
#include "game/multiplayer/platform/wire/packet_codec.h"
#include "game/multiplayer/platform/wire/quantization.h"

namespace multiplayer::jak2::wire {

inline constexpr size_t kVehicleStateRecordSeatCount = 3;
inline constexpr size_t kVehicleStateBatchPacketPrefixWireBits =
    32 + 7 + 8 + 3 * (platform::wire::kPositionOffsetWidthBits + platform::wire::kPositionStepBits);
inline constexpr size_t kVehicleStateRecordMaxWireBits = 275;
inline constexpr size_t kVehicleStateBatchPacketMaxWireSize =
    (kVehicleStateBatchPacketPrefixWireBits + core::kMaxVehicles * kVehicleStateRecordMaxWireBits +
     7) /
    8;

struct VehicleStateRecord {
  uint32_t net_id = 0;
  bool predicted = false;
  uint8_t state_id = 0;
  std::array<float, 3> position = {};
  std::array<float, 4> quaternion = {};
  std::array<float, 3> linear_velocity = {};
  std::array<float, 3> angular_velocity = {};
  uint8_t state_flags = 0;
  std::array<uint8_t, kVehicleStateRecordSeatCount> rider_player_slots = {
      kWireInvalidPlayerSlot, kWireInvalidPlayerSlot, kWireInvalidPlayerSlot};
  uint8_t handover_target = kWireInvalidPlayerSlot;
};

struct VehicleStateBatchPacket
    : platform::wire::Packet<VehicleStateBatchPacket, PacketType::VEHICLE_STATE_BATCH> {
  static constexpr platform::GameMessagePolicy kPolicy = {
      .id = static_cast<uint8_t>(kPacketType),
      .name = "VEHICLE_STATE_BATCH",
      .priority = platform::MessagePriority::BULK,
      .cadence = platform::CadenceMode::PERIODIC,
      .interval_ms = 66,
      .maximum_payload_bytes = kVehicleStateBatchPacketMaxWireSize};

  uint32_t sample_time_ms = 0;
  uint8_t level_id = 0;
  std::vector<VehicleStateRecord> vehicles;
};

template <typename Stream, typename RecordT>
bool serialize_vehicle_state_record(Stream& stream,
                                    RecordT&& vehicle,
                                    uint32_t& previous_net_id,
                                    const platform::wire::PositionAnchor& anchor) {
  if constexpr (Stream::IsReading) {
    vehicle = {};
  }
  bool sampled = !vehicle.predicted;
  if (!platform::wire::serialize_ascending_id(stream, vehicle.net_id, previous_net_id) ||
      !platform::wire::serialize_uint_bits(stream, sampled, 1)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    vehicle.predicted = !sampled;
  }
  if (!sampled) {
    return true;
  }
  bool ridden = std::ranges::any_of(vehicle.rider_player_slots, [](const uint8_t rider) {
    return rider != kWireInvalidPlayerSlot;
  });
  bool offered = vehicle.handover_target != kWireInvalidPlayerSlot;
  if (!platform::wire::serialize_uint_bits(stream, vehicle.state_id, 5) ||
      !platform::wire::serialize_anchored_position(stream, vehicle.position, anchor) ||
      !platform::wire::serialize_vehicle_quaternion_array(stream, vehicle.quaternion) ||
      !platform::wire::serialize_linear_velocity_array(stream, vehicle.linear_velocity) ||
      !platform::wire::serialize_angular_velocity_array(stream, vehicle.angular_velocity) ||
      !platform::wire::serialize_uint_bits(stream, vehicle.state_flags, 5) ||
      !platform::wire::serialize_uint_bits(stream, ridden, 1)) {
    return false;
  }
  for (auto& rider : vehicle.rider_player_slots) {
    if (ridden && (!platform::wire::serialize_uint_bits(stream, rider, 4) ||
                   !valid_wire_rider_reference(rider))) {
      return false;
    }
  }
  return platform::wire::serialize_uint_bits(stream, offered, 1) &&
         (!offered || (platform::wire::serialize_uint_bits(stream, vehicle.handover_target, 4) &&
                       valid_wire_player_reference(vehicle.handover_target)));
}

template <typename Stream, typename PacketT>
  requires(std::is_same_v<std::remove_cvref_t<PacketT>, VehicleStateBatchPacket>)
bool serialize_fields(Stream& stream, PacketT&& packet) {
  if constexpr (Stream::IsReading) {
    packet = {};
  } else if (packet.vehicles.size() > core::kMaxVehicles) {
    return false;
  }
  uint8_t count = static_cast<uint8_t>(packet.vehicles.size());
  auto anchor = platform::wire::make_position_anchor(
      packet.vehicles | std::views::filter([](const auto& vehicle) { return !vehicle.predicted; }) |
      std::views::transform(&VehicleStateRecord::position));
  if (!platform::wire::serialize_u32(stream, packet.sample_time_ms) ||
      !platform::wire::serialize_uint_bits(stream, count, 7) ||
      !platform::wire::serialize_u8(stream, packet.level_id) ||
      !platform::wire::serialize_position_anchor(stream, anchor)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    if (count > core::kMaxVehicles) {
      return false;
    }
    packet.vehicles.resize(count);
  }
  uint32_t previous_net_id = 0;
  for (auto& vehicle : packet.vehicles) {
    if (!serialize_vehicle_state_record(stream, vehicle, previous_net_id, anchor)) {
      return false;
    }
  }
  return platform::wire::serialize_byte_align(stream);
}

bool validate_packet(const VehicleStateBatchPacket& packet);

VehicleStateBatchPacket to_vehicle_state_batch_packet(const core::TrafficSnapshot& snapshot);
void from_packet(const VehicleStateBatchPacket& packet, core::TrafficSnapshot& snapshot);

}  // namespace multiplayer::jak2::wire
