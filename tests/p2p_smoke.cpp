#include "game/net.h"

#include <chrono>
#include <cstdio>
#include <thread>
#include <rtc/rtc.hpp>

int main() {
  using namespace std::chrono;
  rtc::InitLogger(rtc::LogLevel::Warning);
  g6::Net host;
  if (!host.host()) {
    std::fprintf(stderr, "Host startup failed: %s\n", host.lastError.c_str());
    return 1;
  }

  const auto registrationDeadline = steady_clock::now() + seconds(20);
  bool hostReady = false;
  while (!hostReady && steady_clock::now() < registrationDeadline) {
    for (const auto& event : host.poll()) {
      if (event.kind == g6::NetEvent::Ready) hostReady = true;
      if (event.kind == g6::NetEvent::Failed) {
        std::fprintf(stderr, "Host signaling failed: %s\n", event.message.c_str());
        return 1;
      }
    }
    std::this_thread::sleep_for(milliseconds(10));
  }
  if (!hostReady) {
    std::fprintf(stderr, "Timed out registering the host with the room service.\n");
    return 1;
  }

  const std::string code = host.roomCode();
  g6::Net guest;
  if (!guest.join(code)) {
    std::fprintf(stderr, "Guest startup failed: %s\n", guest.lastError.c_str());
    host.stop();
    return 1;
  }

  bool hostConnected = false;
  bool guestConnected = false;
  std::string failure;
  const auto connectionDeadline = steady_clock::now() + seconds(30);
  while ((!hostConnected || !guestConnected) && steady_clock::now() < connectionDeadline) {
    for (const auto& event : host.poll()) {
      if (event.kind == g6::NetEvent::Connected) hostConnected = true;
      if (event.kind == g6::NetEvent::Failed) failure = event.message;
    }
    for (const auto& event : guest.poll()) {
      if (event.kind == g6::NetEvent::Connected) guestConnected = true;
      if (event.kind == g6::NetEvent::Failed || event.kind == g6::NetEvent::HostLost) {
        failure = event.message;
      }
    }
    if (!failure.empty()) break;
    std::this_thread::sleep_for(milliseconds(10));
  }

  guest.stop();
  host.stop();
  if (!hostConnected || !guestConnected) {
    std::fprintf(stderr, "Room %s peer connection failed: %s\n", code.c_str(),
                 failure.empty() ? "timed out" : failure.c_str());
    return 1;
  }
  std::printf("Room %s connected host and guest over WebRTC.\n", code.c_str());
  return 0;
}
