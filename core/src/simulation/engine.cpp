#include "netlab/simulation/engine.hpp"

#include "netlab/protocols/ethernet.hpp"
#include "netlab/protocols/physical.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace netlab {
namespace {

MacAddress interfaceMac(InterfaceId id) {
    std::array<std::uint8_t, 6> octets{0x02};
    std::uint64_t number = id + 1;
    for (std::size_t index = octets.size() - 1; index > 0; --index) {
        octets[index] = static_cast<std::uint8_t>(number & 0xffu);
        number >>= 8;
    }
    return {octets};
}

bool validProbability(double probability) {
    return std::isfinite(probability) && probability >= 0.0 && probability <= 1.0;
}

} // namespace

SimulationEngine::SimulationEngine(TopologyConfig config, std::uint32_t seed)
    : config_(std::move(config)), seed_(seed), random_(seed) {
    reset();
}

void SimulationEngine::makeDevicesAndInterfaces() {
    for (const auto& device : config_.devices) {
        const auto id = devices_.size();
        if (device.host) {
            devices_.push_back(std::make_unique<Host>(id, device.name, *device.host));
        } else {
            devices_.push_back(std::make_unique<Router>(id, device.name));
        }
    }

    std::set<IPv4Address> addresses;
    std::map<DeviceId, std::set<IPv4Network>> connected;
    for (const auto& config : config_.links) {
        if (config.first == config.second || config.first >= devices_.size() ||
            config.second >= devices_.size() || config.bitsPerSecond == 0 || config.mtu < 40 ||
            config.mtu > EthernetFrame::maximumDataSize || !validProbability(config.lossRate) ||
            !validProbability(config.corruptionRate)) {
            throw std::invalid_argument("invalid virtual link configuration");
        }
        const IPv4Network network(config.firstAddress, config.prefix);
        if (!network.contains(config.secondAddress)) {
            throw std::invalid_argument("link endpoints must share an IPv4 network");
        }
        const LinkId link = links_.size();
        const auto addInterface = [&](DeviceId device, IPv4Address address) {
            if (!addresses.insert(address).second || !connected[device].insert(network).second) {
                throw std::invalid_argument("duplicate IPv4 address or directly connected prefix");
            }
            const InterfaceId id = interfaces_.size();
            interfaces_.push_back(
                {id, device, link, address, network, interfaceMac(id), config.mtu});
            devices_.at(device)->attach(id);
            return id;
        };
        const auto first = addInterface(config.first, config.firstAddress);
        const auto secondInterface = addInterface(config.second, config.secondAddress);
        links_.push_back({link, {first, secondInterface}, config});
    }
    for (const auto& device : devices_) {
        if (device->routingTable() == nullptr && device->interfaces().size() != 1) {
            throw std::invalid_argument("a virtual host needs exactly one interface");
        }
    }
}

void SimulationEngine::reset() {
    queue_ = EventQueue{};
    history_.clear();
    messages_.clear();
    devices_.clear();
    interfaces_.clear();
    links_.clear();
    now_ = 0;
    nextMessage_ = 1;
    nextEvent_ = 1;
    random_.seed(seed_);
    makeDevicesAndInterfaces();
    for (auto& device : devices_) {
        device->start(*this);
    }
}

void SimulationEngine::schedule(Time when, std::function<void()> work) {
    if (when < now_) {
        throw std::logic_error("cannot schedule a virtual event in the past");
    }
    queue_.schedule(when, std::move(work));
}

bool SimulationEngine::step() {
    if (!queue_.nextTime()) {
        return false;
    }
    auto task = queue_.pop();
    now_ = task.time;
    task.action();
    return true;
}

std::size_t SimulationEngine::advance(Time until, std::size_t budget) {
    std::size_t steps = 0;
    while (steps < budget) {
        const auto next = nextTime();
        if (!next || *next > until) {
            break;
        }
        step();
        ++steps;
    }
    const auto next = nextTime();
    if ((!next || *next > until) && until > now_) {
        now_ = until;
    }
    return steps;
}

const NetworkInterface& SimulationEngine::peer(InterfaceId id) const {
    return interface(links_.at(interface(id).link).peer(id));
}

