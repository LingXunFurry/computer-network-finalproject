#include "netlab/utils/checksum.hpp"

#include <limits>

namespace netlab {

std::uint16_t internetChecksum(ByteView bytes) {
    std::uint32_t sum = 0;
    for (std::size_t index = 0; index < bytes.size(); index += 2) {
        sum += static_cast<std::uint32_t>(bytes[index]) << 8;
        if (index + 1 < bytes.size()) {
            sum += bytes[index + 1];
        }
        sum = (sum & 0xffffu) + (sum >> 16);
    }
    return static_cast<std::uint16_t>(~sum);
}

std::uint16_t transportChecksum(ByteView bytes, IPv4Address source, IPv4Address destination,
                                std::uint8_t protocol) {
    if (bytes.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw ProtocolError("transport data exceeds the IPv4 pseudo-header length field");
    }
    Bytes checksumInput;
    checksumInput.reserve(12 + bytes.size());
    append32(checksumInput, source.value);
    append32(checksumInput, destination.value);
    checksumInput.push_back(0);
    checksumInput.push_back(protocol);
    append16(checksumInput, static_cast<std::uint16_t>(bytes.size()));
    append(checksumInput, bytes);
    return internetChecksum(checksumInput);
}

std::uint32_t ethernetCrc32(ByteView bytes) {
    std::uint32_t crc = 0xffffffffu;
    for (const auto byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) != 0 ? 0xedb88320u : 0u);
        }
    }
    return ~crc;
}

} // namespace netlab
