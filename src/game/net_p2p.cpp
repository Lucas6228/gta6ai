#include "game/net.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <unordered_map>
#include <utility>

#if GTA6_ENABLE_NETWORK
#include <nlohmann/json.hpp>
#include <rtc/rtc.hpp>
#endif

namespace g6 {

namespace {

constexpr char ROOM_ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr const char* PEER_PREFIX = "gta6-fanmade-";
constexpr const char* PEER_HOST = "0.peerjs.com";
constexpr const char* PEER_VERSION = "1.5.4";

std::string randomText(size_t length) {
  static thread_local std::mt19937 rng(std::random_device{}());
  std::uniform_int_distribution<size_t> pick(0, sizeof(ROOM_ALPHABET) - 2);
  std::string out(length, 'A');
  for (char& c : out) c = ROOM_ALPHABET[pick(rng)];
  return out;
}

}  // namespace

std::string normalizeRoomCode(const std::string& code) {
  std::string out;
  out.reserve(code.size());
  for (unsigned char c : code) {
    if (std::isalnum(c)) out.push_back((char)std::toupper(c));
  }
  return out;
}

bool validRoomCode(const std::string& code) {
  std::string normalized = normalizeRoomCode(code);
  if (normalized.size() != 5) return false;
  for (char c : normalized) {
    if (std::strchr(ROOM_ALPHABET, c) == nullptr) return false;
  }
  return true;
}

void writeU32At(std::vector<uint8_t>& packet, size_t offset, uint32_t value) {
  if (offset + 4 > packet.size()) return;
  packet[offset + 0] = (uint8_t)(value & 0xff);
  packet[offset + 1] = (uint8_t)((value >> 8) & 0xff);
  packet[offset + 2] = (uint8_t)((value >> 16) & 0xff);
  packet[offset + 3] = (uint8_t)((value >> 24) & 0xff);
}

#if GTA6_ENABLE_NETWORK

struct Net::Impl : std::enable_shared_from_this<Net::Impl> {
  using Json = nlohmann::json;
  using Clock = std::chrono::steady_clock;

  struct Link {
    uint32_t id = 0;
    std::string peerId;
    std::string connectionId;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> channel;
    bool connected = false;
    bool verified = false;  // host: passed the version handshake
  };

  mutable std::recursive_mutex mutex;
  NetRole role = NetRole::Off;
  bool stopping = false;
  bool registered = false;
  std::string code;
  std::string selfId;
  std::string error;
  uint32_t nextId = 1;
  std::shared_ptr<rtc::WebSocket> signaling;
  std::unordered_map<std::string, std::shared_ptr<Link>> links;
  std::vector<NetEvent> events;
  Clock::time_point heartbeatAt{};

  void push(NetEvent::Kind kind, uint32_t peer = 0,
            const std::vector<uint8_t>& data = {}, const std::string& message = {}) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    NetEvent e;
    e.kind = kind;
    e.peer = peer;
    e.data = data;
    e.message = message;
    events.push_back(std::move(e));
  }

