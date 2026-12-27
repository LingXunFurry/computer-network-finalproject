#pragma once

#include "netlab/simulation/topology.hpp"

#include <map>

namespace netlab {

enum class RouteSource { direct, rip };

struct Route {
    IPv4Network network;
    std::optional<IPv4Address> nextHop;
    InterfaceId interface{};
    std::uint8_t metric{16};
    RouteSource source{RouteSource::direct};
    Time updatedAt{};

    bool valid() const { return metric < 16; }
};

enum class RouteChangeKind { added, changed, invalidated, removed };

struct RouteChange {
    IPv4Network network;
    RouteChangeKind kind;
};

class RoutingTable {
  public:
    const std::map<IPv4Network, Route>& entries() const { return entries_; }
    const Route* find(IPv4Network network) const;
    const Route* longestMatch(IPv4Address address) const;
    void set(const Route& route);
    void erase(IPv4Network network);

  private:
    std::map<IPv4Network, Route> entries_;
};

} // namespace netlab
