#pragma once

#include "netlab/routing/routing_table.hpp"
#include "netlab/utils/bytes.hpp"

#include <array>
#include <memory>

namespace netlab {

enum class Layer : std::size_t { application, transport, network, ethernet, physical };
enum class PacketKind { chat, rip };
enum class EventType {
    messageSend,
    encapsulate,
    frameTransmit,
    frameReceive,
    decapsulate,
    routeLookup,
    forward,
    drop,
    ripSend,
    ripReceive,
    routesChanged,
    linkDown,
    linkUp,
    delivered,
    tcpRetransmit,
    tcpAck
};

std::string_view eventName(EventType type);
std::string_view layerName(Layer layer);

struct PacketSnapshot {
    PacketKind kind{PacketKind::chat};
    std::array<Bytes, 5> data;

    Bytes& layer(Layer value) { return data.at(static_cast<std::size_t>(value)); }
    const Bytes& layer(Layer value) const { return data.at(static_cast<std::size_t>(value)); }
};

using Snapshot = std::shared_ptr<const PacketSnapshot>;

struct PacketTransit {
    MessageId message{};
    std::uint32_t attempt{};
    std::vector<LinkId> path;
};

struct Event {
    std::uint64_t id{};
    Time time{};
    EventType type{};
    std::optional<DeviceId> source;
    std::optional<DeviceId> target;
    std::optional<InterfaceId> interface;
    std::optional<LinkId> link;
    MessageId message{};
    std::uint32_t attempt{};
    std::optional<Layer> layer;
    std::string detail;
    Snapshot packet;
    Snapshot before;
    std::vector<Route> routes;
    std::vector<RouteChange> changes;
};

enum class MessageStatus { queued, inFlight, delivered, dropped, retrying };

struct MessageRecord {
    MessageId id;
    DeviceId source;
    DeviceId target;
    std::string text;
    MessageStatus status{MessageStatus::queued};
    std::string received;
    std::string dropReason;
    std::vector<LinkId> path;
    std::uint64_t lastEvent{};
    std::uint32_t attempts{};
};

} // namespace netlab
