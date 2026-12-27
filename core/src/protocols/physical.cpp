#include "netlab/protocols/physical.hpp"

#include <algorithm>
#include <array>

namespace netlab {
namespace {

constexpr std::array<std::uint8_t, BitStream::prefixBytes> prefix{0x55, 0x55, 0x55, 0x55,
                                                                  0x55, 0x55, 0x55, 0xd5};

void writeOctet(Bytes& bits, std::uint8_t byte) {
    for (unsigned shift = 0; shift < 8; ++shift) {
        bits.push_back(static_cast<std::uint8_t>((byte >> shift) & 1u));
    }
}

} // namespace

BitStream BitStream::fromFrame(ByteView frame) {
    BitStream stream;
    stream.bits.reserve((prefix.size() + frame.size()) * 8);
    for (const auto byte : prefix) {
        writeOctet(stream.bits, byte);
    }
    for (const auto byte : frame) {
        writeOctet(stream.bits, byte);
    }
    return stream;
}

Bytes BitStream::toFrame() const {
    if (bits.size() % 8 != 0 || bits.size() < prefix.size() * 8) {
        throw ProtocolError("invalid physical bit stream length");
    }
    Bytes octets(bits.size() / 8);
    for (std::size_t index = 0; index < bits.size(); ++index) {
        if (bits[index] > 1) {
            throw ProtocolError("invalid physical bit value");
        }
        octets[index / 8] |= static_cast<std::uint8_t>(bits[index] << (index % 8));
    }
    if (!std::equal(prefix.begin(), prefix.end(), octets.begin())) {
        throw ProtocolError("invalid Ethernet preamble or start delimiter");
    }
    octets.erase(octets.begin(), octets.begin() + prefix.size());
    return octets;
}

} // namespace netlab