const Event* SimulationEngine::event(std::uint64_t id) const {
    if (history_.empty() || id < history_.front().id || id > history_.back().id) {
        return nullptr;
    }
    return &history_.at(static_cast<std::size_t>(id - history_.front().id));
}

std::uint64_t SimulationEngine::record(Event event) {
    event.id = nextEvent_++;
    event.time = now_;
    if (event.message != 0) {
        auto& message = messages_.at(event.message);
        if (event.type == EventType::delivered ||
            (message.status != MessageStatus::delivered && event.attempt == message.attempts)) {
            message.lastEvent = event.id;
        }
    }
    if (history_.size() == historyLimit) {
        history_.pop_front();
    }
    history_.push_back(std::move(event));
    return history_.back().id;
}

void SimulationEngine::stage(Event event, std::initializer_list<Layer> layers) {
    for (const auto layer : layers) {
        auto next = event;
        next.layer = layer;
        schedule(now_, [this, next = std::move(next)]() mutable { record(std::move(next)); });
    }
}

MessageId SimulationEngine::send(DeviceId source, DeviceId target, std::string text,
                                 std::uint8_t ttl) {
    auto* host = dynamic_cast<Host*>(devices_.at(source).get());
    const auto* destination = dynamic_cast<const Host*>(devices_.at(target).get());
    if (!host || !destination || source == target) {
        throw std::invalid_argument("select two different virtual hosts");
    }
    const auto ip = interface(destination->interfaces().front()).address;
    const auto id = nextMessage_++;
    messages_.emplace(id, MessageRecord{.id = id,
                                        .source = source,
                                        .target = target,
                                        .text = std::move(text),
                                        .received = {},
                                        .dropReason = {},
                                        .path = {}});
    schedule(now_, [this, host, ip, id, ttl] {
        auto& message = messages_.at(id);
        Event event;
        event.type = EventType::messageSend;
        event.source = message.source;
        event.target = message.target;
        event.message = id;
        event.detail = "Chat message submitted";
        record(std::move(event));
        host->send(*this, ip, id, message.text, ttl);
    });
    return id;
}

void SimulationEngine::setLink(LinkId id, bool up) {
    auto& link = links_.at(id);
    if (link.up == up) {
        return;
    }
    link.up = up;
    ++link.generation;
    link.busyUntil = {now_, now_};
    Event event;
    event.type = up ? EventType::linkUp : EventType::linkDown;
    event.source = interface(link.endpoints[0]).device;
    event.target = interface(link.endpoints[1]).device;
    event.link = id;
    event.detail = up ? "Link restored" : "Link disconnected";
    record(std::move(event));
    for (const auto id : link.endpoints) {
        auto& endpoint = interfaces_.at(id);
        endpoint.up = up;
        devices_.at(endpoint.device)->linkChanged(*this, endpoint);
    }
}

void SimulationEngine::drop(DeviceId device, const PacketTransit& transit, std::string reason,
                            std::optional<InterfaceId> port, Snapshot trace) {
    if (transit.message != 0) {
        auto& entry = messages_.at(transit.message);
        if (entry.status != MessageStatus::delivered && transit.attempt == entry.attempts) {
            entry.status = transit.attempt == 0 ? MessageStatus::dropped : MessageStatus::retrying;
            entry.dropReason = reason;
        }
    }
    Event event;
    event.type = EventType::drop;
    event.source = device;
    event.interface = port;
    if (port) {
        event.link = interface(*port).link;
    }
    event.message = transit.message;
    event.attempt = transit.attempt;
    event.detail = std::move(reason);
    event.packet = std::move(trace);
    record(std::move(event));
}

void SimulationEngine::deliver(DeviceId device, PacketTransit transit, std::string text,
                               Snapshot trace) {
    auto& entry = messages_.at(transit.message);
    entry.received = std::move(text);
    entry.status = MessageStatus::delivered;
    entry.dropReason.clear();
    entry.path = std::move(transit.path);
    Event event;
    event.type = EventType::delivered;
    event.source = entry.source;
    event.target = device;
    event.message = transit.message;
    event.attempt = transit.attempt;
    event.detail = "UTF-8 message recovered";
    event.layer = Layer::application;
    event.packet = std::move(trace);
    record(std::move(event));
}