  void fail(const std::string& message) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (stopping || role == NetRole::Off) return;
    error = message;
    NetEvent e;
    e.kind = NetEvent::Failed;
    e.message = message;
    events.push_back(std::move(e));
  }

  void sendSignal(const Json& message) {
    std::shared_ptr<rtc::WebSocket> socket;
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      if (stopping || !registered) return;
      socket = signaling;
    }
    try {
      if (socket) socket->send(message.dump());
    } catch (const std::exception& e) {
      fail(std::string("Signaling send failed: ") + e.what());
    }
  }

  void signalLinkDescription(const std::string& peerId, const std::string& connectionId,
                             rtc::Description description) {
    std::string kind = description.typeString();
    Json payload = {
        {"sdp", {{"type", kind}, {"sdp", std::string(description)}}},
        {"type", "data"},
        {"connectionId", connectionId},
    };
    if (kind == "offer") {
      payload["label"] = "gta6-game";
      payload["reliable"] = true;
      payload["serialization"] = "binary";
    }
    sendSignal({{"type", kind == "offer" ? "OFFER" : "ANSWER"},
                {"payload", std::move(payload)}, {"dst", peerId}});
  }

  void signalCandidate(const std::string& peerId, const std::string& connectionId,
                       rtc::Candidate candidate) {
    Json payload = {
        {"candidate", {{"candidate", std::string(candidate)}, {"sdpMid", candidate.mid()},
                       {"sdpMLineIndex", 0}}},
        {"type", "data"},
        {"connectionId", connectionId},
    };
    sendSignal({{"type", "CANDIDATE"}, {"payload", std::move(payload)}, {"dst", peerId}});
  }

  std::shared_ptr<Link> createLink(const std::string& peerId,
                                   const std::string& connectionId, bool initiator) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    auto found = links.find(peerId);
    if (found != links.end()) return found->second;
    if (role == NetRole::Host && links.size() >= (size_t)(NET_MAX_PLAYERS - 1)) return nullptr;

    auto link = std::make_shared<Link>();
    link->peerId = peerId;
    link->connectionId = connectionId;
    if (role == NetRole::Host) link->id = nextId++;
    links.emplace(peerId, link);

    rtc::Configuration config;
    config.iceServers.emplace_back("stun:stun.l.google.com:19302");
    const char* turnUrl = std::getenv("GTA6_TURN_URL");
    const char* turnUser = std::getenv("GTA6_TURN_USERNAME");
    const char* turnPass = std::getenv("GTA6_TURN_PASSWORD");
    if (turnUrl && *turnUrl && turnUser && turnPass) {
      std::string uri = turnUrl;
      if (uri.rfind("turn:", 0) != 0 && uri.rfind("turns:", 0) != 0) uri = "turn:" + uri;
      size_t scheme = uri.find(':');
      uri.insert(scheme + 1, std::string(turnUser) + ":" + turnPass + "@");
      config.iceServers.emplace_back(uri);
    }

    link->pc = std::make_shared<rtc::PeerConnection>(config);
    std::weak_ptr<Impl> weak = weak_from_this();
    link->pc->onLocalDescription([weak, peerId, connectionId](rtc::Description description) {
      if (auto self = weak.lock()) self->signalLinkDescription(peerId, connectionId, description);
    });
    link->pc->onLocalCandidate([weak, peerId, connectionId](rtc::Candidate candidate) {
      if (auto self = weak.lock()) self->signalCandidate(peerId, connectionId, candidate);
    });
    link->pc->onStateChange([weak, peerId](rtc::PeerConnection::State state) {
      if (state == rtc::PeerConnection::State::Failed ||
          state == rtc::PeerConnection::State::Closed) {
        if (auto self = weak.lock()) self->dropLink(peerId, "Peer connection failed");
      }
    });
    link->pc->onDataChannel([weak, peerId](std::shared_ptr<rtc::DataChannel> channel) {
      if (auto self = weak.lock()) self->attachChannel(peerId, std::move(channel));
    });

    if (initiator) {
      auto channel = link->pc->createDataChannel("gta6-game");
      attachChannel(peerId, std::move(channel));
    }
    return link;
  }

  void attachChannel(const std::string& peerId, std::shared_ptr<rtc::DataChannel> channel) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    auto found = links.find(peerId);
    if (stopping || found == links.end() || !channel) return;
    found->second->channel = channel;
    std::weak_ptr<Impl> weak = weak_from_this();
    channel->onOpen([weak, peerId]() {
      if (auto self = weak.lock()) self->channelOpened(peerId);
    });
    channel->onClosed([weak, peerId]() {
      if (auto self = weak.lock()) self->dropLink(peerId, "Peer closed the data channel");
    });
    channel->onError([weak, peerId](std::string message) {
      if (auto self = weak.lock()) self->dropLink(peerId, "Data channel failed: " + message);
    });
    channel->onMessage([weak, peerId](auto message) {
      if (auto self = weak.lock()) {
        std::vector<uint8_t> bytes;
        if (std::holds_alternative<rtc::binary>(message)) {
          const auto& binary = std::get<rtc::binary>(message);
          const auto* first = reinterpret_cast<const uint8_t*>(binary.data());
          bytes.assign(first, first + binary.size());
        } else {
          const auto& text = std::get<std::string>(message);
          bytes.assign(text.begin(), text.end());
        }
        uint32_t id = 0;
        {
          std::lock_guard<std::recursive_mutex> lock(self->mutex);
          auto it = self->links.find(peerId);
          if (it == self->links.end() || self->stopping) return;
          id = it->second->id;
          if (self->role == NetRole::Guest) id = 0;
          NetEvent e;
          e.kind = NetEvent::Received;
          e.peer = id;
          e.data = std::move(bytes);
          self->events.push_back(std::move(e));
        }
      }
    });
  }

  void channelOpened(const std::string& peerId) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    auto found = links.find(peerId);
    if (stopping || found == links.end() || found->second->connected) return;
    found->second->connected = true;
    NetEvent e;
    e.kind = NetEvent::Connected;
    e.peer = role == NetRole::Host ? found->second->id : 0;
    events.push_back(std::move(e));
  }

  void dropLink(const std::string& peerId, const std::string& reason) {
    std::shared_ptr<Link> link;
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      auto found = links.find(peerId);
      if (stopping || found == links.end()) return;
      link = found->second;
      links.erase(found);
      if (role == NetRole::Guest) {
        NetEvent e;
        e.kind = link->connected ? NetEvent::HostLost : NetEvent::Failed;
        e.message = link->connected ? "Host left the room" : reason;
        events.push_back(std::move(e));
      } else if (link->connected) {
        NetEvent e;
        e.kind = NetEvent::Disconnected;
        e.peer = link->id;
        events.push_back(std::move(e));
      }
    }
    try {
      if (link->channel && link->channel->isOpen()) link->channel->close();
      if (link->pc) link->pc->close();
    } catch (...) {
    }
  }

  void acceptOffer(const std::string& peerId, const Json& payload) {
    std::string connectionId = payload.value("connectionId", std::string());
    if (connectionId.empty()) return;
    auto link = createLink(peerId, connectionId, false);
    if (!link) {
      sendSignal({{"type", "ERROR"},
                  {"payload", {{"msg", "Room is full (8 players maximum)."}}},
                  {"dst", peerId}});
      return;
    }
    try {
      std::string sdp = payload.at("sdp").at("sdp").get<std::string>();
      link->pc->setRemoteDescription(rtc::Description(sdp, "offer"));
    } catch (const std::exception& e) {
      fail(std::string("Invalid WebRTC offer: ") + e.what());
    }
  }

  void handleSignal(const std::string& raw) {
    Json message;
    try {
      message = Json::parse(raw);
    } catch (...) {
      return;
    }
    std::string type = message.value("type", std::string());
    if (type == "OPEN") {
      bool join = false;
      std::string hostId;
      {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if (stopping || registered) return;
        registered = true;
        heartbeatAt = Clock::now() + std::chrono::seconds(5);
        events.push_back(NetEvent{NetEvent::Ready});
        join = role == NetRole::Guest;
        hostId = std::string(PEER_PREFIX) + code;
      }
      if (join) {
        std::string connectionId = "dc_" + randomText(18);
        auto link = createLink(hostId, connectionId, true);
        if (!link) {
          fail("Could not create the peer connection.");
          return;
        }
        // Creating the DataChannel starts WebRTC negotiation. Its SDP offer and
        // trickled ICE candidates are sent by the callbacks installed in createLink().
      }
      return;
    }
    if (type == "ID-TAKEN") {
      fail("That room code is already in use. Host again for a new code.");
      return;
    }
    if (type == "EXPIRE") {
      fail("Room not found. Check the five-character code and ask the host to reopen it.");
      return;
    }
    if (type == "ERROR") {
      std::string detail = message.value("payload", Json::object()).value("msg", "Signaling server error");
      fail(detail);
      return;
    }

    std::string peerId = message.value("src", std::string());
    if (peerId.empty()) return;
    if (type == "OFFER" && role == NetRole::Host) {
      acceptOffer(peerId, message.value("payload", Json::object()));
      return;
    }
    auto found = links.find(peerId);
    if (found == links.end()) return;
    auto link = found->second;
    Json payload = message.value("payload", Json::object());
    try {
      if (type == "ANSWER" && role == NetRole::Guest) {
        link->pc->setRemoteDescription(
            rtc::Description(payload.at("sdp").at("sdp").get<std::string>(), "answer"));
      } else if (type == "CANDIDATE") {
        Json candidate = payload.at("candidate");
        link->pc->addRemoteCandidate(rtc::Candidate(
            candidate.at("candidate").get<std::string>(),
            candidate.value("sdpMid", std::string("0"))));
      } else if (type == "LEAVE") {
        dropLink(peerId, "Peer disconnected");
      }
    } catch (const std::exception& e) {
      fail(std::string("WebRTC negotiation failed: ") + e.what());
    }
  }

  bool start(NetRole requestedRole, const std::string& room) {
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      stopping = false;
      role = requestedRole;
      code = room;
      selfId = requestedRole == NetRole::Host ? std::string(PEER_PREFIX) + room
                                               : "gta6-fanmade-p-" + randomText(18);
      registered = false;
      nextId = 1;
      events.clear();
      error.clear();
    }
    auto socket = std::make_shared<rtc::WebSocket>();
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      signaling = socket;
    }
    std::weak_ptr<Impl> weak = weak_from_this();
    socket->onMessage([weak](auto data) {
      if (!std::holds_alternative<std::string>(data)) return;
      if (auto self = weak.lock()) self->handleSignal(std::get<std::string>(data));
    });
    socket->onError([weak](std::string message) {
      if (auto self = weak.lock()) self->fail("Could not reach P2P signaling: " + message);
    });
    socket->onClosed([weak]() {
      if (auto self = weak.lock()) self->fail("P2P signaling connection closed.");
    });
    std::string url = "wss://" + std::string(PEER_HOST) +
                      "/peerjs?key=peerjs&id=" + selfId +
                      "&token=" + randomText(24) + "&version=" + PEER_VERSION;
    try {
      socket->open(url);
    } catch (const std::exception& e) {
      fail(std::string("Could not open P2P signaling: ") + e.what());
      return false;
    }
    return true;
  }

  void shutdown() {
    std::vector<std::shared_ptr<Link>> oldLinks;
    std::shared_ptr<rtc::WebSocket> oldSocket;
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      if (stopping) return;
      stopping = true;
      role = NetRole::Off;
      registered = false;
      oldSocket = std::move(signaling);
      for (auto& pair : links) oldLinks.push_back(pair.second);
      links.clear();
      events.clear();
      code.clear();
    }
    for (const auto& link : oldLinks) {
      try {
        if (link->channel) link->channel->close();
        if (link->pc) link->pc->close();
      } catch (...) {
      }
    }
    try {
      if (oldSocket) oldSocket->close();
    } catch (...) {
    }
  }
};

