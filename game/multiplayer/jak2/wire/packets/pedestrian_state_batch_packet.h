#pragma once

#include <array>
#include <cmath>
#include <ranges>
#include <vector>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"
#include "game/multiplayer/jak2/wire/wire_policy.h"
#include "game/multiplayer/platform/wire/packet_codec.h"
#include "game/multiplayer/platform/wire/quantization.h"

namespace multiplayer::jak2::wire {

inline constexpr size_t kPedestrianStateBatchPacketPrefixWireBits =
    32 + 8 + 8 + 3 * (platform::wire::kPositionOffsetWidthBits + platform::wire::kPositionStepBits);
inline constexpr size_t kPedestrianStateRecordMaxWireBits = 167;
inline constexpr size_t kPedestrianStateBatchPacketMaxWireSize =
    (kPedestrianStateBatchPacketPrefixWireBits +
     core::kMaxPedestrians * kPedestrianStateRecordMaxWireBits + 7) /
    8;
inline constexpr float kPedestrianUprightTolerance = 1e-5f;

struct PedestrianStateRecord {
  uint32_t net_id = 0;
  bool predicted = false;
  std::array<float, 3> position = {};
  std::array<float, 4> quaternion = {};
  uint32_t state_id = 0;
  uint8_t flags = 0;
  uint8_t target_player_slot = kWireInvalidPlayerSlot;
  uint8_t handover_target = kWireInvalidPlayerSlot;
};

struct PedestrianStateBatchPacket
    : platform::wire::Packet<PedestrianStateBatchPacket, PacketType::PEDESTRIAN_STATE_BATCH> {
  static constexpr platform::GameMessagePolicy kPolicy = {
      .id = static_cast<uint8_t>(kPacketType),
      .name = "PEDESTRIAN_STATE_BATCH",
      .priority = platform::MessagePriority::BULK,
      .cadence = platform::CadenceMode::PERIODIC,
      .interval_ms = 66,
      .maximum_payload_bytes = kPedestrianStateBatchPacketMaxWireSize};

  uint32_t sample_time_ms = 0;
  uint8_t level_id = 0;
  std::vector<PedestrianStateRecord> pedestrians;
};

template <typename Stream>
bool serialize_pedestrian_rotation(Stream& stream, std::array<float, 4>& quaternion) {
  constexpr float kAngleUnitsPerRadian = 32768.0f / 3.14159265f;
  bool upright =
      quaternion[0] * quaternion[0] + quaternion[2] * quaternion[2] <= kPedestrianUprightTolerance;
  float yaw = platform::wire::canonical_angle(2.0f * std::atan2(quaternion[1], quaternion[3]) *
                                              kAngleUnitsPerRadian);
  if (!platform::wire::serialize_uint_bits(stream, upright, 1)) {
    return false;
  }
  if (!upright) {
    return platform::wire::serialize_vehicle_quaternion_array(stream, quaternion);
  }
  if (!platform::wire::serialize_angle(stream, yaw)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    const float half = yaw / kAngleUnitsPerRadian / 2.0f;
    quaternion = {0.0f, std::sin(half), 0.0f, std::cos(half)};
  }
  return true;
}

template <typename Stream, typename RecordT>
bool serialize_pedestrian_state_record(Stream& stream,
                                       RecordT&& pedestrian,
                                       uint32_t& previous_net_id,
                                       const platform::wire::PositionAnchor& anchor) {
  if constexpr (Stream::IsReading) {
    pedestrian = {};
  }
  bool sampled = !pedestrian.predicted;
  if (!platform::wire::serialize_ascending_id(stream, pedestrian.net_id, previous_net_id) ||
      !platform::wire::serialize_uint_bits(stream, sampled, 1)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    pedestrian.predicted = !sampled;
  }
  if (!sampled) {
    return true;
  }
  bool targeted = pedestrian.target_player_slot != kWireInvalidPlayerSlot;
  bool offered = pedestrian.handover_target != kWireInvalidPlayerSlot;
  return platform::wire::serialize_anchored_position(stream, pedestrian.position, anchor) &&
         serialize_pedestrian_rotation(stream, pedestrian.quaternion) &&
         platform::wire::serialize_uint_bits(stream, pedestrian.state_id, 6) &&
         platform::wire::serialize_uint_bits(stream, pedestrian.flags, 2) &&
         platform::wire::serialize_uint_bits(stream, targeted, 1) &&
         (!targeted ||
          (platform::wire::serialize_uint_bits(stream, pedestrian.target_player_slot, 4) &&
           valid_wire_player_reference(pedestrian.target_player_slot))) &&
         platform::wire::serialize_uint_bits(stream, offered, 1) &&
         (!offered || (platform::wire::serialize_uint_bits(stream, pedestrian.handover_target, 4) &&
                       valid_wire_player_reference(pedestrian.handover_target)));
}

template <typename Stream, typename PacketT>
  requires(std::is_same_v<std::remove_cvref_t<PacketT>, PedestrianStateBatchPacket>)
bool serialize_fields(Stream& stream, PacketT&& packet) {
  if constexpr (Stream::IsReading) {
    packet = {};
  } else if (packet.pedestrians.size() > core::kMaxPedestrians) {
    return false;
  }
  uint8_t count = static_cast<uint8_t>(packet.pedestrians.size());
  auto anchor = platform::wire::make_position_anchor(
      packet.pedestrians |
      std::views::filter([](const auto& pedestrian) { return !pedestrian.predicted; }) |
      std::views::transform(&PedestrianStateRecord::position));
  if (!platform::wire::serialize_u32(stream, packet.sample_time_ms) ||
      !platform::wire::serialize_u8(stream, count) ||
      !platform::wire::serialize_u8(stream, packet.level_id) ||
      !platform::wire::serialize_position_anchor(stream, anchor)) {
    return false;
  }
  if constexpr (Stream::IsReading) {
    if (count > core::kMaxPedestrians) {
      return false;
    }
    packet.pedestrians.resize(count);
  }
  uint32_t previous_net_id = 0;
  for (auto& pedestrian : packet.pedestrians) {
    if (!serialize_pedestrian_state_record(stream, pedestrian, previous_net_id, anchor)) {
      return false;
    }
  }
  return platform::wire::serialize_byte_align(stream);
}

bool validate_packet(const PedestrianStateBatchPacket& packet);

PedestrianStateBatchPacket to_pedestrian_state_batch_packet(const core::TrafficSnapshot& snapshot);
void from_packet(const PedestrianStateBatchPacket& packet, core::TrafficSnapshot& snapshot);

}  // namespace multiplayer::jak2::wire
