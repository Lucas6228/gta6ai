#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace g6 {

constexpr int NET_HZ = 15;
constexpr int NET_WORLD_HZ = 7;
constexpr float NET_WORLD_RANGE = 320.0f;
constexpr float NET_COP_RANGE = 520.0f;
constexpr int NET_MAX_PLAYERS = 8;

// Version handshake. Bump NET_PROTOCOL_VERSION whenever a packet type or layout
// changes in a way older builds cannot read. Builds from before the handshake
// (v1.1.0 and earlier) send no version message and are refused by the host.
constexpr uint8_t NET_PROTOCOL_VERSION = 3;
constexpr float NET_HANDSHAKE_TIMEOUT = 5.0f;
inline bool netProtocolAccepted(uint8_t peerProtocol) {
  return peerProtocol == NET_PROTOCOL_VERSION;
}

enum class NetRole { Off, Host, Guest };

struct NetEvent {
  enum Kind { Ready, Connected, Disconnected, Received, HostLost, Failed } kind = Received;
  uint32_t peer = 0;  // host: assigned client id; guest: 0 for the host
  std::vector<uint8_t> data;
  std::string message;
};

std::string normalizeRoomCode(const std::string& code);
bool validRoomCode(const std::string& code);

// Little-endian binary writer/reader. The protocol is deliberately tiny and
// dependency free so the simulation stays testable without sockets or raylib.
class ByteWriter {
 public:
  void u8(uint8_t v) { data_.push_back(v); }
  void u16(uint16_t v) {
    data_.push_back((uint8_t)(v & 0xff));
    data_.push_back((uint8_t)((v >> 8) & 0xff));
  }
  void u32(uint32_t v) {
    data_.push_back((uint8_t)(v & 0xff));
    data_.push_back((uint8_t)((v >> 8) & 0xff));
    data_.push_back((uint8_t)((v >> 16) & 0xff));
    data_.push_back((uint8_t)((v >> 24) & 0xff));
  }
  void f32(float v) {
    uint32_t bits = 0;
    static_assert(sizeof(float) == 4, "float must be 32-bit");
    std::memcpy(&bits, &v, 4);
    u32(bits);
  }
  void str(const std::string& s) {
    uint16_t n = (uint16_t)(s.size() > 400 ? 400 : s.size());
    u16(n);
    data_.insert(data_.end(), s.begin(), s.begin() + n);
  }
  void color(float r, float g, float b) {
    auto c = [](float v) -> uint8_t {
      if (v < 0) v = 0;
      if (v > 1) v = 1;
      return (uint8_t)(v * 255.0f + 0.5f);
    };
    u8(c(r));
    u8(c(g));
    u8(c(b));
  }
  const std::vector<uint8_t>& data() const { return data_; }
  size_t size() const { return data_.size(); }
  void clear() { data_.clear(); }

 private:
  std::vector<uint8_t> data_;
};

class ByteReader {
 public:
  ByteReader(const void* data, size_t len)
      : p_((const uint8_t*)data), n_(len), i_(0), ok_(true) {}
  explicit ByteReader(const std::vector<uint8_t>& v) : ByteReader(v.data(), v.size()) {}

  bool ok() const { return ok_; }
  bool done() const { return i_ >= n_; }
  size_t remaining() const { return ok_ ? (n_ - i_) : 0; }

  uint8_t u8() {
    if (!need(1)) return 0;
    return p_[i_++];
  }
  uint16_t u16() {
    if (!need(2)) return 0;
    uint16_t v = (uint16_t)p_[i_] | ((uint16_t)p_[i_ + 1] << 8);
    i_ += 2;
    return v;
  }
  uint32_t u32() {
    if (!need(4)) return 0;
    uint32_t v = (uint32_t)p_[i_] | ((uint32_t)p_[i_ + 1] << 8) |
                 ((uint32_t)p_[i_ + 2] << 16) | ((uint32_t)p_[i_ + 3] << 24);
    i_ += 4;
    return v;
  }
  float f32() {
    uint32_t bits = u32();
    float v = 0.0f;
    std::memcpy(&v, &bits, 4);
    return v;
  }
  std::string str() {
    uint16_t n = u16();
    if (!need(n)) return std::string();
    std::string s((const char*)(p_ + i_), n);
    i_ += n;
    return s;
  }
  void rgb(float& r, float& g, float& b) {
    r = u8() / 255.0f;
    g = u8() / 255.0f;
    b = u8() / 255.0f;
  }

 private:
  bool need(size_t k) {
    if (!ok_) return false;
    if (i_ + k > n_) {
      ok_ = false;
      return false;
    }
    return true;
  }
  const uint8_t* p_;
  size_t n_;
  size_t i_;
  bool ok_;
};

void writeU32At(std::vector<uint8_t>& packet, size_t offset, uint32_t value);

class Net {
 public:
  Net();
  ~Net();

  Net(const Net&) = delete;
  Net& operator=(const Net&) = delete;

  bool host();
  bool join(const std::string& roomCode);
  void stop();

  std::vector<NetEvent> poll();

  NetRole role() const;
  bool online() const;
  bool hosting() const;
  bool guest() const;
  int clientCount() const;
  std::vector<uint32_t> clients() const;
  std::string roomCode() const;

  bool broadcast(const void* data, size_t len);
  bool broadcastExcept(uint32_t peer, const void* data, size_t len);
  bool sendTo(uint32_t peer, const void* data, size_t len);
  bool sendToHost(const void* data, size_t len);

  // Host only. A verified peer receives broadcasts; an unverified one receives
  // only direct messages until it passes the version handshake.
  bool setVerified(uint32_t peer);
  bool isVerified(uint32_t peer) const;
  // Host only. Closes the connection to one peer.
  bool disconnect(uint32_t peer);

  std::string lastError;

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
};

}  // namespace g6
