#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

#include "game/multiplayer/platform/wire/serialize_codec.h"

namespace multiplayer::platform::wire {

inline constexpr float kPositionMin = -16777216.0f;
inline constexpr float kPositionMax = 16777216.0f;
inline constexpr float kPositionResolution = 64.0f;
inline constexpr float kVehiclePositionResolution = 64.0f;
inline constexpr float kLinearVelocityMin = -524288.0f;
inline constexpr float kLinearVelocityMax = 524288.0f;
inline constexpr float kLinearVelocityResolution = 16.0f;
inline constexpr float kAngularVelocityMin = -131072.0f;
inline constexpr float kAngularVelocityMax = 131072.0f;
inline constexpr float kAngularVelocityResolution = 8.0f;
inline constexpr float kAngleMin = -32768.0f;
inline constexpr float kAngleMax = 32768.0f;
inline constexpr float kAngleResolution = 2.0f;
inline constexpr float kQuaternionMin = -1.0f;
inline constexpr float kQuaternionMax = 1.0f;
inline constexpr float kQuaternionResolution = 1.0f / 1024.0f;
inline constexpr float kUnitMin = 0.0f;
inline constexpr float kUnitMax = 1.0f;
inline constexpr float kUnitResolution = 1.0f / 255.0f;
inline constexpr float kTrajectoryDurationMin = 0.0f;
inline constexpr float kTrajectoryDurationMax = 65535.0f;
inline constexpr float kTrajectoryDurationResolution = 1.0f / 256.0f;

inline bool finite_and_in_range(const float value, const float minimum, const float maximum) {
  return std::isfinite(value) && value >= minimum && value <= maximum;
}

template <size_t Size>
bool finite_and_in_range(const std::array<float, Size>& values,
                         const float minimum,
                         const float maximum) {
  for (const float value : values) {
    if (!finite_and_in_range(value, minimum, maximum)) {
      return false;
    }
  }
  return true;
}

inline float canonical_angle(const float value) {
  if (!std::isfinite(value)) {
    return value;
  }
  constexpr float full_turn = 65536.0f;
  constexpr float half_turn = 32768.0f;
  float wrapped = std::fmod(value + half_turn, full_turn);
  if (wrapped < 0.0f) {
    wrapped += full_turn;
  }
  return wrapped - half_turn;
}

template <typename Stream>
bool serialize_position(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kPositionMin, kPositionMax, kPositionResolution);
  return true;
}

template <typename Stream>
bool serialize_linear_velocity(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kLinearVelocityMin, kLinearVelocityMax,
                             kLinearVelocityResolution);
  return true;
}

template <typename Stream>
bool serialize_angular_velocity(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kAngularVelocityMin, kAngularVelocityMax,
                             kAngularVelocityResolution);
  return true;
}

template <typename Stream>
bool serialize_angle(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kAngleMin, kAngleMax, kAngleResolution);
  return true;
}

template <typename Stream>
bool serialize_quaternion_component(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kQuaternionMin, kQuaternionMax, kQuaternionResolution);
  return true;
}

template <typename Stream>
bool serialize_unit(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kUnitMin, kUnitMax, kUnitResolution);
  return true;
}

template <typename Stream>
bool serialize_trajectory_duration(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kTrajectoryDurationMin, kTrajectoryDurationMax,
                             kTrajectoryDurationResolution);
  return true;
}

template <typename Stream, size_t Size>
bool serialize_position_array(Stream& stream, std::array<float, Size>& values) {
  for (float& value : values) {
    if (!serialize_position(stream, value)) {
      return false;
    }
  }
  return true;
}

template <typename Stream, size_t Size>
bool serialize_quaternion_array(Stream& stream, std::array<float, Size>& values) {
  for (float& value : values) {
    if (!serialize_quaternion_component(stream, value)) {
      return false;
    }
  }
  return true;
}

template <typename Stream, size_t Size>
bool serialize_linear_velocity_array(Stream& stream, std::array<float, Size>& values) {
  for (float& value : values) {
    if (!serialize_linear_velocity(stream, value)) {
      return false;
    }
  }
  return true;
}

template <typename Stream, size_t Size>
bool serialize_angular_velocity_array(Stream& stream, std::array<float, Size>& values) {
  for (float& value : values) {
    if (!serialize_angular_velocity(stream, value)) {
      return false;
    }
  }
  return true;
}

template <typename Stream>
bool serialize_vehicle_position(Stream& stream, float& value) {
  serialize_compressed_float(stream, value, kPositionMin, kPositionMax, kVehiclePositionResolution);
  return true;
}

template <typename Stream, size_t Size>
bool serialize_vehicle_position_array(Stream& stream, std::array<float, Size>& values) {
  for (float& value : values) {
    if (!serialize_vehicle_position(stream, value)) {
      return false;
    }
  }
  return true;
}

inline constexpr int32_t kPositionSteps =
    static_cast<int32_t>((kPositionMax - kPositionMin) / kPositionResolution);
inline constexpr int kPositionStepBits = std::bit_width(static_cast<uint32_t>(kPositionSteps));
inline constexpr int kPositionOffsetWidthBits = 5;

inline int32_t position_step(const float value) {
  return static_cast<int32_t>(std::lround(std::clamp((value - kPositionMin) / kPositionResolution,
                                                     0.0f, static_cast<float>(kPositionSteps))));
}

inline float position_from_step(const int32_t step) {
  return static_cast<float>(step) * kPositionResolution + kPositionMin;
}

struct PositionAnchor {
  std::array<int32_t, 3> step = {};
  std::array<uint32_t, 3> width = {};
};

