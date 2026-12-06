#include <span>
#include <vector>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/wire/packets/pedestrian_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/traffic_spawn_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/vehicle_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/wire_policy.h"
#include "gtest/gtest.h"

TEST(Jak2Protocol, TrafficPrefixEncodesAndDecodesLosslessly) {
  multiplayer::jak2::wire::VehicleStateBatchPacket input = {};
  input.level_id = 0xab;
  input.sample_time_ms = 0x12345678;

  std::vector<uint8_t> bytes;
  ASSERT_TRUE(multiplayer::platform::wire::encode_packet(input, bytes));
  EXPECT_EQ(bytes.size(),
            (multiplayer::jak2::wire::kVehicleStateBatchPacketPrefixWireBits + 7) / 8);

  const auto decoded =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::VehicleStateBatchPacket>(
          bytes);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(decoded->level_id, input.level_id);
  EXPECT_EQ(decoded->sample_time_ms, input.sample_time_ms);
}

TEST(Jak2Protocol, VehicleRecordEncodesThreeRidersAndReconstructsFourth) {
  multiplayer::jak2::wire::VehicleStateRecord input = {};
  input.net_id = 9001;
  input.state_id = 7;
  input.position = {123.5f, -456.25f, 789.125f};
  input.quaternion = {0.1f, -0.3f, 0.5f, -0.80622577f};
  input.linear_velocity = {50, -50, 100};
  input.angular_velocity = {10, -10, 20};
  input.state_flags = 0x5;
  input.rider_player_slots = {1, 2, multiplayer::jak2::wire::kWireCivilianRiderId};

  multiplayer::jak2::wire::VehicleStateBatchPacket packet = {};
  packet.vehicles.push_back(input);
  std::vector<uint8_t> bytes;
  ASSERT_TRUE(multiplayer::platform::wire::encode_packet(packet, bytes));
  EXPECT_EQ(bytes.size(), 40u);

  const auto decoded_packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::VehicleStateBatchPacket>(
          bytes);
  ASSERT_TRUE(decoded_packet.has_value());
  ASSERT_EQ(decoded_packet->vehicles.size(), 1u);
  EXPECT_EQ(decoded_packet->vehicles[0].net_id, input.net_id);
  for (size_t axis = 0; axis < input.position.size(); ++axis) {
    EXPECT_NEAR(decoded_packet->vehicles[0].position[axis], input.position[axis],
                multiplayer::platform::wire::kVehiclePositionResolution / 2.0f);
    EXPECT_NEAR(decoded_packet->vehicles[0].linear_velocity[axis], input.linear_velocity[axis],
                multiplayer::platform::wire::kLinearVelocityResolution / 2.0f);
    EXPECT_NEAR(decoded_packet->vehicles[0].angular_velocity[axis], input.angular_velocity[axis],
                multiplayer::platform::wire::kAngularVelocityResolution / 2.0f);
  }
  for (size_t component = 0; component < input.quaternion.size(); ++component) {
    EXPECT_NEAR(decoded_packet->vehicles[0].quaternion[component], -input.quaternion[component],
                1e-4f);
  }
  EXPECT_EQ(decoded_packet->vehicles[0].rider_player_slots, input.rider_player_slots);

  multiplayer::jak2::core::TrafficSnapshot decoded = {};
  multiplayer::jak2::wire::from_packet(*decoded_packet, decoded);
  ASSERT_EQ(decoded.vehicles.size(), 1u);
  EXPECT_EQ(decoded.vehicles[0].rider_player_slots[0], 1u);
  EXPECT_EQ(decoded.vehicles[0].rider_player_slots[1], 2u);
  EXPECT_EQ(decoded.vehicles[0].rider_player_slots[2],
            multiplayer::jak2::core::kTrafficVehicleCivilianRiderId);
  EXPECT_EQ(decoded.vehicles[0].rider_player_slots[3], multiplayer::jak2::core::kInvalidPlayerSlot);
  EXPECT_EQ(decoded.vehicles[0].target_player_slot, 1u);
}

