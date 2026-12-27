#pragma once

#include "netlab/simulation/event.hpp"

namespace netlab {

struct PacketField {
    std::string name;
    std::size_t bitOffset;
    std::size_t bitLength;
    std::string value;
    std::string description;
    std::string origin;
};

std::vector<PacketField> inspectFields(const PacketSnapshot& snapshot, Layer layer);
Bytes physicalOctets(ByteView bits);

} // namespace netlab
