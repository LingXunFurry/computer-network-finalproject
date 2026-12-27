#pragma once

#include "netlab/routing/rip_packet.hpp"
#include "netlab/routing/routing_table.hpp"

#include <set>

namespace netlab {

class RIPProtocol {
  public:
    static constexpr Time updatePeriod = 30 * second;
    static constexpr Time routeTimeout = 180 * second;
    static constexpr Time garbagePeriod = 120 * second;
    static constexpr Time triggerDelay = second;

    const RoutingTable& table() const { return table_; }
    std::vector<RouteChange> setInterface(InterfaceId interface, IPv4Network network, bool up,
                                          Time now);
    std::vector<RouteChange> receive(InterfaceId interface, IPv4Address neighbor,
                                     std::span<const RipEntry> entries, Time now);
    std::vector<RipEntry> advertise(InterfaceId interface) const;
    std::optional<Time> nextDeadline() const;
    std::vector<RouteChange> expire(Time now);

  private:
    struct Candidate {
        Route route;
        std::uint64_t learnedOrder;
    };

    std::vector<RouteChange> recompute(const std::set<IPv4Network>& affected, Time now);
    const Route* bestRoute(IPv4Network network, const Route* current) const;

    RoutingTable table_;
    std::map<IPv4Network, Route> direct_;
    std::map<IPv4Network, std::map<InterfaceId, Candidate>> candidates_;
    std::uint64_t nextOrder_{};
};

} // namespace netlab
