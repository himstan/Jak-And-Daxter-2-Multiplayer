#include <array>
#include <limits>
#include <span>
#include <vector>

#include "game/multiplayer/jak2/core/replication_state.h"
#include "game/multiplayer/jak2/wire/lobby_summary.h"
#include "game/multiplayer/jak2/wire/event_types.h"
#include "game/multiplayer/jak2/wire/packets/airlock_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/bootstrap_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/enemy_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/gungame_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/pedestrian_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_rules_packet.h"
#include "game/multiplayer/jak2/wire/packets/player_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/traffic_authority_state_packet.h"
#include "game/multiplayer/jak2/wire/packets/vehicle_state_batch_packet.h"
#include "game/multiplayer/jak2/wire/packets/world_state_packet.h"
#include "game/multiplayer/platform/core/message_policy.h"
#include "game/multiplayer/platform/wire/quantization.h"
#include "gtest/gtest.h"
#include "test/multiplayer/jak2/unit/packet_test_helpers.h"

namespace mp_test = multiplayer::jak2::test;

TEST(Jak2Protocol, GameplayBodyAndHostReencodeAreCanonical) {
  const std::vector<uint8_t> bytes = {1, 30, 1, 0x7f};
  const auto decoded = mp_test::decode_events(
      bytes, {.connection_id = 9, .authenticated_player_slot = 0, .from_host = true});
  ASSERT_TRUE(decoded);
  const auto reencoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(*decoded));
  ASSERT_TRUE(reencoded);
  EXPECT_EQ(*reencoded, bytes);
}

TEST(Jak2Protocol, EventEnvelopesPreserveEveryPayloadByte) {
  constexpr std::array<uint8_t, 71> sizes = {
      12,   12, 4,    64,   4,  64, 64, 64, 17, 5,  64, 0,  0, 62, 62, 0,  0,  32, 39, 39, 39,
      4,    55, 9,    61,   13, 20, 37, 46, 1,  53, 17, 37, 9, 17, 1,  32, 32, 0,  0,  52, 0xff,
      0xff, 8,  0xff, 0xff, 4,  4,  4,  4,  1,  22, 18, 0,  0, 0,  31, 0,  12, 4,  1, 9, 4, 4, 4, 18, 1, 17, 1, 9, 2};
  for (uint8_t id = 1; id <= sizes.size(); ++id) {
    SCOPED_TRACE(id);
    if (sizes[id - 1] == 0xff) {
      EXPECT_EQ(multiplayer::jak2::wire::event_descriptor(id), nullptr);
      continue;
    }
    std::vector<uint8_t> bytes = {1, id, sizes[id - 1]};
    for (uint8_t index = 0; index < sizes[id - 1]; ++index) {
      bytes.push_back(static_cast<uint8_t>(id + index * 3));
    }
    if (id == 10) {
      bytes[7] = 2;
    }
    const auto decoded = mp_test::decode_events(bytes, {.authenticated_player_slot = 2});
    ASSERT_TRUE(decoded);
    const auto& batch = *decoded;
    ASSERT_EQ(batch.events.size(), 1u);
    const auto& event = batch.events.front();
    EXPECT_EQ(event.event_id, id);
    EXPECT_EQ(event.payload_size, sizes[id - 1]);
    EXPECT_TRUE(std::equal(bytes.begin() + 3, bytes.end(), event.payload.begin()));
    const auto encoded =
        multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(
            multiplayer::jak2::core::GameEventBatch{.events = {event}}));
    ASSERT_TRUE(encoded);
    EXPECT_EQ(*encoded, bytes);
    for (size_t length = 0; length < bytes.size(); ++length) {
      EXPECT_FALSE(mp_test::decode_events(std::span(bytes).first(length), {}));
    }
    bytes[0] = 2;
    EXPECT_FALSE(mp_test::decode_events(bytes, {}));
    bytes[0] = 1;
    bytes.push_back(0);
    EXPECT_FALSE(mp_test::decode_events(bytes, {}));
  }
}

namespace {
template <typename Model>
void expect_exact_packet(const Model& payload, const std::vector<uint8_t>& expected) {
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(payload));
  ASSERT_TRUE(encoded);
  EXPECT_EQ(*encoded, expected);
  for (size_t size = 0; size < expected.size(); ++size) {
    SCOPED_TRACE(size);
    using Packet = decltype(multiplayer::jak2::wire::to_packet(payload));
    const auto truncated = multiplayer::platform::wire::decode_packet<Packet>(
        std::span<const uint8_t>(expected.data(), size));
    EXPECT_FALSE(truncated);
  }
  auto trailing = expected;
  trailing.push_back(0);
  using Packet = decltype(multiplayer::jak2::wire::to_packet(payload));
  EXPECT_FALSE(multiplayer::platform::wire::decode_packet<Packet>(trailing));
}
}  // namespace

