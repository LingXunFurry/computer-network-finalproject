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
    if (text.empty() || text.size() > port.mtu - IPv4Header::size - TCPHeader::size) {
        engine.drop(id(), message,
                    text.empty() ? "Chat message is empty" : "Chat exceeds the link MTU", port.id);
        return;
    }

    try {
        auto application = ApplicationMessage{text}.serialize();
        const TCPSegment segment{{.sourcePort = config_.port,
                                  .destinationPort = config_.peerPort,
                                  .sequence = sendNext_,
                                  .acknowledgment = receiveNext_},
                                 application};
        const IPv4Packet packet{{.identification = nextIdentification(),
                                 .ttl = ttl,
                                 .protocol = TCPHeader::protocol,
                                 .source = port.address,
                                 .destination = destination},
                                segment.serialize(port.address, destination)};
        const auto nextHop = port.network.contains(destination) ? destination : config_.gateway;
        if (engine.transmitIPv4(port.id, nextHop, packet, message, std::move(application))) {
            sendNext_ += static_cast<std::uint32_t>(text.size());
        }
    } catch (const ProtocolError& error) {
        engine.drop(id(), message, error.what(), port.id);
    }
}

void Host::receive(SimulationEngine& engine, InterfaceId interfaceId, IPv4Packet packet,
                   MessageId message, Snapshot trace) {
    const auto& port = engine.interface(interfaceId);
    try {
        if (message == 0 || packet.header.destination != port.address ||
            packet.header.protocol != TCPHeader::protocol || packet.header.ttl == 0) {
            throw ProtocolError("host expected a local TCP chat packet with a positive TTL");
        }
        const auto segment = TCPSegment::deserialize(packet.payload, packet.header.source,
                                                     packet.header.destination);
        if (segment.header.sourcePort != config_.peerPort ||
            segment.header.destinationPort != config_.port ||
            segment.header.flags != TCPHeader::pshAck) {
            throw ProtocolError("TCP segment does not match the teaching connection");
        }
        if (segment.header.sequence != receiveNext_) {
            throw ProtocolError("TCP sequence gap in the established connection");
        }

        auto application = ApplicationMessage::deserialize(segment.payload);
        receiveNext_ += static_cast<std::uint32_t>(segment.payload.size());
        auto decoded = std::make_shared<PacketSnapshot>(*trace);
        decoded->layer(Layer::transport) = std::move(packet.payload);
        decoded->layer(Layer::application) = segment.payload;

        Event event;
        event.type = EventType::decapsulate;
        event.source = id();
        event.interface = interfaceId;
        event.message = message;
        event.packet = decoded;
        engine.stage(std::move(event), {Layer::transport, Layer::application});
        engine.schedule(engine.time(), [this, &engine, message, decoded,
                                        text = std::move(application.text)]() mutable {
            chat_.push_back(message);
            engine.deliver(id(), message, std::move(text), std::move(decoded));
        });
    } catch (const ProtocolError& error) {
        engine.drop(id(), message, error.what(), interfaceId, std::move(trace));
    }
}

} // namespace netlab
