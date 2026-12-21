#pragma once
#include "elrs.h"
#include "feed_server.h"

namespace arx {

// Slot numbers match the video and OBS endpoints. A receiver may also run
// without video for bench diagnostics or a transparent browser source.
class ElrsService {
 public:
  using Overlay = std::function<void(int, const elrs::Snapshot &, int, bool)>;
  void start(FeedServer &feeds, Overlay draw = {});
  void demo(int slot);
  void stop();
  bool api(const std::string &method, const std::string &path, const std::string &body,
           std::string &status, std::string &out);

 private:
  struct Slot {
    elrs::Receiver rx;
    std::atomic<int> mode{2};
    std::atomic<bool> show{true}, dirty{false};
  } slots_[kMaxSlots + 1];
  std::string json(int slot, const elrs::Snapshot &s) const;
  std::mutex commands_, wake_;
  std::condition_variable cv_;
  std::thread publisher_;
  bool stopping_ = false, changed_ = false;
};

}  // namespace arx
