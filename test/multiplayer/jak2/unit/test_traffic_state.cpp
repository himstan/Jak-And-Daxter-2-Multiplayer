#include "game/multiplayer/jak2/core/replication_state.h"
#include "gtest/gtest.h"

namespace {
using namespace multiplayer::jak2::core;

TrafficAuthority authority_for(const PlayerSlot source, const uint32_t revision = 1) {
  TrafficAuthority authority = {.revision = revision};
  authority.assignments.fill(kInvalidPlayerSlot);
  authority.assignments[source] = source;
  return authority;
}

ApplyContext from(const PlayerSlot source, const Sequence sequence, const uint32_t now_ms = 0) {
  return {.sequence = sequence,
          .source = {.authenticated_player_slot = source},
          .received_at_ms = now_ms};
}

VehicleState vehicle(const EntityId net_id,
                     const float x = 0.0f,
                     const PlayerSlot handover_target = kInvalidPlayerSlot) {
  VehicleState result = {
      .net_id = net_id, .position = {x, 2.0f, 3.0f}, .handover_target = handover_target};
  result.quaternion[3] = 1.0f;
  return result;
}

TrafficSnapshot vehicles_from(const PlayerSlot source, std::vector<VehicleState> vehicles) {
  return {.kind = TrafficSnapshot::Kind::VEHICLES,
          .source_player_slot = source,
          .vehicles = std::move(vehicles)};
}

bool apply_traffic(ReplicationState& state, const TrafficSnapshot& snapshot, ApplyContext context) {
  static Sequence spawn_sequence = 0;
  auto spawn_context = context;
  spawn_context.sequence = ++spawn_sequence;
  auto spawns = traffic_spawns(snapshot, snapshot);
  spawns.source_player_slot = snapshot.source_player_slot;
  state.traffic().apply(spawns, spawn_context);
  return state.traffic().apply(snapshot, context);
}

void select(ReplicationState& state,
            const PlayerSlot selected,
            const TrafficSnapshot& local_vehicles = {.kind = TrafficSnapshot::Kind::VEHICLES}) {
  state.traffic().update_local(selected, {.kind = TrafficSnapshot::Kind::PEDESTRIANS},
                               local_vehicles);
}
}  // namespace

TEST(Jak2Replication, TrafficGenerationAtomicallyReplacesPreviousGeneration) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  auto snapshot = vehicles_from(1, {vehicle(0x21000001u, 10), vehicle(0x21000002u, 20)});
  ASSERT_TRUE(apply_traffic(state, snapshot, from(1, 1, 1000)));
  snapshot.vehicles = {vehicle(0x21000001u, 11)};
  ASSERT_TRUE(apply_traffic(state, snapshot, from(1, 2, 1033)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_FLOAT_EQ(state.traffic().view().vehicles[0].position[0], 11.0f);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 1u);
}

TEST(Jak2Replication, TrafficIgnoresLocalLoopbackSource) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(0), {.source = {.from_host = true}}));
  select(state, 0);
  auto context = from(0, 1);
  context.local_player_slot = 0;
  EXPECT_FALSE(apply_traffic(state, vehicles_from(0, {vehicle(0x20000001u)}), context));
  EXPECT_TRUE(state.traffic().view().vehicles.empty());
}

TEST(Jak2Replication, TrafficRejectsInvalidBatchBeforeMutation) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  auto snapshot = vehicles_from(1, {vehicle(0x21000001u)});
  ASSERT_TRUE(apply_traffic(state, snapshot, from(1, 1)));
  snapshot.vehicles.push_back(vehicle(0));
  EXPECT_FALSE(apply_traffic(state, snapshot, from(1, 2)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x21000001u);
}

TEST(Jak2Replication, TrafficUsesPerKindSequencesAndExpiresByArrival) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  const auto vehicles = vehicles_from(1, {vehicle(0x21000001u)});
  TrafficSnapshot pedestrians = {.kind = TrafficSnapshot::Kind::PEDESTRIANS,
                                 .source_player_slot = 1,
                                 .pedestrians = {{.net_id = 0x11000001u}}};
  ASSERT_TRUE(apply_traffic(state, vehicles, from(1, 4, 1000)));
  ASSERT_TRUE(apply_traffic(state, pedestrians, from(1, 1, 1500)));
  EXPECT_FALSE(apply_traffic(state, vehicles, from(1, 4, 2000)));
  state.expire(3001);
  EXPECT_TRUE(state.traffic().view().vehicles.empty());
  EXPECT_EQ(state.traffic().view().pedestrians.size(), 1u);
  state.expire(3501);
  EXPECT_TRUE(state.traffic().view().pedestrians.empty());
}

TEST(Jak2Replication, TrafficSnapshotsSurviveAuthorityRevisions) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  ASSERT_TRUE(apply_traffic(state, vehicles_from(1, {vehicle(0x21000001u)}), from(1, 1)));
  EXPECT_TRUE(state.traffic().apply(authority_for(1, 2), {.source = {.from_host = true}}));
  EXPECT_EQ(state.traffic().view().vehicles.size(), 1u);
}

