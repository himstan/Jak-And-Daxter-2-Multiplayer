#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "game/multiplayer/platform/discovery/discovery_protocol.h"

namespace multiplayer::platform {

enum class DiscoveryStatus : uint8_t {
  IDLE,
  SEARCHING,
  FOUND,
  TIMED_OUT,
  FAILED,
};

struct DiscoveryConfig {
  uint16_t discovery_port = 0;
  uint16_t expected_game_port = 0;
  std::string game_id;
  std::string directed_address;
  bool include_full_sessions = false;
};

struct DiscoveryResult {
  std::string invite;
  DiscoveryAdvertisement advertisement;
  std::vector<uint8_t> summary;
};

bool discovery_advertisement_matches(const DiscoveryConfig& config,
                                     const DiscoveryAdvertisement& advertisement,
                                     std::string_view source_address);
bool is_lan_address(const std::string& address);

class DiscoveryScanner {
 public:
  ~DiscoveryScanner();

  bool start(DiscoveryConfig config);
  void stop();
  DiscoveryStatus status() const { return status_; }
  std::vector<DiscoveryResult> results();

 private:
  void scan(DiscoveryConfig config);
  bool add_result(DiscoveryResult result);
  void attach_summary(DiscoverySummary summary);

  std::atomic<bool> stopping_{false};
  std::atomic<DiscoveryStatus> status_{DiscoveryStatus::IDLE};
  std::mutex result_mutex_;
  std::vector<DiscoveryResult> results_;
  std::map<std::string, std::vector<uint8_t>> summaries_;
  std::thread thread_;
};

class DiscoveryResponder {
 public:
  ~DiscoveryResponder();

  bool start(uint16_t discovery_port, DiscoveryAdvertisement advertisement);
  void update(DiscoveryAdvertisement advertisement);
  void update_summary(std::vector<uint8_t> summary);
  void set_listed(bool listed) { listed_ = listed; }
  void stop();
  bool active() const { return active_; }

 private:
  void respond(uint16_t discovery_port);

  std::atomic<bool> active_{false};
  std::atomic<bool> listed_{true};
  std::mutex advertisement_mutex_;
  DiscoveryAdvertisement advertisement_;
  std::vector<uint8_t> summary_;
  std::thread thread_;
  uint16_t discovery_port_ = 0;
};

}  // namespace multiplayer::platform
