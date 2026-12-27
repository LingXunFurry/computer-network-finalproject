#pragma once

#include "netlab/utils/address.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace netlab {

using DeviceId = std::size_t;
using InterfaceId = std::size_t;
using LinkId = std::size_t;
using MessageId = std::uint32_t;
using Time = std::uint64_t; // Virtual microseconds.
inline constexpr Time second = 1'000'000;

struct HostConfig {
    IPv4Address gateway;
    std::uint16_t port;
    std::uint16_t peerPort;
    std::uint32_t sendFirst;
    std::uint32_t receiveFirst;
};

struct DeviceConfig {
    std::string name;
    std::optional<HostConfig> host;
};

struct LinkConfig {
    DeviceId first;
    DeviceId second;
    IPv4Address firstAddress;
    IPv4Address secondAddress;
    std::uint8_t prefix;
    std::uint64_t bitsPerSecond{100'000'000};
    Time propagation{1'000};
    std::size_t mtu{1500};
    double lossRate{};
    double corruptionRate{};
};

struct TopologyConfig {
    std::vector<DeviceConfig> devices;
    std::vector<LinkConfig> links;
};

TopologyConfig courseTopology();

} // namespace netlab