#endif

Net::Net()
#if GTA6_ENABLE_NETWORK
    : impl_(std::make_shared<Impl>())
#else
    : impl_(nullptr)
#endif
{}

Net::~Net() { stop(); }

bool Net::host() {
#if GTA6_ENABLE_NETWORK
  stop();
  return impl_->start(NetRole::Host, randomText(5));
#else
  lastError = "multiplayer was disabled when this build was configured";
  return false;
#endif
}

bool Net::join(const std::string& roomCode) {
#if GTA6_ENABLE_NETWORK
  std::string code = normalizeRoomCode(roomCode);
  if (!validRoomCode(code)) {
    lastError = "Enter a valid five-character room code.";
    return false;
  }
  stop();
  return impl_->start(NetRole::Guest, code);
#else
  (void)roomCode;
  lastError = "multiplayer was disabled when this build was configured";
  return false;
#endif
}

void Net::stop() {
#if GTA6_ENABLE_NETWORK
  if (impl_) impl_->shutdown();
#endif
}

std::vector<NetEvent> Net::poll() {
  std::vector<NetEvent> out;
#if GTA6_ENABLE_NETWORK
  std::shared_ptr<rtc::WebSocket> socket;
  bool heartbeat = false;
  bool hostLost = false;
  {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    out.swap(impl_->events);
    if (impl_->registered && !impl_->stopping && Impl::Clock::now() >= impl_->heartbeatAt) {
      impl_->heartbeatAt = Impl::Clock::now() + std::chrono::seconds(5);
      socket = impl_->signaling;
      heartbeat = true;
    }
    for (const NetEvent& e : out) {
      if (e.kind == NetEvent::Failed) lastError = e.message;
      if (e.kind == NetEvent::HostLost) hostLost = true;
    }
  }
  if (heartbeat && socket) {
    try { socket->send("{\"type\":\"HEARTBEAT\"}"); } catch (...) {}
  }
  if (hostLost) stop();
#endif
  return out;
}

