#include "netlab/protocols/ipv4.hpp"
#include "netlab/utils/checksum.hpp"

namespace netlab {
namespace {

void validateHeader(const IPv4Header& header) {
    if (header.version != 4 || header.ihl != 5) {
        throw ProtocolError("IPv4 version or header length is unsupported");
    }
    if (header.flags > 2 || (header.flags & 1u) != 0 || header.fragmentOffset != 0) {
        throw ProtocolError("IPv4 fragmented packet or invalid flags");
    }
    if (header.dscp > 63 || header.ecn > 3) {
        throw ProtocolError("invalid IPv4 DSCP or ECN value");
    }
}

} // namespace

Bytes IPv4Packet::serialize() const {
    validateHeader(header);
    if (length() > 65535) {
        throw ProtocolError("IPv4 packet is too large");
    }
    Bytes bytes;
    bytes.reserve(length());
    bytes.push_back(static_cast<std::uint8_t>((header.version << 4) | header.ihl));
    bytes.push_back(static_cast<std::uint8_t>((header.dscp << 2) | header.ecn));
    append16(bytes, static_cast<std::uint16_t>(length()));
    append16(bytes, header.identification);
    append16(bytes, static_cast<std::uint16_t>((header.flags << 13) | header.fragmentOffset));
    bytes.push_back(header.ttl);
    bytes.push_back(header.protocol);
    append16(bytes, 0);
    append32(bytes, header.source.value);
    append32(bytes, header.destination.value);
    store16(bytes, 10, internetChecksum(bytes));
    append(bytes, payload);
    return bytes;
}

IPv4Packet IPv4Packet::deserialize(ByteView bytes) {
    ByteReader reader(bytes);
    IPv4Header header;
    const auto versionAndIhl = reader.u8();
    header.version = versionAndIhl >> 4;
    header.ihl = versionAndIhl & 0xf;
    const auto service = reader.u8();
    header.dscp = service >> 2;
    header.ecn = service & 3;
    const auto totalLength = reader.u16();
    header.identification = reader.u16();
    const auto fragment = reader.u16();
    header.flags = static_cast<std::uint8_t>(fragment >> 13);
    header.fragmentOffset = fragment & 0x1fffu;
    header.ttl = reader.u8();
    header.protocol = reader.u8();
    header.checksum = reader.u16();
    header.source = {reader.u32()};
    header.destination = {reader.u32()};
    validateHeader(header);
    if (totalLength < IPv4Header::size || totalLength > bytes.size()) {
        throw ProtocolError("invalid IPv4 total length");
    }
    if (internetChecksum(bytes.first(IPv4Header::size)) != 0) {
        throw ProtocolError("IPv4 header checksum mismatch");
    }
    const auto payload = reader.take(totalLength - IPv4Header::size);
    return {header, Bytes(payload.begin(), payload.end())};
}

} // namespace netlab
