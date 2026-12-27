#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

struct IPv4Header {
    static constexpr std::size_t size = 20;

    std::uint8_t version{4};
    std::uint8_t ihl{5};
    std::uint8_t dscp{};
    std::uint8_t ecn{};
    std::uint16_t identification{};
    std::uint8_t flags{2};
    std::uint16_t fragmentOffset{};
    std::uint8_t ttl{64};
    std::uint8_t protocol{};
    std::uint16_t checksum{};
    IPv4Address source;
    IPv4Address destination;
};

struct IPv4Packet {
    IPv4Header header;
    Bytes payload;

    std::size_t length() const { return IPv4Header::size + payload.size(); }
    Bytes serialize() const;
    // Ethernet II delivers its entire data field, which may include padding.
    static IPv4Packet deserialize(ByteView bytes);
};

} // namespace netlab