TEST(Jak2Protocol, PlayerStateWireFormatPreservesEveryField) {
  const std::vector<uint8_t> bytes = {120, 86,  52,  18,  3,   0,   16,  0,   0,   1,   0,   16,  0,
                                      16,  0,   32,  0,   64,  1,   128, 98,  136, 2,   102, 12,  68,
                                      16,  34,  6,   170, 36,  204, 70,  39,  208, 188, 26,  225, 222,
                                      14,  0,   148, 2,   0,   0,   20,  75,  109, 231, 214, 3, 192, 3};
  multiplayer::jak2::core::PlayerState state = {};
  state.player_slot = 2;
  state.sample_time_ms = 0x12345678;
  state.activity = multiplayer::jak2::core::PlayerActivity::IN_GAME;
  state.position = {1.0f, -2.0f, 3.0f};
  state.angle = 0.5f;
  state.velocity = {4.0f, -8.0f, 16.0f};
  state.state_id = 0x31;
  state.levels[0] = {.level_id = 0x44, .flags = 0x01};
  state.levels[1] = {.level_id = 0x33, .flags = 0x06};
  state.levels[2] = {.level_id = 0x22, .flags = 0x08};
  state.levels[3] = {.level_id = 0x11, .flags = 0x03};
  state.levels[4] = {.level_id = 0x55, .flags = 0x12};
  state.levels[5] = {.level_id = 0x66, .flags = 0xa3};
  state.primary_level_slot = 3;
  state.darkjak_stage = 2;
  state.buttons = 0xabcd;
  state.leftx = 0x11;
  state.lefty = 0xee;
  state.spectator_only = true;
  state.turret_active = true;
  state.respawn_flags = 5;
  state.hit_invulnerable = true;
  state.typing = true;
  state.camera_angle_y = -0.25f;
  state.ride_aim_pitch = -4096;
  state.vehicle_id = 0x40000029;
  state.vehicle_seat = 1;
  state.equipped_weapon = 4;
  state.action_sequence = 0xa5;
  state.action_state_id = 0xb6;
  state.riding_along_player_slot = 3;
  state.mission_flags = 3;
  state.visual_secrets = 5;
  state.chain_flags = 15;
  state.selected_traffic_authority = 5;
  expect_exact_packet(state, bytes);
  const auto decoded = mp_test::decode_player(bytes, {.authenticated_player_slot = 2});
  ASSERT_TRUE(decoded);
  const auto& actual = *decoded;
  EXPECT_EQ(actual.player_slot, 2u);
  EXPECT_EQ(actual.sample_time_ms, 0x12345678u);
  EXPECT_EQ(actual.activity, multiplayer::jak2::core::PlayerActivity::IN_GAME);
  for (size_t axis = 0; axis < state.position.size(); ++axis) {
    EXPECT_NEAR(actual.position[axis], state.position[axis],
                multiplayer::platform::wire::kPositionResolution / 2.0f);
    EXPECT_NEAR(actual.velocity[axis], state.velocity[axis],
                multiplayer::platform::wire::kLinearVelocityResolution / 2.0f);
  }
  EXPECT_NEAR(actual.angle, 0.5f, multiplayer::platform::wire::kAngleResolution / 2.0f);
  EXPECT_EQ(actual.state_id, 0x31u);
  for (size_t level = 0; level < state.levels.size(); ++level) {
    EXPECT_EQ(actual.levels[level].level_id, state.levels[level].level_id);
    EXPECT_EQ(actual.levels[level].flags, state.levels[level].flags);
  }
  EXPECT_EQ(actual.primary_level_slot, 3u);
  EXPECT_EQ(actual.darkjak_stage, 2u);
  EXPECT_EQ(actual.buttons, 0xabcdu);
  EXPECT_EQ(actual.leftx, 0x11u);
  EXPECT_EQ(actual.lefty, 0xeeu);
  EXPECT_TRUE(actual.spectator_only);
  EXPECT_FALSE(actual.scene_active);
  EXPECT_TRUE(actual.turret_active);
  EXPECT_EQ(actual.respawn_flags, 5u);
  EXPECT_TRUE(actual.hit_invulnerable);
  EXPECT_TRUE(actual.typing);
  EXPECT_NEAR(actual.camera_angle_y, -0.25f, multiplayer::platform::wire::kAngleResolution / 2.0f);
  EXPECT_EQ(actual.ride_aim_pitch, state.ride_aim_pitch);
  EXPECT_EQ(actual.vehicle_id, 0x40000029u);
  EXPECT_EQ(actual.vehicle_seat, 1u);
  EXPECT_EQ(actual.equipped_weapon, 4u);
  EXPECT_EQ(actual.action_sequence, 0xa5u);
  EXPECT_EQ(actual.action_state_id, 0xb6u);
  EXPECT_EQ(actual.riding_along_player_slot, 3u);
  EXPECT_EQ(actual.selected_traffic_authority, 5u);
  EXPECT_EQ(actual.mission_flags, 3u);
  EXPECT_EQ(actual.visual_secrets, 5u);
  EXPECT_EQ(actual.chain_flags, 15u);
  EXPECT_FALSE(mp_test::decode_player(std::span(bytes).first(bytes.size() - 1),
                                      {.authenticated_player_slot = 2}));
  state.ride_aim_pitch = 8193;
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(state)));
}

