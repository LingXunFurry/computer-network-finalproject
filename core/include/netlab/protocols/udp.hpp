#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

struct UDPDatagram {
    static constexpr std::size_t headerSize = 8;
    static constexpr std::uint8_t protocol = 17;

    std::uint16_t sourcePort{};
    std::uint16_t destinationPort{};
    Bytes payload;
    std::uint16_t checksum{};

    Bytes serialize(IPv4Address source, IPv4Address destination) const;
    static UDPDatagram deserialize(ByteView bytes, IPv4Address source, IPv4Address destination);
};

} // namespace netlab
