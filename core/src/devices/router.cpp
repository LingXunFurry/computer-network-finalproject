#include "netlab/devices/device.hpp"

#include "netlab/protocols/udp.hpp"
#include "netlab/simulation/engine.hpp"

#include <algorithm>
#include <iterator>

namespace netlab {

void Router::start(SimulationEngine& engine) {
    std::vector<RouteChange> changes;
    for (const auto id : interfaces()) {
        const auto& port = engine.interface(id);
        auto added = rip_.setInterface(id, port.network, port.up, engine.time());
        changes.insert(changes.end(), added.begin(), added.end());
    }
    routesChanged(engine, std::move(changes));
    schedulePeriodic(engine);
}

void Router::linkChanged(SimulationEngine& engine, const NetworkInterface& port) {
    routesChanged(engine, rip_.setInterface(port.id, port.network, port.up, engine.time()));
    if (port.up) {
        trigger(engine);
    }
    scheduleExpiration(engine);
}

void Router::routesChanged(SimulationEngine& engine, std::vector<RouteChange> changes) {
    if (changes.empty()) {
        return;
    }
    Event event;
    event.type = EventType::routesChanged;
    event.source = id();
    event.detail = "Local routing table changed";
    event.changes = std::move(changes);
    for (const auto& [network, route] : rip_.table().entries()) {
        event.routes.push_back(route);
    }
    engine.record(std::move(event));
    trigger(engine);
}

void Router::trigger(SimulationEngine& engine) {
    if (triggerPending_) {
        return;
    }
    triggerPending_ = true;
    engine.schedule(engine.time() + RIPProtocol::triggerDelay, [this, &engine] {
        triggerPending_ = false;
        transmitRip(engine);
    });
}

void Router::schedulePeriodic(SimulationEngine& engine) {
    engine.schedule(engine.time() + RIPProtocol::updatePeriod, [this, &engine] {
        transmitRip(engine);
        schedulePeriodic(engine);
    });
}

void Router::scheduleExpiration(SimulationEngine& engine) {
    const auto next = rip_.nextDeadline();
    if (next == expiration_) {
        return;
    }
    expiration_ = next;
    if (next) {
        engine.schedule(*next, [this, &engine, when = *next] {
            if (expiration_ == when) {
                expiration_.reset();
                routesChanged(engine, rip_.expire(engine.time()));
                scheduleExpiration(engine);
            }
        });
    }
}

void Router::transmitRip(SimulationEngine& engine) {
    for (const auto interfaceId : interfaces()) {
        const auto& port = engine.interface(interfaceId);
        const auto& target = engine.peer(interfaceId);
        if (!port.up || engine.devices().at(target.device)->routingTable() == nullptr) {
            continue;
        }
        const auto entries = rip_.advertise(interfaceId);
        for (std::size_t offset = 0; offset < entries.size(); offset += RipResponse::maxEntries) {
            const auto end = std::min(offset + RipResponse::maxEntries, entries.size());
            const RipResponse response{
                {std::next(entries.begin(), offset), std::next(entries.begin(), end)}};
            auto application = response.serialize();
            const UDPDatagram udp{RipResponse::port, RipResponse::port, application};
            const IPv4Packet packet{{.identification = nextIdentification(),
                                     .ttl = 1,
                                     .protocol = UDPDatagram::protocol,
                                     .source = port.address,
                                     .destination = RipResponse::multicast},
                                    udp.serialize(port.address, RipResponse::multicast)};
            engine.transmitIPv4(interfaceId, RipResponse::multicast, packet, {},
                                std::move(application));
        }
    }
}

void Router::receiveRip(SimulationEngine& engine, InterfaceId interfaceId, const IPv4Packet& packet,
                        Snapshot trace) {
    const auto& sender = engine.peer(interfaceId);
    const auto& port = engine.interface(interfaceId);
    if (!port.up || sender.address != packet.header.source || packet.header.ttl != 1 ||
        packet.header.protocol != UDPDatagram::protocol ||
        engine.devices().at(sender.device)->routingTable() == nullptr) {
        throw ProtocolError("RIPv2 control packet must come from an adjacent router");
    }
    const auto udp =
        UDPDatagram::deserialize(packet.payload, packet.header.source, packet.header.destination);
    if (udp.sourcePort != RipResponse::port || udp.destinationPort != RipResponse::port) {
        throw ProtocolError("unexpected RIPv2 UDP ports");
    }
    const auto response = RipResponse::deserialize(udp.payload);
    auto decoded = std::make_shared<PacketSnapshot>(*trace);
    decoded->layer(Layer::transport) = packet.payload;
    decoded->layer(Layer::application) = udp.payload;

    Event event;
    event.type = EventType::ripReceive;
    event.source = id();
    event.target = sender.device;
    event.interface = interfaceId;
    event.link = port.link;
    event.layer = Layer::application;
    event.detail = "RIPv2 Response accepted";
    event.packet = std::move(decoded);
    engine.record(std::move(event));
    routesChanged(engine,
                  rip_.receive(interfaceId, sender.address, response.entries, engine.time()));
    scheduleExpiration(engine);
}

void Router::receive(SimulationEngine& engine, InterfaceId interfaceId, IPv4Packet packet,
                     PacketTransit transit, Snapshot trace) {
    if (packet.header.destination == RipResponse::multicast) {
        try {
            receiveRip(engine, interfaceId, packet, trace);
        } catch (const ProtocolError& error) {
            engine.drop(id(), transit, error.what(), interfaceId, std::move(trace));
        }
        return;
    }
    if (packet.header.ttl <= 1) {
        engine.drop(id(), transit, "IPv4 TTL expired", interfaceId, std::move(trace));
        return;
    }

    const auto* route = rip_.table().longestMatch(packet.header.destination);
    Event event;
    event.type = EventType::routeLookup;
    event.source = id();
    event.interface = interfaceId;
    event.message = transit.message;
    event.attempt = transit.attempt;
    event.layer = Layer::network;
    event.packet = trace;
    event.detail = route == nullptr ? "No matching route" : "Matched " + route->network.toString();
    if (route != nullptr) {
        event.target = engine.peer(route->interface).device;
        event.link = engine.interface(route->interface).link;
    }
    engine.record(std::move(event));
    if (route == nullptr) {
        engine.drop(id(), transit, "Destination network unreachable", interfaceId,
                    std::move(trace));
        return;
    }

    --packet.header.ttl;
    const auto nextHop = route->nextHop.value_or(packet.header.destination);
    engine.transmitIPv4(route->interface, nextHop, packet, std::move(transit), {},
                        std::move(trace));
}

} // namespace netlab
