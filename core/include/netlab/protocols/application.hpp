#pragma once

#include "netlab/utils/bytes.hpp"

#include <string>

namespace netlab {

struct ApplicationMessage {
    std::string text;

    Bytes serialize() const;
    static ApplicationMessage deserialize(ByteView bytes);
};

} // namespace netlab
