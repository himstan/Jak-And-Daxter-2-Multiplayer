#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "game/multiplayer/jak2/core/multiplayer_types.h"
#include "game/multiplayer/jak2/core/validation.h"
#include "game/multiplayer/platform/wire/packet_codec.h"

namespace multiplayer::jak2::wire {

template <typename Stream>
bool serialize_game_summary(Stream& stream, std::string& summary) {
  uint8_t length = static_cast<uint8_t>(summary.size());
  if (!platform::wire::serialize_u8(stream, length) || length >= core::kGameSummaryBytes)
    return false;
  if constexpr (Stream::IsReading)
    summary.resize(length);
  return platform::wire::serialization::serialize_raw_bytes(stream, summary.data(), length);
}

}  // namespace multiplayer::jak2::wire