void SimulationEngine::transmitIPv4(InterfaceId from, IPv4Address nextHop, const IPv4Packet& packet,
                                    PacketTransit transit, Bytes application, Snapshot before) {
    const auto& port = interface(from);
    const auto& destination = peer(from);
    auto& link = links_.at(port.link);
    const bool multicast = nextHop == RipResponse::multicast;
    if (!port.up || (!multicast && nextHop != destination.address) || packet.length() > port.mtu) {
        const char* reason = !port.up                     ? "Outgoing interface is down"
                             : packet.length() > port.mtu ? "IPv4 packet exceeds interface MTU"
                                                          : "Next hop is absent from the link";
        drop(port.device, transit, reason, from, std::move(before));
        return;
    }

    auto trace = std::make_shared<PacketSnapshot>();
    trace->kind = multicast ? PacketKind::rip : PacketKind::chat;
    if (!before) {
        trace->layer(Layer::transport) = packet.payload;
        trace->layer(Layer::application) = std::move(application);
    }
    trace->layer(Layer::network) = packet.serialize();
    const auto targetMac = multicast ? RipResponse::multicastMac : destination.mac;
    trace->layer(Layer::ethernet) =
        EthernetFrame{{targetMac, port.mac}, trace->layer(Layer::network)}.serialize();
    trace->layer(Layer::physical) = BitStream::fromFrame(trace->layer(Layer::ethernet)).bits;

    Event event;
    event.type = EventType::encapsulate;
    event.source = port.device;
    event.target = destination.device;
    event.interface = from;
    event.link = port.link;
    event.message = transit.message;
    event.attempt = transit.attempt;
    event.packet = trace;
    if (before) {
        auto forward = event;
        forward.type = EventType::forward;
        forward.layer = Layer::network;
        forward.before = std::move(before);
        forward.detail = "IPv4 forwarded with new TTL, checksum and Ethernet frame";
        record(std::move(forward));
    } else if (multicast) {
        auto rip = event;
        rip.type = EventType::ripSend;
        rip.layer = Layer::application;
        rip.detail = "RIPv2 Response advertised";
        record(std::move(rip));
        stage(event, {Layer::application, Layer::transport});
    } else {
        if (!trace->layer(Layer::application).empty()) {
            stage(event, {Layer::application});
        }
        stage(event, {Layer::transport});
    }
    stage(event, {Layer::network, Layer::ethernet, Layer::physical});

    const auto direction = link.direction(from);
    const Time departure = std::max(now_, link.busyUntil[direction]);
    link.busyUntil[direction] =
        departure + link.transmissionTime(trace->layer(Layer::physical).size());
    schedule(departure, [this, transfer = Transfer{from, destination.id, std::move(transit), trace,
                                                   link.generation}]() mutable {
        depart(std::move(transfer));
    });
}

void SimulationEngine::depart(Transfer transfer) {
    const auto& sending = interface(transfer.from);
    const auto& receiving = interface(transfer.to);
    const auto& link = links_.at(sending.link);
    if (!link.up || link.generation != transfer.generation) {
        drop(sending.device, transfer.transit, "Link changed before transmission", sending.id,
             transfer.trace);
        return;
    }

    Event event;
    event.type = EventType::frameTransmit;
    event.source = sending.device;
    event.target = receiving.device;
    event.interface = sending.id;
    event.link = sending.link;
    event.message = transfer.transit.message;
    event.attempt = transfer.transit.attempt;
    event.layer = Layer::physical;
    event.detail = "Bit stream entered the virtual link";
    event.packet = transfer.trace;
    record(std::move(event));

    const auto& bits = transfer.trace->layer(Layer::physical);
    const Time arrival = now_ + link.transmissionTime(bits.size()) + link.config.propagation;
    if (link.config.lossRate > 0 &&
        std::generate_canonical<double, 53>(random_) < link.config.lossRate) {
        schedule(arrival, [this, transfer = std::move(transfer)] {
            const auto& endpoint = interface(transfer.from);
            drop(endpoint.device, transfer.transit, "Frame lost on virtual link", endpoint.id,
                 transfer.trace);
        });
        return;
    }
    if (link.config.corruptionRate > 0 &&
        std::generate_canonical<double, 53>(random_) < link.config.corruptionRate) {
        auto corrupted = std::make_shared<PacketSnapshot>();
        corrupted->kind = transfer.trace->kind;
        auto& wire = corrupted->layer(Layer::physical);
        wire = bits;
        const auto bit = std::uniform_int_distribution<std::size_t>(BitStream::prefixBytes * 8,
                                                                    wire.size() - 1)(random_);
        wire[bit] ^= 1u;
        transfer.trace = std::move(corrupted);
    }
    schedule(arrival,
             [this, transfer = std::move(transfer)]() mutable { arrive(std::move(transfer)); });
}

