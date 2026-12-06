#include "game/multiplayer/jak2/wire/packets/pedestrian_state_batch_packet.h"

#include <algorithm>

#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"

namespace multiplayer::jak2::wire {

bool validate_packet(const PedestrianStateBatchPacket& packet) {
  if (packet.pedestrians.size() > core::kMaxPedestrians) {
    return false;
  }
  for (const auto& pedestrian : packet.pedestrians) {
    if (!platform::wire::valid_position_array(pedestrian.position) ||
        !platform::wire::valid_quaternion_array(pedestrian.quaternion) ||
        pedestrian.state_id > 43u || pedestrian.flags > 3u ||
        !valid_wire_player_reference(pedestrian.target_player_slot) ||
        !valid_wire_player_reference(pedestrian.handover_target)) {
      return false;
    }
  }
  return true;
}

PedestrianStateBatchPacket to_pedestrian_state_batch_packet(const core::TrafficSnapshot& snapshot) {
  PedestrianStateBatchPacket packet;
  packet.sample_time_ms = snapshot.sample_time_ms;
  packet.level_id = static_cast<uint8_t>(snapshot.level_id);
  packet.pedestrians.reserve(snapshot.pedestrians.size());
  for (const auto& pedestrian : snapshot.pedestrians) {
    packet.pedestrians.push_back(
        {.net_id = pedestrian.net_id,
         .predicted = pedestrian.predicted,
         .position = pedestrian.position,
         .quaternion = pedestrian.quaternion,
         .state_id = pedestrian.state_id,
         .flags = pedestrian.state_flags,
         .target_player_slot = to_wire_player(pedestrian.target_player_slot),
         .handover_target = to_wire_player(pedestrian.handover_target)});
  }
  std::ranges::sort(packet.pedestrians, {}, &PedestrianStateRecord::net_id);
  return packet;
}

void from_packet(const PedestrianStateBatchPacket& packet, core::TrafficSnapshot& snapshot) {
  snapshot = {};
  snapshot.kind = core::TrafficSnapshot::Kind::PEDESTRIANS;
  snapshot.level_id = packet.level_id;
  snapshot.sample_time_ms = packet.sample_time_ms;
  snapshot.pedestrians.reserve(packet.pedestrians.size());
  for (const auto& [net_id, predicted, position, quaternion, state_id, flags, target_player_slot,
                    handover_target] : packet.pedestrians) {
    core::PedestrianState state;
    state.net_id = net_id;
    state.predicted = predicted;
    state.position = position;
    state.quaternion = quaternion;
    state.state_id = state_id;
    state.target_player_slot = from_wire_player(target_player_slot);
    state.handover_target = from_wire_player(handover_target);
    state.state_flags = flags;
    snapshot.pedestrians.push_back(state);
  }
}

}  // namespace multiplayer::jak2::wire
