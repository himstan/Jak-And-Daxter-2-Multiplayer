#include "game/multiplayer/jak2/wire/packets/vehicle_state_batch_packet.h"

#include <algorithm>

#include "game/multiplayer/jak2/wire/multiplayer_protocol.h"

namespace multiplayer::jak2::wire {
namespace {

uint8_t to_wire_rider(const uint32_t rider_id) {
  if (rider_id == core::kTrafficVehicleCivilianRiderId) {
    return kWireCivilianRiderId;
  }
  return rider_id < kMPMaxPlayers ? static_cast<uint8_t>(rider_id) : kWireInvalidPlayerSlot;
}

uint32_t from_wire_rider(const uint8_t rider_id) {
  if (rider_id == kWireCivilianRiderId) {
    return core::kTrafficVehicleCivilianRiderId;
  }
  return rider_id < kMPMaxPlayers ? rider_id : core::kInvalidPlayerSlot;
}

}  // namespace

bool validate_packet(const VehicleStateBatchPacket& packet) {
  if (packet.vehicles.size() > core::kMaxVehicles) {
    return false;
  }
  for (const auto& vehicle : packet.vehicles) {
    if (!platform::wire::valid_position_array(vehicle.position) ||
        !platform::wire::valid_quaternion_array(vehicle.quaternion) ||
        !platform::wire::valid_linear_velocity_array(vehicle.linear_velocity) ||
        !platform::wire::valid_angular_velocity_array(vehicle.angular_velocity) ||
        vehicle.state_id > 17u || vehicle.state_flags > 31u ||
        !valid_wire_player_reference(vehicle.handover_target)) {
      return false;
    }
    for (const uint8_t rider : vehicle.rider_player_slots) {
      if (!valid_wire_rider_reference(rider)) {
        return false;
      }
    }
  }
  return true;
}

VehicleStateBatchPacket to_vehicle_state_batch_packet(const core::TrafficSnapshot& snapshot) {
  VehicleStateBatchPacket packet;
  packet.sample_time_ms = snapshot.sample_time_ms;
  packet.level_id = static_cast<uint8_t>(snapshot.level_id);
  packet.vehicles.reserve(snapshot.vehicles.size());
  for (const auto& vehicle : snapshot.vehicles) {
    VehicleStateRecord record;
    record.net_id = vehicle.net_id;
    record.predicted = vehicle.predicted;
    record.state_id = vehicle.state_id;
    record.position = vehicle.position;
    record.quaternion = vehicle.quaternion;
    record.linear_velocity = vehicle.linear_velocity;
    record.angular_velocity = vehicle.angular_velocity;
    record.state_flags = vehicle.state_flags;
    record.handover_target = to_wire_player(vehicle.handover_target);
    for (size_t rider = 0; rider < record.rider_player_slots.size(); ++rider) {
      record.rider_player_slots[rider] = to_wire_rider(vehicle.rider_player_slots[rider]);
    }
    packet.vehicles.push_back(record);
  }
  std::ranges::sort(packet.vehicles, {}, &VehicleStateRecord::net_id);
  return packet;
}

void from_packet(const VehicleStateBatchPacket& packet, core::TrafficSnapshot& snapshot) {
  snapshot = {};
  snapshot.kind = core::TrafficSnapshot::Kind::VEHICLES;
  snapshot.level_id = packet.level_id;
  snapshot.sample_time_ms = packet.sample_time_ms;
  snapshot.vehicles.reserve(packet.vehicles.size());
  for (const auto& [net_id, predicted, state_id, position, quaternion, linear_velocity,
                    angular_velocity, state_flags, rider_player_slots, handover_target] :
       packet.vehicles) {
    core::VehicleState vehicle;
    vehicle.net_id = net_id;
    vehicle.predicted = predicted;
    vehicle.state_id = state_id;
    vehicle.position = position;
    vehicle.quaternion = quaternion;
    vehicle.linear_velocity = linear_velocity;
    vehicle.angular_velocity = angular_velocity;
    vehicle.state_flags = state_flags;
    vehicle.handover_target = from_wire_player(handover_target);
    for (size_t rider = 0; rider < rider_player_slots.size(); ++rider) {
      vehicle.rider_player_slots[rider] = from_wire_rider(rider_player_slots[rider]);
    }
    vehicle.rider_player_slots[3] = core::kInvalidPlayerSlot;
    vehicle.target_player_slot = vehicle.rider_player_slots[0] < core::kMaxPlayers
                                     ? static_cast<core::PlayerSlot>(vehicle.rider_player_slots[0])
                                     : core::kInvalidPlayerSlot;
    snapshot.vehicles.push_back(vehicle);
  }
}

}  // namespace multiplayer::jak2::wire