TEST(Jak2Protocol, PlayerVehicleWireFormatPreservesCivilianAndVacantRiders) {
  const std::vector<uint8_t> bytes = {
      120, 86,  52, 18, 41, 0, 0,  64, 3,  4, 5,  0, 128, 0, 0,   8,  0,   128, 254, 255, 251, 255,
      251, 255, 3,  0,  20, 0, 40, 0,  16, 0, 16, 0, 16,  0, 144, 68, 166, 145, 128, 240, 7};
  multiplayer::jak2::core::PlayerVehicleState state = {};
  state.player_slot = 2;
  auto& vehicle = state.vehicle;
  vehicle.sample_time_ms = 0x12345678;
  vehicle.net_id = 0x40000029;
  vehicle.vehicle_type = 3;
  vehicle.color_index = 4;
  vehicle.state_id = 5;
  vehicle.target_player_slot = 0;
  vehicle.position = {1.0f, 2.0f, 3.0f};
  vehicle.quaternion[3] = 1.0f;
  vehicle.linear_velocity = {4.0f, 8.0f, 16.0f};
  vehicle.angular_velocity = {-1.0f, -2.0f, -4.0f};
  vehicle.state_flags = 0x12;
  vehicle.hit_points = 200;
  vehicle.level_id = 0x1234;
  vehicle.rider_player_slots = {0, 1, 0xfffffffe, 0xff};
  expect_exact_packet(state, bytes);
  const auto decoded = mp_test::decode_player_vehicle(bytes, {.authenticated_player_slot = 2});
  ASSERT_TRUE(decoded);
  const auto& actual = *decoded;
  EXPECT_EQ(actual.player_slot, 2u);
  EXPECT_EQ(actual.vehicle.sample_time_ms, 0x12345678u);
  EXPECT_EQ(actual.vehicle.net_id, vehicle.net_id);
  EXPECT_EQ(actual.vehicle.vehicle_type, 3u);
  EXPECT_EQ(actual.vehicle.color_index, 4u);
  EXPECT_EQ(actual.vehicle.state_id, 5u);
  EXPECT_EQ(actual.vehicle.target_player_slot, 0u);
  for (size_t axis = 0; axis < vehicle.position.size(); ++axis) {
    EXPECT_NEAR(actual.vehicle.position[axis], vehicle.position[axis],
                multiplayer::platform::wire::kVehiclePositionResolution / 2.0f);
    EXPECT_NEAR(actual.vehicle.linear_velocity[axis], vehicle.linear_velocity[axis],
                multiplayer::platform::wire::kLinearVelocityResolution / 2.0f);
    EXPECT_NEAR(actual.vehicle.angular_velocity[axis], vehicle.angular_velocity[axis],
                multiplayer::platform::wire::kAngularVelocityResolution / 2.0f);
  }
  EXPECT_EQ(actual.vehicle.quaternion, vehicle.quaternion);
  EXPECT_EQ(actual.vehicle.state_flags, 0x12u);
  EXPECT_EQ(actual.vehicle.hit_points, 200u);
  EXPECT_EQ(actual.vehicle.level_id, 0x1234u);
  EXPECT_EQ(actual.vehicle.rider_player_slots, vehicle.rider_player_slots);
  multiplayer::jak2::core::ReplicationState replication;
  ASSERT_TRUE(replication.players().apply(
      *decoded, {.sequence = 0x01020304, .source = {.authenticated_player_slot = 2}}));
  EXPECT_EQ(replication.players().player_vehicles()[2].vehicle.rider_player_slots,
            vehicle.rider_player_slots);
  auto malformed = bytes;
  malformed[40] = static_cast<uint8_t>((malformed[40] & ~0x60u) | 0x40u);
  EXPECT_FALSE(mp_test::decode_player_vehicle(malformed, {.authenticated_player_slot = 2}));
}

TEST(Jak2Protocol, TurretWireFormatKeepsYawBeforePitchBeforePathProgress) {
  const std::vector<uint8_t> bytes = {0x29, 0, 0, 0x40, 0, 0x40, 0, 0x40, 0x34, 0x12};
  multiplayer::jak2::core::TurretState state = {};
  state.player_slot = 2;
  state.turret_aid = 0x40000029;
  state.rotation_y = -0.5f;
  state.rotation_x = 0.25f;
  state.path_progress = 0x1234;
  expect_exact_packet(state, bytes);
  const auto decoded = mp_test::decode_turret(bytes, {.authenticated_player_slot = 2});
  ASSERT_TRUE(decoded);
  const auto& actual = *decoded;
  EXPECT_EQ(actual.player_slot, 2u);
  EXPECT_EQ(actual.turret_aid, 0x40000029u);
  EXPECT_NEAR(actual.rotation_y, -0.5f, multiplayer::platform::wire::kAngleResolution / 2.0f);
  EXPECT_NEAR(actual.rotation_x, 0.25f, multiplayer::platform::wire::kAngleResolution / 2.0f);
  EXPECT_EQ(actual.path_progress, 0x1234u);
}

TEST(Jak2Protocol, AuthorityWireFormatKeepsRevisionSeparateFromPacketSequence) {
  const std::vector<uint8_t> bytes = {0x44, 0x33, 0x22, 0x11, 0, 0x22, 0xff, 2};
  multiplayer::jak2::core::TrafficAuthority authority = {};
  authority.revision = 0x11223344;
  authority.assignments = {0, 0, 2, 2, 0xff, 0xff, 2, 0};
  expect_exact_packet(authority, bytes);
  const auto decoded =
      mp_test::decode_authority(bytes, {.authenticated_player_slot = 0, .from_host = true});
  ASSERT_TRUE(decoded);
  const auto& actual = *decoded;
  EXPECT_EQ(actual.revision, 0x11223344u);
  EXPECT_EQ(actual.assignments, authority.assignments);
}