NetRole Net::role() const {
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return impl_->role;
#else
  return NetRole::Off;
#endif
}

bool Net::online() const { return role() != NetRole::Off; }
bool Net::hosting() const { return role() == NetRole::Host; }
bool Net::guest() const { return role() == NetRole::Guest; }

int Net::clientCount() const {
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  int count = 0;
  for (const auto& pair : impl_->links) if (pair.second->connected) count++;
  return count;
#else
  return 0;
#endif
}

std::vector<uint32_t> Net::clients() const {
  std::vector<uint32_t> ids;
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  for (const auto& pair : impl_->links) {
    if (pair.second->connected) ids.push_back(pair.second->id);
  }
#endif
  return ids;
}

std::string Net::roomCode() const {
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return impl_->code;
#else
  return {};
#endif
}

bool Net::broadcast(const void* data, size_t len) { return broadcastExcept(0, data, len); }

bool Net::broadcastExcept(uint32_t except, const void* data, size_t len) {
#if GTA6_ENABLE_NETWORK
  if (!data || !len) return false;
  std::vector<std::shared_ptr<rtc::DataChannel>> channels;
  {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    if (impl_->role != NetRole::Host) return false;
    for (const auto& pair : impl_->links) {
      const auto& link = pair.second;
      if (link->connected && link->verified && link->id != except && link->channel)
        channels.push_back(link->channel);
    }
  }
  rtc::binary message(len);
  std::memcpy(message.data(), data, len);
  bool sent = false;
  for (const auto& channel : channels) {
    try { channel->send(message); sent = true; } catch (...) {}
  }
  return sent;
#else
  (void)except; (void)data; (void)len;
  return false;
#endif
}

