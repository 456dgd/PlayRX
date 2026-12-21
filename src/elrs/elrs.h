// One USB-UART connected to the FC side of an ExpressLRS receiver.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arx::elrs {

struct Snapshot {
  bool connected = false;  // serial port open, independently of the radio link
  bool reconnecting = false;  // waiting for the same port after a read error
  bool live = false;       // fresh CRC-checked RC channels
  bool demo = false;
  std::string port, error;
  int baud = 0, age_ms = -1;
  int lq = -1, rssi = 0, snr = 0;  // -1 = no recent link statistics. RSSI in dBm, SNR in dB.
  uint64_t bytes = 0, frames = 0, crc_errors = 0;
  std::array<int, 16> channels{};  // CRSF ticks (172 / 992 / 1811), cleared when !live
};

std::vector<std::string> ports();  // physical port names only, never opens a device

class Receiver {
 public:
  Receiver();
  ~Receiver();
  using Log = std::function<void(const std::string &, bool warning)>;
  // Pass an enumerated port or "demo" for synthetic data. Log can be called from
  // the reader thread until disconnect() returns. Do not issue commands from it.
  // connect() and bind() return an empty string on success, otherwise an error.
  std::string connect(const std::string &port, int baud, Log log = {});
  void disconnect();
  std::string bind();  // a successful write does not confirm that pairing completed
  Snapshot snapshot() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> _impl;
};

}  // namespace arx::elrs