TEST(Jak2Protocol, TrafficAuthorityRoundTripsAllAssignments) {
  multiplayer::jak2::core::TrafficAuthority authority = {};
  authority.revision = 4;
  authority.assignments.fill(multiplayer::jak2::core::kInvalidPlayerSlot);
  authority.assignments[1] = 1;
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(authority));
  ASSERT_TRUE(encoded);
  multiplayer::jak2::core::TrafficAuthority decoded = {};
  const auto packet = multiplayer::platform::wire::decode_packet<
      multiplayer::jak2::wire::TrafficAuthorityStatePacket>(*encoded);
  ASSERT_TRUE(packet);
  multiplayer::jak2::wire::from_packet(*packet, decoded);
  EXPECT_EQ(decoded.revision, 4u);
  EXPECT_EQ(decoded.assignments[1], 1u);
  EXPECT_EQ(decoded.assignments[2], multiplayer::jak2::core::kInvalidPlayerSlot);
}

TEST(Jak2Protocol, BootstrapRejectsTruncationAndTrailingBytes) {
  multiplayer::jak2::core::BootstrapState bootstrap = {};
  bootstrap.host_continue[0] = 'x';
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(bootstrap));
  ASSERT_TRUE(encoded);
  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::BootstrapStatePacket>(
          std::span<const uint8_t>(encoded->data(), encoded->size() - 1)));
  std::vector<uint8_t> trailing = *encoded;
  trailing.push_back(0);
  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::BootstrapStatePacket>(
          trailing));
}

TEST(Jak2Protocol, AirlockUsesCountedWireSize) {
  multiplayer::jak2::core::AirlockSnapshot snapshot = {};
  snapshot.states.push_back({.airlock_aid = 12, .state_id = 3, .level_id = 4});
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(snapshot));
  ASSERT_TRUE(encoded);
  EXPECT_EQ(encoded->size(), 11u);
}

TEST(Jak2Protocol, AirlockPayloadOmitsSequenceAndRelaySource) {
  multiplayer::jak2::core::AirlockSnapshot snapshot = {};
  snapshot.source_player_slot = 2;
  snapshot.sequence = 7;
  snapshot.states = {{.airlock_aid = 11, .state_id = 3}};
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(snapshot));
  ASSERT_TRUE(encoded);
  EXPECT_EQ((*encoded)[0] & 0x07u, 1u);
  multiplayer::jak2::core::AirlockSnapshot decoded;
  const auto packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::AirlockStateBatchPacket>(
          *encoded);
  ASSERT_TRUE(packet);
  multiplayer::jak2::wire::from_packet(*packet, decoded);
  EXPECT_EQ(decoded.sequence, 0u);
  EXPECT_EQ(decoded.source_player_slot, multiplayer::jak2::core::kInvalidPlayerSlot);
}

TEST(Jak2Protocol, EnemyBatchSupportsSchemaCapacityButNoMore) {
  multiplayer::jak2::core::EnemySnapshot snapshot = {};
  snapshot.source_player_slot = 1;
  snapshot.enemies.resize(multiplayer::jak2::core::kMaxEnemies);
  for (uint32_t index = 0; index < snapshot.enemies.size(); ++index) {
    snapshot.enemies[index].actor_id = index + 1;
  }
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(snapshot));
  ASSERT_TRUE(encoded);
  EXPECT_EQ(encoded->size(),
            (&multiplayer::jak2::wire::EnemyStateBatchPacket::kPolicy)->maximum_payload_bytes);
  multiplayer::jak2::core::EnemySnapshot decoded = {};
  const auto packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::EnemyStateBatchPacket>(
          *encoded);
  ASSERT_TRUE(packet);
  multiplayer::jak2::wire::from_packet(*packet, decoded);
  EXPECT_EQ(decoded.enemies.size(), multiplayer::jak2::core::kMaxEnemies);

  std::vector<uint8_t> malformed = *encoded;
  malformed[4] = static_cast<uint8_t>(multiplayer::jak2::core::kMaxEnemies + 1);
  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::EnemyStateBatchPacket>(
          malformed));
  snapshot.enemies.push_back({.actor_id = 99});
  EXPECT_FALSE(
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(snapshot)));
}

TEST(Jak2Protocol, PedestrianAndVehiclePacketsRemainSeparate) {
  multiplayer::jak2::core::TrafficSnapshot pedestrians = {};
  pedestrians.kind = multiplayer::jak2::core::TrafficSnapshot::Kind::PEDESTRIANS;
  pedestrians.source_player_slot = 1;
  pedestrians.pedestrians.push_back({.net_id = 0x10010001u});
  multiplayer::jak2::core::TrafficSnapshot vehicles = {};
  vehicles.kind = multiplayer::jak2::core::TrafficSnapshot::Kind::VEHICLES;
  vehicles.source_player_slot = 1;
  vehicles.vehicles.push_back({.net_id = 0x20010001u});
  const auto pedestrian_bytes = multiplayer::platform::wire::encode_packet(
      multiplayer::jak2::wire::to_pedestrian_state_batch_packet(pedestrians));
  const auto vehicle_bytes = multiplayer::platform::wire::encode_packet(
      multiplayer::jak2::wire::to_vehicle_state_batch_packet(vehicles));
  ASSERT_TRUE(pedestrian_bytes);
  ASSERT_TRUE(vehicle_bytes);
  EXPECT_EQ(pedestrian_bytes->size(), 24u);
  EXPECT_EQ(vehicle_bytes->size(), 40u);
}

