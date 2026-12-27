#include "netlab/routing/rip.hpp"

#include <algorithm>
#include <tuple>

namespace netlab {

std::vector<RouteChange> RIPProtocol::setInterface(InterfaceId interface, IPv4Network network,
                                                   bool up, Time now) {
    std::set<IPv4Network> affected{network};
    if (up) {
        direct_.insert_or_assign(
            network, Route{network, std::nullopt, interface, 1, RouteSource::direct, now});
    } else {
        direct_.erase(network);
        for (auto& [prefix, candidates] : candidates_) {
            if (candidates.erase(interface) != 0) {
                affected.insert(prefix);
            }
        }
    }
    return recompute(affected, now);
}

std::vector<RouteChange> RIPProtocol::receive(InterfaceId interface, IPv4Address neighbor,
                                              std::span<const RipEntry> entries, Time now) {
    std::set<IPv4Network> affected;
    for (const auto& entry : entries) {
        const auto metric = static_cast<std::uint8_t>(std::min(16, entry.metric + 1));
        auto& candidates = candidates_[entry.network];
        if (metric == 16) {
            candidates.erase(interface);
        } else {
            const Route route{entry.network, neighbor, interface, metric, RouteSource::rip, now};
            const auto found = candidates.find(interface);
            if (found == candidates.end()) {
                candidates.emplace(interface, Candidate{route, ++nextOrder_});
            } else {
                found->second.route = route;
            }
        }
        affected.insert(entry.network);
    }
    return recompute(affected, now);
}

std::vector<RipEntry> RIPProtocol::advertise(InterfaceId interface) const {
    std::vector<RipEntry> entries;
    for (const auto& [network, route] : table_.entries()) {
        const bool reverse = route.source == RouteSource::rip && route.interface == interface;
        entries.push_back({network, reverse ? std::uint8_t{16} : route.metric, 0, {}});
    }
    return entries;
}

std::optional<Time> RIPProtocol::nextDeadline() const {
    std::optional<Time> next;
    const auto consider = [&next](Time deadline) {
        if (!next || deadline < *next) {
            next = deadline;
        }
    };
    for (const auto& [network, neighbors] : candidates_) {
        for (const auto& [interface, candidate] : neighbors) {
            consider(candidate.route.updatedAt + routeTimeout);
        }
    }
    for (const auto& [network, route] : table_.entries()) {
        if (!route.valid()) {
            consider(route.updatedAt + garbagePeriod);
        }
    }
    return next;
}

std::vector<RouteChange> RIPProtocol::expire(Time now) {
    std::set<IPv4Network> affected;
    for (auto& [network, neighbors] : candidates_) {
        const auto removed = std::erase_if(neighbors, [now](const auto& item) {
            return item.second.route.updatedAt + routeTimeout <= now;
        });
        if (removed != 0) {
            affected.insert(network);
        }
    }
    auto changes = recompute(affected, now);
    std::vector<IPv4Network> garbage;
    for (const auto& [network, route] : table_.entries()) {
        if (!route.valid() && route.updatedAt + garbagePeriod <= now) {
            garbage.push_back(network);
        }
    }
    for (const auto& network : garbage) {
        table_.erase(network);
        changes.push_back({network, RouteChangeKind::removed});
    }
    return changes;
}

const Route* RIPProtocol::bestRoute(IPv4Network network, const Route* current) const {
    if (const auto direct = direct_.find(network); direct != direct_.end()) {
        return &direct->second;
    }
    const auto found = candidates_.find(network);
    if (found == candidates_.end() || found->second.empty()) {
        return nullptr;
    }
    const auto& neighbors = found->second;
    const auto preferred = std::ranges::min_element(neighbors, {}, [](const auto& entry) {
        return std::tie(entry.second.route.metric, entry.second.learnedOrder);
    });
    if (current != nullptr && current->valid() && current->source == RouteSource::rip) {
        const auto incumbent = neighbors.find(current->interface);
        if (incumbent != neighbors.end() &&
            incumbent->second.route.metric == preferred->second.route.metric) {
            return &incumbent->second.route;
        }
    }
    return &preferred->second.route;
}

std::vector<RouteChange> RIPProtocol::recompute(const std::set<IPv4Network>& affected, Time now) {
    std::vector<RouteChange> changes;
    for (const auto& network : affected) {
        auto empty = candidates_.find(network);
        if (empty != candidates_.end() && empty->second.empty()) {
            candidates_.erase(empty);
        }
        const auto* current = table_.find(network);
        const auto* best = bestRoute(network, current);
        if (best != nullptr) {
            if (current == nullptr) {
                changes.push_back({network, RouteChangeKind::added});
            } else if (std::tie(current->interface, current->nextHop, current->metric,
                                current->source) !=
                       std::tie(best->interface, best->nextHop, best->metric, best->source)) {
                changes.push_back({network, RouteChangeKind::changed});
            }
            table_.set(*best);
        } else if (current != nullptr && current->valid()) {
            auto unreachable = *current;
            unreachable.metric = 16;
            unreachable.updatedAt = now;
            table_.set(unreachable);
            changes.push_back({network, RouteChangeKind::invalidated});
        }
    }
    return changes;
}

} // namespace netlab
