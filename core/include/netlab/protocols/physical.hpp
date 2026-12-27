#pragma once

#include "netlab/utils/bytes.hpp"

namespace netlab {

struct BitStream {
    static constexpr std::size_t prefixBytes = 8;
    Bytes bits;

    static BitStream fromFrame(ByteView frame);
    Bytes toFrame() const;
};

} // namespace netlab