TEST(Jak2Protocol, EnemyDecodeInfersOwnerForHostRelay) {
  multiplayer::jak2::core::EnemySnapshot snapshot = {};
  snapshot.enemies.push_back({.actor_id = 7, .owner_player_slot = 2});
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(snapshot));
  ASSERT_TRUE(encoded);
  const auto decoded =
      mp_test::decode_enemies(*encoded, {.authenticated_player_slot = 2, .from_host = true});
  ASSERT_TRUE(decoded);
  const auto& enemy = *decoded;
  EXPECT_EQ(enemy.source_player_slot, 2u);
}

TEST(Jak2Protocol, PlayerActivityRoundTripsInTwoBitsWithoutChangingSize) {
  for (uint8_t value = 0; value <= 3; ++value) {
    SCOPED_TRACE(value);
    multiplayer::jak2::core::PlayerState state = {};
    state.player_slot = 1;
    state.activity = static_cast<multiplayer::jak2::core::PlayerActivity>(value);
    const auto encoded =
        multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(state));
    ASSERT_TRUE(encoded);
    ASSERT_EQ(encoded->size(), 51u);
    multiplayer::jak2::core::PlayerState decoded = {};
    const auto packet =
        multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::PlayerStatePacket>(
            *encoded);
    ASSERT_TRUE(packet);
    multiplayer::jak2::wire::from_packet(*packet, decoded);
    EXPECT_EQ(decoded.activity, state.activity);
  }

  multiplayer::jak2::wire::PlayerStatePacket invalid = {};
  invalid.activity = static_cast<multiplayer::jak2::core::PlayerActivity>(4);
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(invalid));
}

TEST(Jak2Protocol, PlayerRideAnchorIsOptionalAndRoundTrips) {
  multiplayer::jak2::core::PlayerState state = {};
  state.activity = multiplayer::jak2::core::PlayerActivity::IN_GAME;
  state.position = {8192.0f, 4096.0f, -8192.0f};
  state.anchor_id = 0x12345;
  state.anchor_offset = {128.0f, -64.0f, 4096.0f};
  state.equipped_weapon = 5;
  state.riding_along_player_slot = 2;
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(state));
  ASSERT_TRUE(encoded);
  EXPECT_EQ(encoded->size(),
            (&multiplayer::jak2::wire::PlayerStatePacket::kPolicy)->maximum_payload_bytes);
  const auto packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::PlayerStatePacket>(
          *encoded);
  ASSERT_TRUE(packet);
  multiplayer::jak2::core::PlayerState decoded = {};
  multiplayer::jak2::wire::from_packet(*packet, decoded);
  EXPECT_EQ(decoded.anchor_id, state.anchor_id);
  EXPECT_EQ(decoded.anchor_offset, state.anchor_offset);
  EXPECT_EQ(decoded.position, state.position);
  EXPECT_EQ(decoded.equipped_weapon, 5u);
  auto invalid = multiplayer::jak2::wire::to_packet(state);
  invalid.equipped_weapon = 6;
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(invalid));
}

TEST(Jak2Protocol, QuantizationRejectsNonFiniteAndOutOfRangeValues) {
  multiplayer::jak2::wire::PlayerStatePacket packet = {};
  packet.position[0] = std::numeric_limits<float>::quiet_NaN();
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(packet).has_value());
  packet.position[0] =
      multiplayer::platform::wire::kPositionMax + multiplayer::platform::wire::kPositionResolution;
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(packet).has_value());
}

TEST(Jak2Protocol, StripCoordinatesRoundTripAccurately) {
  multiplayer::jak2::wire::PlayerStatePacket packet = {};
  packet.activity = multiplayer::jak2::core::PlayerActivity::IN_GAME;
  packet.position = {11098202.0f, 469663.34f, 371692.34f};
  const auto encoded = multiplayer::platform::wire::encode_packet(packet);
  ASSERT_TRUE(encoded.has_value());
  ASSERT_EQ(encoded->size(), 51u);

  const auto decoded =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::PlayerStatePacket>(
          *encoded);
  ASSERT_TRUE(decoded.has_value());
  for (size_t axis = 0; axis < packet.position.size(); ++axis) {
    EXPECT_NEAR(decoded->position[axis], packet.position[axis],
                multiplayer::platform::wire::kPositionResolution);
  }

  multiplayer::jak2::wire::BootstrapStatePacket bootstrap = {};
  bootstrap.host_spawn_position = packet.position;
  const auto encoded_bootstrap = multiplayer::platform::wire::encode_packet(bootstrap);
  ASSERT_TRUE(encoded_bootstrap.has_value());
  const auto decoded_bootstrap =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::BootstrapStatePacket>(
          *encoded_bootstrap);
  ASSERT_TRUE(decoded_bootstrap.has_value());
  for (size_t axis = 0; axis < packet.position.size(); ++axis) {
    EXPECT_NEAR(decoded_bootstrap->host_spawn_position[axis], packet.position[axis],
                multiplayer::platform::wire::kPositionResolution);
  }
}