bool Net::setVerified(uint32_t peer) {
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  if (impl_->role != NetRole::Host) return false;
  for (const auto& pair : impl_->links) {
    if (pair.second->id == peer && pair.second->connected) {
      pair.second->verified = true;
      return true;
    }
  }
  return false;
#else
  (void)peer;
  return false;
#endif
}

bool Net::isVerified(uint32_t peer) const {
#if GTA6_ENABLE_NETWORK
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  for (const auto& pair : impl_->links) {
    if (pair.second->id == peer) return pair.second->verified;
  }
  return false;
#else
  (void)peer;
  return false;
#endif
}

bool Net::disconnect(uint32_t peer) {
#if GTA6_ENABLE_NETWORK
  std::string peerId;
  {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    for (const auto& pair : impl_->links) {
      if (pair.second->id == peer) {
        peerId = pair.first;
        break;
      }
    }
  }
  if (peerId.empty()) return false;
  impl_->dropLink(peerId, "Removed by host");
  return true;
#else
  (void)peer;
  return false;
#endif
}

bool Net::sendTo(uint32_t peer, const void* data, size_t len) {
#if GTA6_ENABLE_NETWORK
  if (!data || !len) return false;
  std::shared_ptr<rtc::DataChannel> channel;
  {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    if (impl_->role != NetRole::Host) return false;
    for (const auto& pair : impl_->links) {
      if (pair.second->id == peer && pair.second->connected) channel = pair.second->channel;
    }
  }
  if (!channel) return false;
  try {
    rtc::binary message(len);
    std::memcpy(message.data(), data, len);
    channel->send(std::move(message));
    return true;
  } catch (...) { return false; }
#else
  (void)peer; (void)data; (void)len;
  return false;
#endif
}

bool Net::sendToHost(const void* data, size_t len) {
#if GTA6_ENABLE_NETWORK
  if (!data || !len) return false;
  std::shared_ptr<rtc::DataChannel> channel;
  {
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    if (impl_->role != NetRole::Guest || impl_->links.empty()) return false;
    channel = impl_->links.begin()->second->channel;
  }
  if (!channel) return false;
  try {
    rtc::binary message(len);
    std::memcpy(message.data(), data, len);
    channel->send(std::move(message));
    return true;
  } catch (...) { return false; }
#else
  (void)data; (void)len;
  return false;
#endif
}

}  // namespace g6