TEST(Jak2Protocol, VehicleRecordCivilianDriverReconstructsInvalidTarget) {
  multiplayer::jak2::wire::VehicleStateBatchPacket packet = {};
  packet.vehicles.push_back(
      {.net_id = 1234,
       .rider_player_slots = {multiplayer::jak2::wire::kWireCivilianRiderId,
                              multiplayer::jak2::wire::kWireInvalidPlayerSlot,
                              multiplayer::jak2::wire::kWireInvalidPlayerSlot}});

  const auto bytes = multiplayer::platform::wire::encode_packet(packet);
  ASSERT_TRUE(bytes.has_value());
  const auto decoded_packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::VehicleStateBatchPacket>(
          *bytes);
  ASSERT_TRUE(decoded_packet.has_value());
  multiplayer::jak2::core::TrafficSnapshot decoded = {};
  multiplayer::jak2::wire::from_packet(*decoded_packet, decoded);
  ASSERT_EQ(decoded.vehicles.size(), 1u);
  EXPECT_EQ(decoded.vehicles[0].rider_player_slots[0],
            multiplayer::jak2::core::kTrafficVehicleCivilianRiderId);
  EXPECT_EQ(decoded.vehicles[0].target_player_slot, multiplayer::jak2::core::kInvalidPlayerSlot);
}

TEST(Jak2Protocol, PedestrianRecordEncodesAndDecodesLosslessly) {
  multiplayer::jak2::wire::PedestrianStateRecord upright = {};
  upright.net_id = 555;
  upright.position = {100.0f, 200.0f, 300.0f};
  upright.quaternion = {0.0f, 0.38268343f, 0.0f, 0.92387953f};
  upright.state_id = 23;
  upright.flags = 0x3;
  upright.target_player_slot = 4;
  auto tilted = upright;
  tilted.net_id = 600;
  tilted.position = {-900.0f, 250.0f, 4000.0f};
  tilted.quaternion = {0.1f, -0.3f, 0.5f, -0.80622577f};
  tilted.target_player_slot = multiplayer::jak2::wire::kWireInvalidPlayerSlot;
  tilted.handover_target = 2;

  multiplayer::jak2::wire::PedestrianStateBatchPacket packet = {};
  packet.pedestrians = {upright, tilted};
  const auto bytes = multiplayer::platform::wire::encode_packet(packet);
  ASSERT_TRUE(bytes.has_value());
  const auto decoded_packet = multiplayer::platform::wire::decode_packet<
      multiplayer::jak2::wire::PedestrianStateBatchPacket>(*bytes);
  ASSERT_TRUE(decoded_packet.has_value());
  ASSERT_EQ(decoded_packet->pedestrians.size(), 2u);
  ASSERT_EQ(bytes->size(), 35u);
  for (size_t index = 0; index < packet.pedestrians.size(); ++index) {
    const auto& input = packet.pedestrians[index];
    const auto& output = decoded_packet->pedestrians[index];
    EXPECT_EQ(output.net_id, input.net_id);
    EXPECT_EQ(output.state_id, input.state_id);
    EXPECT_EQ(output.flags, input.flags);
    EXPECT_EQ(output.target_player_slot, input.target_player_slot);
    EXPECT_EQ(output.handover_target, input.handover_target);
    for (size_t axis = 0; axis < input.position.size(); ++axis) {
      EXPECT_NEAR(output.position[axis], input.position[axis],
                  multiplayer::platform::wire::kPositionResolution / 2.0f);
    }
    const float sign = index == 0 ? 1.0f : -1.0f;
    for (size_t component = 0; component < input.quaternion.size(); ++component) {
      EXPECT_NEAR(output.quaternion[component], sign * input.quaternion[component], 1e-4f);
    }
  }
  multiplayer::jak2::core::TrafficSnapshot snapshot;
  multiplayer::jak2::wire::from_packet(*decoded_packet, snapshot);
  ASSERT_EQ(snapshot.pedestrians.size(), 2u);
  EXPECT_EQ(multiplayer::platform::wire::encode_packet(
                multiplayer::jak2::wire::to_pedestrian_state_batch_packet(snapshot)),
            bytes);
  for (size_t length = 0; length < bytes->size(); ++length) {
    EXPECT_FALSE(
        multiplayer::platform::wire::decode_packet<
            multiplayer::jak2::wire::PedestrianStateBatchPacket>(std::span(*bytes).first(length)));
  }
  auto trailing = *bytes;
  trailing.push_back(0);
  EXPECT_FALSE(multiplayer::platform::wire::decode_packet<
               multiplayer::jak2::wire::PedestrianStateBatchPacket>(trailing));
}