TEST(Jak2Protocol, CompactReferenceCodesRejectReservedValues) {
  multiplayer::jak2::wire::PlayerStatePacket player = {};
  player.riding_along_player_slot = 8;
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(player).has_value());

  multiplayer::jak2::wire::TrafficAuthorityStatePacket authority = {};
  authority.revision = 1;
  authority.assignments.fill(multiplayer::jak2::wire::kWireInvalidPlayerSlot);
  authority.assignments[0] = 8;
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(authority).has_value());

  multiplayer::jak2::wire::VehicleStateBatchPacket vehicles = {};
  multiplayer::jak2::wire::VehicleStateRecord vehicle = {};
  vehicle.net_id = 1;
  vehicle.rider_player_slots[0] = 8;
  vehicles.vehicles.push_back(vehicle);
  EXPECT_FALSE(multiplayer::platform::wire::encode_packet(vehicles).has_value());
}

TEST(Jak2Protocol, TypedDecodeRejectsEmptyPackets) {
  EXPECT_FALSE(
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::PlayerStatePacket>({}));
}

TEST(Jak2Protocol, WorldEndianFieldsRoundTripWithoutEnvelopeSequence) {
  multiplayer::jak2::core::WorldState state = {};
  state.clock = 123;
  const auto encoded =
      multiplayer::platform::wire::encode_packet(multiplayer::jak2::wire::to_packet(state));
  ASSERT_TRUE(encoded);
  EXPECT_EQ((*encoded)[0], 123u);
  EXPECT_EQ((*encoded)[1], 0u);
  multiplayer::jak2::core::WorldState decoded = {};
  const auto packet =
      multiplayer::platform::wire::decode_packet<multiplayer::jak2::wire::WorldStatePacket>(
          *encoded);
  ASSERT_TRUE(packet);
  multiplayer::jak2::wire::from_packet(*packet, decoded);
  EXPECT_EQ(decoded.clock, 123u);
}

TEST(Jak2Protocol, GungameStateUsesCompleteCompactTargetCollection) {
  using namespace multiplayer;
  jak2::core::GungameState state = {.run_id = 0x01020304,
                                    .score = -2,
                                    .elapsed_time = -120,
                                    .course_id = 3,
                                    .phase = jak2::core::GungamePhase::COURSE,
                                    .red_intro_step = 4,
                                    .yellow_intro_step = 3,
                                    .end_door = 1,
                                    .open_end = true};
  state.targets = {{.state = jak2::core::GungameTargetState::NOT_SPAWNED},
                   {.spawn_time = 300, .state = jak2::core::GungameTargetState::SPAWNED},
                   {.spawn_time = 600, .state = jak2::core::GungameTargetState::BROKEN}};
  auto bytes = platform::wire::encode_packet(jak2::wire::to_packet(state));
  ASSERT_TRUE(bytes);
  EXPECT_EQ(*bytes, (std::vector<uint8_t>{4,   3, 2, 1,  254, 255, 255, 255, 136, 255, 255,
                                          255, 3, 0, 3,  3,   4,   3,   1,   1,   36,  0,
                                          0,   0, 0, 44, 1,   0,   0,   88,  2,   0,   0}));
  for (const size_t count : {137u, 191u, 209u, 109u, 257u, 7705u}) {
    state.targets.resize(count, {.state = jak2::core::GungameTargetState::BROKEN});
    bytes = platform::wire::encode_packet(jak2::wire::to_packet(state));
    ASSERT_TRUE(bytes);
    EXPECT_EQ(bytes->size(), 20 + (count + 3) / 4 + count * 4);
    auto decoded = platform::wire::decode_packet<jak2::wire::GungameStatePacket>(*bytes);
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->state.targets, state.targets);
    EXPECT_EQ(decoded->state.score, -2);
    EXPECT_EQ(decoded->state.elapsed_time, -120);
  }
  state.targets.resize(7706);
  EXPECT_FALSE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
}

TEST(Jak2Protocol, GungameStateRejectsMalformedAndInconsistentBodies) {
  using namespace multiplayer;
  jak2::core::GungameState state = {
      .run_id = 1,
      .course_id = 1,
      .phase = jak2::core::GungamePhase::COURSE,
      .targets = {{.state = jak2::core::GungameTargetState::SPAWNED}}};
  const auto encoded = platform::wire::encode_packet(jak2::wire::to_packet(state));
  ASSERT_TRUE(encoded);
  for (size_t size = 0; size < encoded->size(); ++size)
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::GungameStatePacket>(
        std::span(*encoded).first(size)));
  for (const auto [offset, value] : std::vector<std::pair<size_t, uint8_t>>{
           {0, 0}, {14, 5}, {15, 5}, {16, 5}, {17, 4}, {18, 2}, {19, 2}, {20, 3}}) {
    auto malformed = *encoded;
    malformed[offset] = value;
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::GungameStatePacket>(malformed));
  }
  auto trailing = *encoded;
  trailing.push_back(0);
  EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::GungameStatePacket>(trailing));
  auto oversized_count = *encoded;
  oversized_count[12] = 0xff;
  oversized_count[13] = 0xff;
  EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::GungameStatePacket>(oversized_count));
  state.targets.front().spawn_time = -1;
  EXPECT_FALSE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
  state.targets.front() = {.spawn_time = 1};
  EXPECT_FALSE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
  state.targets.front() = {.state = jak2::core::GungameTargetState::SPAWNED};
  state.phase = jak2::core::GungamePhase::RED_INTRO;
  EXPECT_FALSE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
  state.targets.clear();
  EXPECT_TRUE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
  state.course_id = 2;
  EXPECT_FALSE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
  state = {};
  EXPECT_TRUE(platform::wire::encode_packet(jak2::wire::to_packet(state)));
}

