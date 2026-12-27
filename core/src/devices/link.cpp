#include "netlab/devices/link.hpp"

#include <stdexcept>

namespace netlab {

std::size_t Link::direction(InterfaceId from) const {
    if (from == endpoints[0]) {
        return 0;
    }
    if (from == endpoints[1]) {
        return 1;
    }
    throw std::invalid_argument("interface does not belong to the link");
}

Time Link::transmissionTime(std::size_t bits) const {
    const auto scaled = static_cast<Time>(bits) * second;
    return scaled / config.bitsPerSecond + (scaled % config.bitsPerSecond != 0 ? 1 : 0);
}

} // namespace netlab
