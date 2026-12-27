#include "netlab/routing/routing_table.hpp"

namespace netlab {

const Route* RoutingTable::find(IPv4Network network) const {
    const auto found = entries_.find(network);
    return found == entries_.end() ? nullptr : &found->second;
}

const Route* RoutingTable::longestMatch(IPv4Address address) const {
    const Route* best = nullptr;
    for (const auto& [network, route] : entries_) {
        if (route.valid() && network.contains(address) &&
            (best == nullptr || network.prefix() > best->network.prefix())) {
            best = &route;
        }
    }
    return best;
}

void RoutingTable::set(const Route& route) {
    entries_.insert_or_assign(route.network, route);
}

void RoutingTable::erase(IPv4Network network) {
    entries_.erase(network);
}

} // namespace netlab