TEST(Jak2Protocol, PlayerRulesRoundTripOnlyInBootstrap) {
  using namespace multiplayer;
  for (const bool collision : {false, true}) {
    for (const bool friendly : {false, true}) {
      for (const uint16_t delay : {0, 20, 65535}) {
        jak2::core::WorldState world = {};
        world.respawn_delay_seconds = delay;
        world.player_collision = collision;
        world.friendly_fire = friendly;
        world.hoverless = !friendly;
        world.debug_permissions = jak2::core::kDebugPermissionMask;
        world.modifiers = 0x80000003u;
        world.game_mode = 3;
        world.speedrun = 0x2b;
        world.speedrun_rules = {.secrets = 0x80000001u,
                                .features = 0x8000000000000002ull,
                                .forbidden_features = 4,
                                .cheats = 8,
                                .name = "Any% Krew"};
        world.summary = "Slot 2 - 34%";
        auto bytes = platform::wire::encode_packet(jak2::wire::to_packet(world));
        ASSERT_TRUE(bytes);
        EXPECT_EQ(bytes->size(), jak2::wire::kWorldStatePacketWireSize);
        const auto packet = platform::wire::decode_packet<jak2::wire::WorldStatePacket>(*bytes);
        ASSERT_TRUE(packet);
        jak2::core::WorldState decoded;
        jak2::wire::from_packet(*packet, decoded);
        EXPECT_EQ(decoded.respawn_delay_seconds, jak2::core::kDefaultRespawnDelaySeconds);
        EXPECT_FALSE(decoded.player_collision);
        EXPECT_FALSE(decoded.friendly_fire);
        auto without_rules = world;
        without_rules.respawn_delay_seconds = jak2::core::kDefaultRespawnDelaySeconds;
        without_rules.player_collision = false;
        without_rules.friendly_fire = false;
        without_rules.hoverless = false;
        without_rules.debug_permissions = 0;
        without_rules.modifiers = 0;
        without_rules.game_mode = 0;
        without_rules.speedrun = 0;
        without_rules.speedrun_rules = {};
        without_rules.summary.clear();
        EXPECT_EQ(platform::wire::encode_packet(jak2::wire::to_packet(without_rules)), bytes);

        jak2::core::BootstrapState bootstrap = {};
        bootstrap.world = world;
        bytes = platform::wire::encode_packet(jak2::wire::to_packet(bootstrap));
        ASSERT_TRUE(bytes);
        EXPECT_EQ(bytes->size(), 266u + world.speedrun_rules.name.size() + world.summary.size());
        auto initial = platform::wire::decode_packet<jak2::wire::BootstrapStatePacket>(*bytes);
        ASSERT_TRUE(initial);
        jak2::core::BootstrapState restored;
        jak2::wire::from_packet(*initial, restored);
        EXPECT_EQ(restored.world.respawn_delay_seconds, delay);
        EXPECT_EQ(restored.world.player_collision, collision);
        EXPECT_EQ(restored.world.friendly_fire, friendly);
        EXPECT_EQ(restored.world.hoverless, !friendly);
        EXPECT_EQ(restored.world.debug_permissions, jak2::core::kDebugPermissionMask);
        EXPECT_EQ(restored.world.modifiers, world.modifiers);
        EXPECT_EQ(restored.world.game_mode, 3);
        EXPECT_EQ(restored.world.speedrun, 0x2b);
        EXPECT_EQ(restored.world.speedrun_rules, world.speedrun_rules);
        EXPECT_EQ(restored.world.summary, world.summary);
        auto invalid = *initial;
        invalid.friendly_fire = 2;
        EXPECT_FALSE(platform::wire::encode_packet(invalid));
        invalid = *initial;
        invalid.hoverless = 2;
        EXPECT_FALSE(platform::wire::encode_packet(invalid));
        invalid = *initial;
        invalid.speedrun_rules.name = "Any%\n";
        EXPECT_FALSE(platform::wire::encode_packet(invalid));
        invalid = *initial;
        invalid.debug_permissions = jak2::core::kDebugPermissionMask + 1;
        EXPECT_FALSE(platform::wire::encode_packet(invalid));
      }
    }
  }
}

TEST(Jak2Protocol, GameSummaryRejectsOverlongAndUnprintableText) {
  using namespace multiplayer;
  jak2::wire::PlayerRulesPacket rules;
  rules.summary = std::string(jak2::core::kGameSummaryBytes - 1, 'a');
  EXPECT_TRUE(platform::wire::encode_packet(rules));
  rules.summary = std::string(jak2::core::kGameSummaryBytes, 'a');
  EXPECT_FALSE(platform::wire::encode_packet(rules));
  rules.summary = std::string("bad") + char(1);
  EXPECT_FALSE(platform::wire::encode_packet(rules));
  jak2::wire::BootstrapStatePacket bootstrap;
  bootstrap.summary = std::string(jak2::core::kGameSummaryBytes, 'a');
  EXPECT_FALSE(platform::wire::encode_packet(bootstrap));
  EXPECT_EQ(jak2::core::printable_game_summary(std::string("Caf" "\xe9") + char(1)), "Caf??");
  EXPECT_EQ(jak2::core::printable_game_summary(bootstrap.summary).size(), jak2::core::kGameSummaryBytes - 1);
}

