#include "netlab/routing/rip_packet.hpp"

namespace netlab {
namespace {

constexpr std::size_t entrySize = 20;
constexpr std::size_t headerSize = 4;

std::uint8_t readMetric(std::uint32_t metric) {
    if (metric < 1 || metric > 16) {
        throw ProtocolError("RIPv2 metric must be in the range 1–16");
    }
    return static_cast<std::uint8_t>(metric);
}

} // namespace

Bytes RipResponse::serialize() const {
    if (entries.empty() || entries.size() > maxEntries) {
        throw ProtocolError("invalid RIPv2 response entry count");
    }
    Bytes bytes{2, 2, 0, 0};
    bytes.reserve(headerSize + entries.size() * entrySize);
    for (const auto& entry : entries) {
        append16(bytes, 2);
        append16(bytes, entry.routeTag);
        append32(bytes, entry.network.address().value);
        append32(bytes, entry.network.mask().value);
        append32(bytes, entry.nextHop.value);
        append32(bytes, readMetric(entry.metric));
    }
    return bytes;
}

RipResponse RipResponse::deserialize(ByteView bytes) {
    ByteReader reader(bytes);
    const auto command = reader.u8();
    const auto version = reader.u8();
    const auto reserved = reader.u16();
    if (command != 2 || version != 2 || reserved != 0) {
        throw ProtocolError("expected an RIPv2 response");
    }
    const auto size = reader.remaining().size();
    if (size == 0 || size % entrySize != 0 || size / entrySize > maxEntries) {
        throw ProtocolError("invalid RIPv2 response size");
    }

    RipResponse response;
    while (!reader.remaining().empty()) {
        const auto family = reader.u16();
        const auto tag = reader.u16();
        const IPv4Address address{reader.u32()};
        const IPv4Address mask{reader.u32()};
        const IPv4Address nextHop{reader.u32()};
        const auto metric = readMetric(reader.u32());
        if (family != 2) {
            throw ProtocolError("unsupported RIPv2 address family");
        }
        const auto network = IPv4Network::fromMask(address, mask);
        if (address != network.address()) {
            throw ProtocolError("RIPv2 destination contains host bits");
        }
        response.entries.push_back({network, metric, tag, nextHop});
    }
    return response;
}

} // namespace netlab
