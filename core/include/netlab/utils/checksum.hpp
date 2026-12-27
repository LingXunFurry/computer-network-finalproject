#pragma once

#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

namespace netlab {

std::uint16_t internetChecksum(ByteView bytes);
std::uint16_t transportChecksum(ByteView bytes, IPv4Address source, IPv4Address destination,
                                std::uint8_t protocol);
std::uint32_t ethernetCrc32(ByteView bytes);

} // namespace netlab
