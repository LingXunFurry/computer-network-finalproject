#include "netlab/protocols/tcp.hpp"
#include "netlab/utils/checksum.hpp"

namespace netlab {
namespace {

void validateHeader(const TCPHeader& header) {
    if (header.dataOffset != 5 || header.reserved != 0) {
        throw ProtocolError("TCP data offset or reserved bits are unsupported");
    }
}

} // namespace

Bytes TCPSegment::serialize(IPv4Address source, IPv4Address destination) const {
    validateHeader(header);
    if (payload.size() > 65535 - TCPHeader::size) {
        throw ProtocolError("TCP segment is too large");
    }
    Bytes bytes;
    bytes.reserve(TCPHeader::size + payload.size());
    append16(bytes, header.sourcePort);
    append16(bytes, header.destinationPort);
    append32(bytes, header.sequence);
    append32(bytes, header.acknowledgment);
    bytes.push_back(static_cast<std::uint8_t>((header.dataOffset << 4) | header.reserved));
    bytes.push_back(header.flags);
    append16(bytes, header.window);
    append16(bytes, 0);
    append16(bytes, header.urgentPointer);
    append(bytes, payload);
    store16(bytes, 16, transportChecksum(bytes, source, destination, TCPHeader::protocol));
    return bytes;
}

TCPSegment TCPSegment::deserialize(ByteView bytes, IPv4Address source, IPv4Address destination) {
    ByteReader reader(bytes);
    TCPHeader header;
    header.sourcePort = reader.u16();
    header.destinationPort = reader.u16();
    header.sequence = reader.u32();
    header.acknowledgment = reader.u32();
    const auto offsetAndReserved = reader.u8();
    header.dataOffset = offsetAndReserved >> 4;
    header.reserved = offsetAndReserved & 0xf;
    header.flags = reader.u8();
    header.window = reader.u16();
    header.checksum = reader.u16();
    header.urgentPointer = reader.u16();
    validateHeader(header);
    if (transportChecksum(bytes, source, destination, TCPHeader::protocol) != 0) {
        throw ProtocolError("TCP checksum mismatch");
    }
    const auto payload = reader.remaining();
    return {header, Bytes(payload.begin(), payload.end())};
}

} // namespace netlab
