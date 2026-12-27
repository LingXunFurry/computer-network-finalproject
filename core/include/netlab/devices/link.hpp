#pragma once

#include "netlab/simulation/topology.hpp"

#include <array>

namespace netlab {

struct NetworkInterface {
    InterfaceId id;
    DeviceId device;
    LinkId link;
    IPv4Address address;
    IPv4Network network;
    MacAddress mac;
    std::size_t mtu;
    bool up{true};
};

struct Link {
    LinkId id;
    std::array<InterfaceId, 2> endpoints;
    LinkConfig config;
    bool up{true};
    std::uint64_t generation{};
    std::array<Time, 2> busyUntil{};

    std::size_t direction(InterfaceId from) const;
    InterfaceId peer(InterfaceId from) const { return endpoints[1 - direction(from)]; }
    Time transmissionTime(std::size_t bits) const;
};

} // namespace netlab
