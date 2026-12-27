#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

struct EthernetHeader {
    static constexpr std::size_t size = 14;
    static constexpr std::uint16_t ipv4 = 0x0800;
    static constexpr std::uint16_t arp = 0x0806;

    MacAddress destination;
    MacAddress source;
    std::uint16_t etherType{ipv4};
};

struct EthernetFrame {
    static constexpr std::size_t minimumDataSize = 46;
    static constexpr std::size_t maximumDataSize = 1500;
    static constexpr std::size_t fcsSize = 4;

    EthernetHeader header;
    // An incoming frame's data field includes any padding.
    Bytes data;
    std::uint32_t fcs{};

    Bytes serialize() const;
    static EthernetFrame deserialize(ByteView bytes);
};

} // namespace netlab