TEST(Jak2Protocol, PedestrianAppearancePreservesEveryScaleCodeWithoutGrowingPacket) {
  using namespace multiplayer;
  for (uint32_t width = 0; width < 16; ++width) {
    for (uint32_t height = 0; height < 16; ++height) {
      SCOPED_TRACE(width);
      SCOPED_TRACE(height);
      const uint32_t parts = ((width + height) & 1) ? 0x007ffeb1 : 0x00ffffff;
      const uint32_t appearance = parts | (width << 24) | (height << 28);
      jak2::core::TrafficSpawnBatch batch;
      batch.pedestrians.push_back({.net_id = jak2::core::kTrafficPedestrianNetIdClass | 555,
                                   .appearance_mask = appearance});
      const auto bytes = platform::wire::encode_packet(jak2::wire::to_packet(batch));
      ASSERT_TRUE(bytes);
      ASSERT_EQ(bytes->size(), 14u);
      const auto decoded =
          platform::wire::decode_packet<jak2::wire::TrafficSpawnBatchPacket>(*bytes);
      ASSERT_TRUE(decoded);
      jak2::wire::from_packet(*decoded, batch);
      ASSERT_EQ(batch.pedestrians.size(), 1u);
      EXPECT_EQ(batch.pedestrians[0].appearance_mask, appearance);
      EXPECT_EQ(batch.pedestrians[0].appearance_mask & 0x00ffffff, parts);
    }
  }
}

TEST(Jak2Protocol, RejectsTruncatedBuffer) {
  multiplayer::jak2::wire::VehicleStateBatchPacket packet = {};
  packet.vehicles.push_back({.net_id = 1});
  const auto encoded = multiplayer::platform::wire::encode_packet(packet);
  ASSERT_TRUE(encoded.has_value());

  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::VehicleStateBatchPacket>(
          std::span(*encoded).first(encoded->size() - 1))
          .has_value());
  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::VehicleStateBatchPacket>(
          std::span(*encoded).first(
              (multiplayer::jak2::wire::kVehicleStateBatchPacketPrefixWireBits + 7) / 8 - 1))
          .has_value());
}

TEST(Jak2Protocol, RejectsOversizedSnapshotsInsteadOfTruncating) {
  multiplayer::jak2::core::TrafficSnapshot pedestrians = {};
  pedestrians.pedestrians.resize(multiplayer::jak2::core::kMaxPedestrians);
  const auto full_batch = multiplayer::platform::wire::encode_packet(
      multiplayer::jak2::wire::to_pedestrian_state_batch_packet(pedestrians));
  ASSERT_TRUE(full_batch);
  EXPECT_LE(full_batch->size(),
            multiplayer::jak2::wire::PedestrianStateBatchPacket::kPolicy.maximum_payload_bytes);
  pedestrians.pedestrians.resize(multiplayer::jak2::core::kMaxPedestrians + 1);
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(
                   multiplayer::jak2::wire::to_pedestrian_state_batch_packet(pedestrians))
                   .has_value());

  multiplayer::jak2::core::TrafficSnapshot vehicles = {};
  vehicles.vehicles.resize(multiplayer::jak2::core::kMaxVehicles);
  const auto full_vehicle_batch = multiplayer::platform::wire::encode_packet(
      multiplayer::jak2::wire::to_vehicle_state_batch_packet(vehicles));
  ASSERT_TRUE(full_vehicle_batch);
  EXPECT_LE(full_vehicle_batch->size(),
            multiplayer::jak2::wire::VehicleStateBatchPacket::kPolicy.maximum_payload_bytes);
  vehicles.vehicles.resize(multiplayer::jak2::core::kMaxVehicles + 1);
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(
                   multiplayer::jak2::wire::to_vehicle_state_batch_packet(vehicles))
                   .has_value());
}

TEST(Jak2Protocol, PredictedTrafficRecordsCarryOnlySortedIds) {
  using namespace multiplayer;
  jak2::core::TrafficSnapshot snapshot = {.kind = jak2::core::TrafficSnapshot::Kind::VEHICLES};
  snapshot.vehicles = {{.net_id = 0x20000009u, .predicted = true},
                       {.net_id = 0x20000005u, .predicted = true}};
  auto packet = jak2::wire::to_vehicle_state_batch_packet(snapshot);
  const auto bytes = platform::wire::encode_packet(packet);
  ASSERT_TRUE(bytes);
  EXPECT_EQ(bytes->size(), 21u);
  const auto decoded = platform::wire::decode_packet<jak2::wire::VehicleStateBatchPacket>(*bytes);
  ASSERT_TRUE(decoded);
  ASSERT_EQ(decoded->vehicles.size(), 2u);
  EXPECT_EQ(decoded->vehicles[0].net_id, 0x20000005u);
  EXPECT_EQ(decoded->vehicles[1].net_id, 0x20000009u);
  EXPECT_TRUE(decoded->vehicles[0].predicted);
  EXPECT_TRUE(decoded->vehicles[1].predicted);
  std::swap(packet.vehicles[0], packet.vehicles[1]);
  EXPECT_FALSE(platform::wire::encode_packet(packet));
}
