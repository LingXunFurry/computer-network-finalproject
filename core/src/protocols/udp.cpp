#include "netlab/protocols/udp.hpp"
#include "netlab/utils/checksum.hpp"

namespace netlab {

Bytes UDPDatagram::serialize(IPv4Address source, IPv4Address destination) const {
    if (payload.size() > 65535 - headerSize) {
        throw ProtocolError("UDP datagram is too large");
    }
    Bytes bytes;
    bytes.reserve(headerSize + payload.size());
    append16(bytes, sourcePort);
    append16(bytes, destinationPort);
    append16(bytes, static_cast<std::uint16_t>(headerSize + payload.size()));
    append16(bytes, 0);
    append(bytes, payload);
    const auto computed = transportChecksum(bytes, source, destination, protocol);
    store16(bytes, 6, computed == 0 ? 0xffff : computed);
    return bytes;
}

UDPDatagram UDPDatagram::deserialize(ByteView bytes, IPv4Address source, IPv4Address destination) {
    ByteReader reader(bytes);
    UDPDatagram datagram;
    datagram.sourcePort = reader.u16();
    datagram.destinationPort = reader.u16();
    const auto length = reader.u16();
    datagram.checksum = reader.u16();
    if (length != bytes.size()) {
        throw ProtocolError("UDP length does not match the IP payload");
    }
    if (datagram.checksum != 0 && transportChecksum(bytes, source, destination, protocol) != 0) {
        throw ProtocolError("UDP checksum mismatch");
    }
    const auto payload = reader.remaining();
    datagram.payload.assign(payload.begin(), payload.end());
    return datagram;
}

} // namespace netlab