void SimulationEngine::arrive(Transfer transfer) {
    const auto& port = interface(transfer.to);
    const auto& sending = interface(transfer.from);
    const auto& link = links_.at(port.link);
    if (!link.up || link.generation != transfer.generation) {
        drop(port.device, transfer.transit, "Link changed while the frame was in transit", port.id,
             transfer.trace);
        return;
    }

    auto trace = std::make_shared<PacketSnapshot>();
    trace->kind = transfer.trace->kind;
    trace->layer(Layer::physical) = transfer.trace->layer(Layer::physical);
    Event event;
    event.type = EventType::frameReceive;
    event.source = sending.device;
    event.target = port.device;
    event.interface = port.id;
    event.link = port.link;
    event.message = transfer.transit.message;
    event.attempt = transfer.transit.attempt;
    event.layer = Layer::physical;
    event.detail = "Bit stream reached the receiving interface";
    event.packet = trace;
    record(event);

    try {
        auto decoded = std::make_shared<PacketSnapshot>(*trace);
        decoded->layer(Layer::ethernet) = BitStream{trace->layer(Layer::physical)}.toFrame();
        const auto frame = EthernetFrame::deserialize(decoded->layer(Layer::ethernet));
        if (frame.header.etherType != EthernetHeader::ipv4 || frame.header.source != sending.mac ||
            (frame.header.destination != port.mac &&
             frame.header.destination != RipResponse::multicastMac)) {
            throw ProtocolError("Ethernet header does not match the receiving interface");
        }
        auto packet = IPv4Packet::deserialize(frame.data);
        if (frame.data.size() != std::max(packet.length(), EthernetFrame::minimumDataSize) ||
            packet.length() > port.mtu) {
            throw ProtocolError("IPv4 length and Ethernet padding do not match the interface");
        }
        const bool ripGroup = packet.header.destination == RipResponse::multicast;
        if (ripGroup != (frame.header.destination == RipResponse::multicastMac)) {
            throw ProtocolError("IPv4 and Ethernet multicast destinations do not match");
        }
        decoded->layer(Layer::network)
            .assign(frame.data.begin(), frame.data.begin() + packet.length());
        if (transfer.transit.message != 0) {
            transfer.transit.path.push_back(port.link);
            auto& entry = messages_.at(transfer.transit.message);
            if (entry.status != MessageStatus::delivered &&
                entry.attempts == transfer.transit.attempt) {
                entry.path = transfer.transit.path;
            }
        }
        event.type = EventType::decapsulate;
        event.source = port.device;
        event.target = std::nullopt;
        event.detail.clear();
        event.packet = decoded;
        stage(std::move(event), {Layer::physical, Layer::ethernet, Layer::network});
        schedule(now_, [this, id = port.id, transit = std::move(transfer.transit),
                        packet = std::move(packet), decoded = std::move(decoded)]() mutable {
            devices_.at(interface(id).device)
                ->receive(*this, id, std::move(packet), std::move(transit), std::move(decoded));
        });
    } catch (const ProtocolError& error) {
        drop(port.device, transfer.transit, error.what(), port.id, std::move(trace));
    }
}

} // namespace netlab