TEST(Jak2Protocol, LobbySummaryRoundTripsAndRejectsMalformedInput) {
  using namespace multiplayer;
  jak2::wire::LobbySummary summary = {.game_mode = 2,
                                      .summary = "Slot 2 - 34%",
                                      .modifiers = 0x80000001u,
                                      .rule_values = {1, 0, 300}};
  summary.players.push_back({.name = {'H', 'o', 's', 't'}, .character = 1});
  summary.players.push_back({.name = {'D', 'a', 'x'}, .character = 2});
  const auto bytes = jak2::wire::encode_lobby_summary(summary);
  ASSERT_EQ(bytes.size(), 2 + summary.summary.size() + 4 + 1 + 2 * summary.rule_values.size() + 1 +
                              2 * (jak2::core::kPlayerNameSize + 1));
  EXPECT_EQ(jak2::wire::decode_lobby_summary(bytes), summary);
  for (size_t length = 0; length < bytes.size(); ++length)
    EXPECT_FALSE(jak2::wire::decode_lobby_summary(std::span(bytes).first(length)));
  auto malformed = bytes;
  malformed.push_back(0);
  EXPECT_FALSE(jak2::wire::decode_lobby_summary(malformed));
  malformed = bytes;
  malformed[2 + summary.summary.size() + 4] = jak2::core::kGameRuleCapacity + 1;
  EXPECT_FALSE(jak2::wire::decode_lobby_summary(malformed));
  auto overlong = summary;
  overlong.summary = std::string(jak2::core::kGameSummaryBytes, 'a');
  EXPECT_TRUE(jak2::wire::encode_lobby_summary(overlong).empty());
  overlong = summary;
  overlong.rule_values.resize(jak2::core::kGameRuleCapacity + 1);
  EXPECT_TRUE(jak2::wire::encode_lobby_summary(overlong).empty());
}

TEST(Jak2Protocol, HeroModeRoundTripsInWorldAndBootstrapAndRejectsInvalidFlags) {
  using namespace multiplayer;
  for (const bool hero_mode : {false, true}) {
    jak2::core::BootstrapState input;
    input.world.hero_mode = hero_mode;
    const auto world_bytes = platform::wire::encode_packet(jak2::wire::to_packet(input.world));
    ASSERT_TRUE(world_bytes);
    const auto world = platform::wire::decode_packet<jak2::wire::WorldStatePacket>(*world_bytes);
    ASSERT_TRUE(world);
    jak2::core::WorldState restored_world;
    jak2::wire::from_packet(*world, restored_world);
    EXPECT_EQ(restored_world.hero_mode, hero_mode);

    const auto bootstrap_bytes = platform::wire::encode_packet(jak2::wire::to_packet(input));
    ASSERT_TRUE(bootstrap_bytes);
    const auto bootstrap =
        platform::wire::decode_packet<jak2::wire::BootstrapStatePacket>(*bootstrap_bytes);
    ASSERT_TRUE(bootstrap);
    jak2::core::BootstrapState restored_bootstrap;
    jak2::wire::from_packet(*bootstrap, restored_bootstrap);
    EXPECT_EQ(restored_bootstrap.world.hero_mode, hero_mode);
  }
  jak2::wire::WorldStatePacket world;
  world.hero_mode = 2;
  EXPECT_FALSE(platform::wire::encode_packet(world));
  jak2::wire::BootstrapStatePacket bootstrap;
  bootstrap.hero_mode = 2;
  EXPECT_FALSE(platform::wire::encode_packet(bootstrap));
}

TEST(Jak2Protocol, PlayerRulesPacketIsCompactAndRejectsMalformedFlags) {
  using namespace multiplayer;
  for (const uint16_t delay : {uint16_t{0}, uint16_t{65535}}) {
    const jak2::core::PlayerRulesState rules = {.respawn_delay_seconds = delay,
                                                .player_collision = true,
                                                .friendly_fire = false,
                                                .hoverless = true,
                                                .debug_permissions = 0x05,
                                                .modifiers = 0xffffffffu,
                                                .game_mode = 1,
                                                .speedrun = 0xab,
                                                .speedrun_rules = {.secrets = 0xffffffffu,
                                                                   .features = ~0ull,
                                                                   .forbidden_features = 1,
                                                                   .cheats = ~0ull,
                                                                   .name = "Hoverless%"},
                                                .summary = "New Game - Slot 1"};
    const auto bytes = platform::wire::encode_packet(jak2::wire::to_packet(rules));
    ASSERT_TRUE(bytes);
    ASSERT_EQ(bytes->size(), 42u + rules.speedrun_rules.name.size() + rules.summary.size());
    const auto decoded = platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(*bytes);
    ASSERT_TRUE(decoded);
    jak2::core::PlayerRulesState restored;
    jak2::wire::from_packet(*decoded, restored);
    EXPECT_EQ(restored, rules);
    for (size_t length = 0; length < bytes->size(); ++length)
      EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(
          std::span(*bytes).first(length)));
    auto malformed = *bytes;
    malformed.push_back(0);
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(malformed));
    malformed = *bytes;
    malformed[2] = 2;
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(malformed));
    malformed = *bytes;
    malformed[3] = 2;
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(malformed));
    malformed = *bytes;
    malformed[4] = 2;
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(malformed));
    malformed = *bytes;
    malformed[5] = jak2::core::kDebugPermissionMask + 1;
    EXPECT_FALSE(platform::wire::decode_packet<jak2::wire::PlayerRulesPacket>(malformed));
  }
}
