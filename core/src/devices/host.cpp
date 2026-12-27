#include "netlab/devices/device.hpp"

#include "netlab/protocols/application.hpp"
#include "netlab/protocols/tcp.hpp"
#include "netlab/simulation/engine.hpp"

namespace netlab {

NetworkDevice::NetworkDevice(DeviceId id, std::string name) : id_(id), name_(std::move(name)) {}

Host::Host(DeviceId id, std::string name, HostConfig config)
    : NetworkDevice(id, std::move(name)), config_(config), sendNext_(config.sendFirst),
      receiveNext_(config.receiveFirst) {}

void Host::send(SimulationEngine& engine, IPv4Address destination, MessageId message,
                const std::string& text, std::uint8_t ttl) {
    const auto& port = engine.interface(interfaces().front());
    chat_.push_back(message);
    const PacketTransit submitted{message, 0, {}};
    if (text.empty() || text.size() > port.mtu - IPv4Header::size - TCPHeader::size) {
        engine.drop(id(), submitted,
                    text.empty() ? "Chat message is empty" : "Chat exceeds the link MTU", port.id);
        return;
    }

    Bytes bytes;
    try {
        bytes = ApplicationMessage{text}.serialize();
    } catch (const ProtocolError& error) {
        engine.drop(id(), submitted, error.what(), port.id);
        return;
    }
    const bool idle = pending_.empty();
    pending_.push_back({message, destination, ttl, std::move(bytes)});
    if (idle) {
        transmitPending(engine);
    }
}

void Host::transmitPending(SimulationEngine& engine) {
    auto& pending = pending_.front();
    if (pending.attempt == 0) {
        pending.sequence = sendNext_;
        sendNext_ += static_cast<std::uint32_t>(pending.bytes.size());
    }
    const auto attempt = ++pending.attempt;
    const auto message = pending.id;
    auto& entry = engine.messages_.at(message);
    entry.attempts = attempt;
    if (entry.status != MessageStatus::delivered) {
        entry.status = attempt == 1 ? MessageStatus::inFlight : MessageStatus::retrying;
        entry.path.clear();
    }

    TCPSegment segment{{.sourcePort = config_.port,
                        .destinationPort = config_.peerPort,
                        .sequence = pending.sequence,
                        .acknowledgment = receiveNext_},
                       pending.bytes};
    transmitTcp(engine, pending.destination, pending.ttl, std::move(segment),
                {message, attempt, {}});
    engine.schedule(engine.time() + retransmissionTimeout, [this, &engine, message] {
        if (!pending_.empty() && pending_.front().id == message) {
            transmitPending(engine);
        }
    });
}

void Host::acknowledge(SimulationEngine& engine, std::uint32_t acknowledgment) {
    // With one outstanding data segment, SND.NXT is the exact cumulative ACK for it.
    if (pending_.empty() || acknowledgment != sendNext_) {
        return;
    }
    pending_.pop_front();
    if (!pending_.empty()) {
        transmitPending(engine);
    }
}

void Host::sendAck(SimulationEngine& engine, IPv4Address destination) {
    const TCPSegment segment{{.sourcePort = config_.port,
                              .destinationPort = config_.peerPort,
                              .sequence = sendNext_,
                              .acknowledgment = receiveNext_,
                              .flags = TCPHeader::ack},
                             {}};
    transmitTcp(engine, destination, IPv4Header{}.ttl, segment, {});
}

void Host::transmitTcp(SimulationEngine& engine, IPv4Address destination, std::uint8_t ttl,
                       TCPSegment segment, PacketTransit transit) {
    const auto& port = engine.interface(interfaces().front());
    const IPv4Packet packet{{.identification = nextIdentification(),
                             .ttl = ttl,
                             .protocol = TCPHeader::protocol,
                             .source = port.address,
                             .destination = destination},
                            segment.serialize(port.address, destination)};
    if (transit.attempt > 1) {
        auto trace = std::make_shared<PacketSnapshot>();
        trace->layer(Layer::transport) = packet.payload;
        Event event;
        event.type = EventType::tcpRetransmit;
        event.source = id();
        event.interface = port.id;
        event.message = transit.message;
        event.attempt = transit.attempt;
        event.layer = Layer::transport;
        event.detail = "TCP acknowledgment timeout; retransmitting the same data bytes";
        event.packet = std::move(trace);
        engine.record(std::move(event));
    }
    const auto nextHop = port.network.contains(destination) ? destination : config_.gateway;
    engine.transmitIPv4(port.id, nextHop, packet, std::move(transit), std::move(segment.payload));
}

void Host::receive(SimulationEngine& engine, InterfaceId interfaceId, IPv4Packet packet,
                   PacketTransit transit, Snapshot trace) {
    const auto& port = engine.interface(interfaceId);
    try {
        if (packet.header.destination != port.address ||
            packet.header.protocol != TCPHeader::protocol || packet.header.ttl == 0) {
            throw ProtocolError("host expected a local TCP chat packet with a positive TTL");
        }
        const auto segment = TCPSegment::deserialize(packet.payload, packet.header.source,
                                                     packet.header.destination);
        const bool pureAck = segment.header.flags == TCPHeader::ack && segment.payload.empty();
        const bool data = segment.header.flags == TCPHeader::pshAck && !segment.payload.empty() &&
                          transit.message != 0;
        if (segment.header.sourcePort != config_.peerPort ||
            segment.header.destinationPort != config_.port || (!pureAck && !data)) {
            throw ProtocolError("TCP segment does not match the teaching connection");
        }
        auto decoded = std::make_shared<PacketSnapshot>(*trace);
        decoded->layer(Layer::transport) = std::move(packet.payload);
        Event event;
        event.source = id();
        event.interface = interfaceId;
        event.message = transit.message;
        event.attempt = transit.attempt;
        event.packet = decoded;

        if (pureAck) {
            event.type = EventType::tcpAck;
            event.layer = Layer::transport;
            event.detail = "TCP acknowledgment " + std::to_string(segment.header.acknowledgment);
            engine.record(std::move(event));
            acknowledge(engine, segment.header.acknowledgment);
            return;
        }

        acknowledge(engine, segment.header.acknowledgment);
        if (segment.header.sequence != receiveNext_) {
            // TCP sequence numbers wrap. A duplicate occupies only bytes already received.
            const auto distance = receiveNext_ - segment.header.sequence;
            if (distance >= 0x80000000u || segment.payload.size() > distance) {
                engine.drop(id(), transit, "TCP is waiting for earlier data bytes", interfaceId,
                            decoded);
            }
            sendAck(engine, packet.header.source);
            return;
        }

        auto application = ApplicationMessage::deserialize(segment.payload);
        receiveNext_ += static_cast<std::uint32_t>(segment.payload.size());
        decoded->layer(Layer::application) = segment.payload;
        event.type = EventType::decapsulate;
        engine.stage(std::move(event), {Layer::transport, Layer::application});
        engine.schedule(engine.time(), [this, &engine, transit = std::move(transit), decoded,
                                        peer = packet.header.source,
                                        text = std::move(application.text)]() mutable {
            chat_.push_back(transit.message);
            engine.deliver(id(), std::move(transit), std::move(text), std::move(decoded));
            sendAck(engine, peer);
        });
    } catch (const ProtocolError& error) {
        engine.drop(id(), transit, error.what(), interfaceId, std::move(trace));
    }
}

} // namespace netlab