TEST(Jak2Replication, TrafficNonRootSourcesOnlyContributeOffers) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(0), {.source = {.from_host = true}}));
  select(state, 0);
  ASSERT_TRUE(apply_traffic(state,
                            vehicles_from(2, {vehicle(0x22000001u), vehicle(0x22000002u, 0, 0),
                                              vehicle(0x22000003u, 0, 2)}),
                            from(2, 1)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x22000002u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 2u);
  EXPECT_EQ(state.traffic().view().vehicles[0].handover_target, 0u);
  EXPECT_EQ(state.traffic().offer_mask(2), 1u);
}

TEST(Jak2Replication, TrafficViewPrefersAcceptedOwnerOverPendingOffer) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  select(state, 0);
  ASSERT_TRUE(apply_traffic(state, vehicles_from(1, {vehicle(0x21000001u, 5, 0)}), from(1, 1)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 1u);
  ASSERT_TRUE(apply_traffic(state, vehicles_from(0, {vehicle(0x21000001u, 6)}), from(0, 1)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 0u);
  EXPECT_FLOAT_EQ(state.traffic().view().vehicles[0].position[0], 6.0f);
}

TEST(Jak2Replication, TrafficViewShowsAcceptanceOfLocalOffers) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  ASSERT_TRUE(apply_traffic(state, vehicles_from(1, {vehicle(0x20000001u)}), from(1, 1)));
  select(state, 0, vehicles_from(0, {vehicle(0x20000001u, 0, 1)}));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 1u);
}

TEST(Jak2Replication, TrafficViewShowsOtherRootsOwnedEntities) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  authority.assignments[2] = 0;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  select(state, 0);
  ASSERT_TRUE(apply_traffic(state, vehicles_from(1, {vehicle(0x21000001u)}), from(1, 1)));
  ASSERT_TRUE(apply_traffic(state, vehicles_from(0, {vehicle(0x20000001u)}), from(0, 1)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 2u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 0u);
  EXPECT_EQ(state.traffic().view().vehicles[1].owner_player_slot, 1u);
  authority.revision = 2;
  authority.assignments[1] = 0;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  EXPECT_EQ(state.traffic().view().vehicles.size(), 2u);
  state.expire(501);
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x20000001u);
}

TEST(Jak2Replication, TrafficDemotedRootKeepsItsEntitiesUntilItsNextSnapshot) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  select(state, 0);
  ASSERT_TRUE(apply_traffic(state, vehicles_from(1, {vehicle(0x21000001u), vehicle(0x21000002u)}),
                            from(1, 1)));
  authority.revision = 2;
  authority.assignments[1] = 0;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 2u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 1u);
  ASSERT_TRUE(apply_traffic(
      state, vehicles_from(1, {vehicle(0x21000001u, 0, 0), vehicle(0x21000002u)}), from(1, 2)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x21000001u);
  EXPECT_EQ(state.traffic().view().vehicles[0].handover_target, 0u);
}

TEST(Jak2Replication, TrafficOffersExpireBeforeOwnedEntities) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  select(state, 0);
  ASSERT_TRUE(apply_traffic(state,
                            vehicles_from(1, {vehicle(0x21000001u, 0, 0), vehicle(0x21000002u)}),
                            from(1, 1, 1000)));
  state.expire(1501);
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x21000002u);
  EXPECT_EQ(state.traffic().offer_mask(1), 0u);
  select(state, 1);
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].net_id, 0x21000002u);
}

TEST(Jak2Replication, TrafficLevelChangeDropsOtherKindFromPreviousLevel) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  TrafficSnapshot pedestrians = {.kind = TrafficSnapshot::Kind::PEDESTRIANS,
                                 .source_player_slot = 1,
                                 .level_id = 10,
                                 .pedestrians = {{.net_id = 0x11000001u}}};
  ASSERT_TRUE(apply_traffic(state, pedestrians, from(1, 1)));
  auto vehicles = vehicles_from(1, {vehicle(0x21000001u)});
  vehicles.level_id = 20;
  ASSERT_TRUE(apply_traffic(state, vehicles, from(1, 1)));
  EXPECT_TRUE(state.traffic().view().pedestrians.empty());
  EXPECT_EQ(state.traffic().view().vehicles.size(), 1u);
}

