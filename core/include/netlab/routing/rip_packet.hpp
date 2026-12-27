#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

struct RipEntry {
    IPv4Network network;
    std::uint8_t metric{16};
    std::uint16_t routeTag{};
    IPv4Address nextHop;
};

struct RipResponse {
    static constexpr std::uint16_t port = 520;
    static constexpr IPv4Address multicast{0xe0000009};
    static constexpr MacAddress multicastMac{{0x01, 0x00, 0x5e, 0x00, 0x00, 0x09}};
    static constexpr std::size_t maxEntries = 25;

    std::vector<RipEntry> entries;

    Bytes serialize() const;
    static RipResponse deserialize(ByteView bytes);
};

} // namespace netlab
