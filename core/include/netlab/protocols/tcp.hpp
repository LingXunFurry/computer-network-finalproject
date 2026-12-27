#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

struct TCPHeader {
    static constexpr std::size_t size = 20;
    static constexpr std::uint8_t protocol = 6;
    static constexpr std::uint8_t ack = 0x10;
    static constexpr std::uint8_t pshAck = 0x18;

    std::uint16_t sourcePort{};
    std::uint16_t destinationPort{};
    std::uint32_t sequence{};
    std::uint32_t acknowledgment{};
    std::uint8_t dataOffset{5};
    std::uint8_t reserved{};
    std::uint8_t flags{pshAck};
    std::uint16_t window{65535};
    std::uint16_t checksum{};
    std::uint16_t urgentPointer{};
};

struct TCPSegment {
    TCPHeader header;
    Bytes payload;

    Bytes serialize(IPv4Address source, IPv4Address destination) const;
    static TCPSegment deserialize(ByteView bytes, IPv4Address source, IPv4Address destination);
};

} // namespace netlab