TEST(Jak2Replication, TrafficViewWaitsForSpawnAndKeepsItAcrossOwners) {
  ReplicationState state;
  auto authority = authority_for(0);
  authority.assignments[1] = 1;
  ASSERT_TRUE(state.traffic().apply(authority, {.source = {.from_host = true}}));
  select(state, 1);
  ASSERT_TRUE(state.traffic().apply(vehicles_from(1, {vehicle(0x21000001u)}), from(1, 1, 1000)));
  EXPECT_TRUE(state.traffic().view().vehicles.empty());
  TrafficSpawnBatch spawns = {
      .source_player_slot = 1,
      .vehicles = {{.net_id = 0x21000001u, .vehicle_type = 14, .color_index = 3, .level_id = 7}}};
  auto local = from(1, 1, 1000);
  local.local_player_slot = 1;
  EXPECT_FALSE(state.traffic().apply(spawns, local));
  ASSERT_TRUE(state.traffic().apply(spawns, from(1, 1, 1000)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].vehicle_type, 14u);
  EXPECT_EQ(state.traffic().view().vehicles[0].color_index, 3u);
  EXPECT_EQ(state.traffic().view().vehicles[0].level_id, 7u);
  state.traffic().clear_source(1);
  ASSERT_TRUE(state.traffic().apply(vehicles_from(0, {vehicle(0x21000001u)}), from(0, 1, 1500)));
  ASSERT_EQ(state.traffic().view().vehicles.size(), 1u);
  EXPECT_EQ(state.traffic().view().vehicles[0].owner_player_slot, 0u);
  EXPECT_EQ(state.traffic().view().vehicles[0].vehicle_type, 14u);
  ASSERT_TRUE(state.traffic().apply(vehicles_from(0, {vehicle(0x21000001u)}), from(0, 2, 11000)));
  state.expire(11001);
  EXPECT_TRUE(state.traffic().view().vehicles.empty());
}

TEST(Jak2Replication, TrafficPredictedRecordsExtrapolateTheLastSample) {
  ReplicationState state;
  ASSERT_TRUE(state.traffic().apply(authority_for(1), {.source = {.from_host = true}}));
  select(state, 1);
  auto moving = vehicle(0x21000001u, 10.0f);
  moving.linear_velocity = {300.0f, 0.0f, 0.0f};
  auto snapshot = vehicles_from(1, {moving});
  snapshot.sample_time_ms = 1000;
  ASSERT_TRUE(apply_traffic(state, snapshot, from(1, 1, 1000)));
  moving.predicted = true;
  moving.position[0] = 999.0f;
  auto unknown = vehicle(0x21000002u);
  unknown.predicted = true;
  snapshot.vehicles = {moving, unknown};
  snapshot.sample_time_ms = 1100;
  ASSERT_TRUE(state.traffic().apply(snapshot, from(1, 2, 1100)));
  const auto& vehicles = state.traffic().view().vehicles;
  ASSERT_EQ(vehicles.size(), 1u);
  EXPECT_FLOAT_EQ(vehicles[0].position[0], 40.0f);
  EXPECT_FALSE(vehicles[0].predicted);
  EXPECT_EQ(vehicles[0].sample_time_ms, 1100u);
  EXPECT_EQ(vehicles[0].last_sequence, 2u);
}

TEST(Jak2Replication, TrafficMotionSenderOmitsSamplesReceiversCanPredict) {
  TrafficMotionSender sender;
  const std::vector<PlayerSlot> targets = {2};
  const std::vector<std::array<float, 3>> near = {{0.0f, 0.0f, 0.0f}};
  const std::vector<std::array<float, 3>> far = {{400.0f * kGoalUnitsPerMeter, 0.0f, 0.0f}};
  const float speed = kGoalUnitsPerMeter;
  const float off_course = 0.07f * kGoalUnitsPerMeter;
  auto moving = vehicle(0x21000001u);
  moving.linear_velocity = {speed, 0.0f, 0.0f};
  auto snapshot = vehicles_from(0, {moving});
  const auto predicted = [&](const uint32_t time_ms, const float offset,
                             const std::vector<std::array<float, 3>>& viewers,
                             const std::vector<PlayerSlot>& subscribers) {
    snapshot.sample_time_ms = time_ms;
    snapshot.vehicles[0].position[0] =
        speed * static_cast<float>(time_ms - 1000) / 1000.0f + offset;
    sender.mark_predicted(snapshot, viewers, subscribers);
    return snapshot.vehicles[0].predicted;
  };
  EXPECT_FALSE(predicted(1000, 0.0f, near, targets));
  EXPECT_TRUE(predicted(1066, 0.0f, near, targets));
  EXPECT_FALSE(predicted(1132, off_course, near, targets));
  EXPECT_TRUE(predicted(1198, off_course, near, targets));
  EXPECT_TRUE(predicted(1264, 2.0f * off_course, far, targets));
  EXPECT_FALSE(predicted(1330, 2.0f * off_course, near, targets));
  EXPECT_FALSE(predicted(1396, 2.0f * off_course, near, {2, 3}));
  EXPECT_TRUE(predicted(1462, 2.0f * off_course, near, {2, 3}));
  snapshot.vehicles[0].state_id = 4;
  EXPECT_FALSE(predicted(1528, 2.0f * off_course, near, {2, 3}));
  EXPECT_FALSE(predicted(2528, 2.0f * off_course, near, {2, 3}));
}
