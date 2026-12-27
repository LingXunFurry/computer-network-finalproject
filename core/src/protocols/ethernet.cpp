#include "netlab/protocols/ethernet.hpp"
#include "netlab/utils/checksum.hpp"

#include <algorithm>

namespace netlab {

Bytes EthernetFrame::serialize() const {
    if (data.size() > maximumDataSize || header.etherType < 0x0600) {
        throw ProtocolError("invalid Ethernet II frame data length or EtherType");
    }
    Bytes bytes;
    bytes.reserve(EthernetHeader::size + std::max(data.size(), minimumDataSize) + fcsSize);
    append(bytes, header.destination.octets);
    append(bytes, header.source.octets);
    append16(bytes, header.etherType);
    append(bytes, data);
    bytes.resize(EthernetHeader::size + std::max(data.size(), minimumDataSize), 0);
    const auto checksum = ethernetCrc32(bytes);
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(checksum >> shift));
    }
    return bytes;
}

EthernetFrame EthernetFrame::deserialize(ByteView bytes) {
    if (bytes.size() < EthernetHeader::size + minimumDataSize + fcsSize ||
        bytes.size() > EthernetHeader::size + maximumDataSize + fcsSize) {
        throw ProtocolError("invalid Ethernet frame length");
    }
    const auto macData = bytes.first(bytes.size() - fcsSize);
    ByteReader reader(macData);
    EthernetFrame frame;
    std::ranges::copy(reader.take(6), frame.header.destination.octets.begin());
    std::ranges::copy(reader.take(6), frame.header.source.octets.begin());
    frame.header.etherType = reader.u16();
    if (frame.header.etherType < 0x0600) {
        throw ProtocolError("expected Ethernet II EtherType");
    }
    const auto trailer = bytes.last(fcsSize);
    for (unsigned index = 0; index < fcsSize; ++index) {
        frame.fcs |= static_cast<std::uint32_t>(trailer[index]) << (index * 8);
    }
    if (ethernetCrc32(macData) != frame.fcs) {
        throw ProtocolError("Ethernet FCS mismatch");
    }
    const auto data = reader.remaining();
    frame.data.assign(data.begin(), data.end());
    return frame;
}

} // namespace netlab