template <typename Items, typename Position>
PositionAnchor make_position_anchor(const Items& items, Position position_of) {
  PositionAnchor anchor;
  for (size_t axis = 0; axis < anchor.step.size(); ++axis) {
    int32_t low = kPositionSteps;
    int32_t high = 0;
    for (const auto& item : items) {
      const std::array<float, 3>* position = position_of(item);
      if (!position)
        continue;
      low = std::min(low, position_step((*position)[axis]));
      high = std::max(high, position_step((*position)[axis]));
    }
    if (low > high)
      continue;
    anchor.step[axis] = low + (high - low) / 2;
    anchor.width[axis] =
        high == low ? 0 : std::bit_width(static_cast<uint32_t>(high - anchor.step[axis])) + 1;
  }
  return anchor;
}

template <typename Stream>
bool serialize_position_anchor(Stream& stream, PositionAnchor& anchor) {
  for (size_t axis = 0; axis < anchor.step.size(); ++axis) {
    if (!serialize_uint_bits(stream, anchor.width[axis], kPositionOffsetWidthBits) ||
        !serialize_uint_bits(stream, anchor.step[axis], kPositionStepBits) ||
        anchor.width[axis] > static_cast<uint32_t>(kPositionStepBits) ||
        anchor.step[axis] > kPositionSteps)
      return false;
  }
  return true;
}

template <typename Stream>
bool serialize_anchored_position(Stream& stream,
                                 std::array<float, 3>& position,
                                 const PositionAnchor& anchor) {
  for (size_t axis = 0; axis < position.size(); ++axis) {
    const uint32_t width = anchor.width[axis];
    const int32_t bias = width == 0 ? 0 : 1 << (width - 1);
    int64_t offset = position_step(position[axis]) - anchor.step[axis] + bias;
    if constexpr (!Stream::IsReading) {
      if (offset < 0 || offset >= (int64_t{1} << width))
        return false;
    }
    uint32_t wire_offset = static_cast<uint32_t>(offset);
    if (width != 0 && !serialize_uint_bits(stream, wire_offset, static_cast<int>(width)))
      return false;
    if constexpr (Stream::IsReading) {
      const int64_t step = int64_t{anchor.step[axis]} + (width == 0 ? 0 : wire_offset) - bias;
      if (step < 0 || step > kPositionSteps)
        return false;
      position[axis] = position_from_step(static_cast<int32_t>(step));
    }
  }
  return true;
}

inline constexpr int kVehicleQuaternionComponentBits = 16;
inline constexpr float kVehicleQuaternionComponentLimit = 0.70710678f;

template <typename Stream>
bool serialize_vehicle_quaternion_array(Stream& stream, std::array<float, 4>& values) {
  constexpr uint32_t steps = (1u << kVehicleQuaternionComponentBits) - 2;
  constexpr float limit = kVehicleQuaternionComponentLimit;
  uint32_t largest = 3;
  std::array<uint32_t, 3> quantized = {};
  if constexpr (!Stream::IsReading) {
    float length = 0.0f;
    for (uint32_t axis = 0; axis < 4; ++axis) {
      length += values[axis] * values[axis];
      if (std::fabs(values[axis]) > std::fabs(values[largest]))
        largest = axis;
    }
    const std::array<float, 4> identity = {0.0f, 0.0f, 0.0f, 1.0f};
    const auto& source = length > 0.0f ? values : identity;
    const float scale =
        (source[largest] < 0.0f ? -1.0f : 1.0f) / (length > 0.0f ? std::sqrt(length) : 1.0f);
    for (uint32_t axis = 0, slot = 0; axis < 4; ++axis) {
      if (axis == largest)
        continue;
      const float unit = (std::clamp(source[axis] * scale, -limit, limit) + limit) / (2.0f * limit);
      quantized[slot++] = static_cast<uint32_t>(std::lround(unit * steps));
    }
  }
  if (!serialize_uint_bits(stream, largest, 2))
    return false;
  for (auto& component : quantized) {
    if (!serialize_uint_bits(stream, component, kVehicleQuaternionComponentBits))
      return false;
  }
  if constexpr (Stream::IsReading) {
    float remainder = 1.0f;
    for (uint32_t axis = 0, slot = 0; axis < 4; ++axis) {
      if (axis == largest)
        continue;
      values[axis] = static_cast<float>(quantized[slot++]) / steps * 2.0f * limit - limit;
      remainder -= values[axis] * values[axis];
    }
    values[largest] = std::sqrt(std::max(remainder, 0.0f));
  }
  return true;
}

template <size_t Size>
bool valid_position_array(const std::array<float, Size>& values) {
  return finite_and_in_range(values, kPositionMin, kPositionMax);
}

template <size_t Size>
bool valid_quaternion_array(const std::array<float, Size>& values) {
  return finite_and_in_range(values, kQuaternionMin, kQuaternionMax);
}

template <size_t Size>
bool valid_linear_velocity_array(const std::array<float, Size>& values) {
  return finite_and_in_range(values, kLinearVelocityMin, kLinearVelocityMax);
}

template <size_t Size>
bool valid_angular_velocity_array(const std::array<float, Size>& values) {
  return finite_and_in_range(values, kAngularVelocityMin, kAngularVelocityMax);
}

inline bool valid_angle(const float value) {
  return finite_and_in_range(value, kAngleMin, kAngleMax);
}

inline bool valid_unit(const float value) {
  return finite_and_in_range(value, kUnitMin, kUnitMax);
}

inline bool valid_trajectory_duration(const float value) {
  return finite_and_in_range(value, kTrajectoryDurationMin, kTrajectoryDurationMax);
}

}  // namespace multiplayer::platform::wire
