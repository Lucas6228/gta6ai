#pragma once

// The release version shown in --version and the title screen. Bump it on each
// release. Whether two players can join each other is decided by
// NET_PROTOCOL_VERSION in net.h, not by this string.
constexpr const char* GAME_VERSION = "1.3.5.1";
