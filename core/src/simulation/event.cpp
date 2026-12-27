#include "netlab/simulation/event.hpp"

#include <array>

namespace netlab {

std::string_view eventName(EventType type) {
    constexpr std::array<std::string_view, 14> names{"MESSAGE_SEND",
                                                     "LAYER_ENCAPSULATION",
                                                     "FRAME_TRANSMIT",
                                                     "FRAME_RECEIVE",
                                                     "LAYER_DECAPSULATION",
                                                     "ROUTE_LOOKUP",
                                                     "PACKET_FORWARD",
                                                     "PACKET_DROP",
                                                     "RIP_UPDATE_SEND",
                                                     "RIP_UPDATE_RECEIVE",
                                                     "ROUTE_TABLE_CHANGED",
                                                     "LINK_DOWN",
                                                     "LINK_UP",
                                                     "MESSAGE_DELIVERED"};
    return names.at(static_cast<std::size_t>(type));
}

std::string_view layerName(Layer layer) {
    constexpr std::array<std::string_view, 5> names{"application", "transport", "network",
                                                    "ethernet", "physical"};
    return names.at(static_cast<std::size_t>(layer));
}

} // namespace netlab
