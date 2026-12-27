#include "netlab/protocols/application.hpp"
#include "netlab/protocols/ethernet.hpp"
#include "netlab/protocols/ipv4.hpp"
#include "netlab/protocols/physical.hpp"
#include "netlab/protocols/tcp.hpp"
#include "netlab/protocols/udp.hpp"
#include "netlab/utils/checksum.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <utility>

using namespace netlab;

namespace {

constexpr IPv4Address h1{0xc0a80102};
constexpr IPv4Address h2{0xc0a80202};
constexpr IPv4Address ripGroup{0xe0000009};

TCPSegment segmentFor(Bytes payload) {
    return {
        {.sourcePort = 49152, .destinationPort = 8080, .sequence = 1000, .acknowledgment = 2000},
        std::move(payload)};
}

IPv4Packet packetFor(Bytes payload) {
    return {{.identification = 1, .protocol = TCPHeader::protocol, .source = h1, .destination = h2},
            std::move(payload)};
}

EthernetFrame frameFor(Bytes payload) {
    return {{.destination = {{0x00, 0x11, 0x22, 0x33, 0x44, 0x55}},
             .source = {{0x02, 0x00, 0x00, 0x00, 0x00, 0x01}}},
            std::move(payload)};
}

} // namespace

TEST_CASE("Addresses and multibyte fields use network byte order") {
    Bytes bytes;
    append16(bytes, 0x1234);
    append32(bytes, 0x56789abc);
    REQUIRE(bytes == Bytes{0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc});

    ByteReader reader(bytes);
    CHECK(reader.u16() == 0x1234);
    CHECK(reader.u32() == 0x56789abc);
    REQUIRE_THROWS_AS(reader.u16(), ProtocolError);
    CHECK(IPv4Address::parse("192.168.1.2") == h1);
    CHECK(h1.toString() == "192.168.1.2");
    CHECK(IPv4Network(h1, 24).toString() == "192.168.1.0/24");
    CHECK(IPv4Network(h1, 0).contains(h2));
    CHECK_FALSE(IPv4Network(h1, 24).contains(h2));
    CHECK_THROWS_AS(IPv4Address::parse("192.168.1.256"), ProtocolError);
    CHECK_THROWS_AS(IPv4Address::parse("192.168.1."), ProtocolError);
    CHECK_THROWS_AS(IPv4Network::fromMask(h1, {0xff00ff00}), ProtocolError);
}

TEST_CASE("Checksums match independent reference vectors") {
    // RFC 1071 section 3 and the standard CRC-32/ISO-HDLC check input.
    CHECK(internetChecksum(Bytes{0x00, 0x01, 0xf2, 0x03, 0xf4, 0xf5, 0xf6, 0xf7}) == 0x220d);
    CHECK(ethernetCrc32(Bytes{'1', '2', '3', '4', '5', '6', '7', '8', '9'}) == 0xcbf43926);

    // Independently calculated with Python struct, one's-complement arithmetic and zlib.
    const auto tcp = segmentFor(Bytes{'h', 'e', 'l', 'l', 'o'}).serialize(h1, h2);
    CHECK(tcp[16] == 0xfc);
    CHECK(tcp[17] == 0x57);
    const auto ip = packetFor(tcp).serialize();
    CHECK(ip[10] == 0xb6);
    CHECK(ip[11] == 0x75);
    const auto udp = UDPDatagram{520, 520, {'R', 'I', 'P'}}.serialize(h1, ripGroup);
    CHECK(udp[6] == 0xb7);
    CHECK(udp[7] == 0xca);
    const auto frame = frameFor({1, 2, 3, 4}).serialize();
    REQUIRE(frame.size() == 64);
    CHECK(Bytes(frame.end() - 4, frame.end()) == Bytes{0x90, 0x56, 0x0c, 0x7b});
}

TEST_CASE("Five layers restore the original UTF-8 text") {
    const ApplicationMessage message{"您好，CQUer"};
    const auto application = message.serialize();
    REQUIRE(application.size() == 14);
    const auto segment = segmentFor(application).serialize(h1, h2);
    REQUIRE(segment.size() == 34);
    const auto packet = packetFor(segment).serialize();
    REQUIRE(packet.size() == 54);
    const auto frame = frameFor(packet).serialize();
    REQUIRE(frame.size() == 72);
    const auto signal = BitStream::fromFrame(frame);
    REQUIRE(signal.bits.size() == 640);
    CHECK(Bytes(signal.bits.begin(), signal.bits.begin() + 8) == Bytes{1, 0, 1, 0, 1, 0, 1, 0});

    const auto ethernet = EthernetFrame::deserialize(signal.toFrame());
    const auto ip = IPv4Packet::deserialize(ethernet.data);
    const auto tcp = TCPSegment::deserialize(ip.payload, ip.header.source, ip.header.destination);
    CHECK(tcp.header.sequence == 1000);
    CHECK(tcp.header.acknowledgment == 2000);
    CHECK(ApplicationMessage::deserialize(tcp.payload).text == message.text);
    CHECK(ApplicationMessage::deserialize(ApplicationMessage{"🧪 network"}.serialize()).text ==
          "🧪 network");
}

TEST_CASE("Ethernet padding is distinct from the IPv4 and UDP payloads") {
    const UDPDatagram udp{520, 520, {'R', 'I', 'P'}};
    IPv4Packet ip{
        {.ttl = 1, .protocol = UDPDatagram::protocol, .source = h1, .destination = ripGroup},
        udp.serialize(h1, ripGroup)};
    const auto ethernet = EthernetFrame::deserialize(frameFor(ip.serialize()).serialize());
    REQUIRE(ethernet.data.size() == 46);
    const auto packet = IPv4Packet::deserialize(ethernet.data);
    CHECK(packet.length() == 31);
    CHECK(std::ranges::all_of(ByteView(ethernet.data).subspan(packet.length()),
                              [](auto byte) { return byte == 0; }));
    CHECK(UDPDatagram::deserialize(packet.payload, h1, ripGroup).payload == udp.payload);
}

TEST_CASE("Invalid lengths, encodings and checksums are rejected") {
    CHECK_THROWS_AS(ApplicationMessage::deserialize(Bytes{0xc0, 0x80}), ProtocolError);
    CHECK_THROWS_AS(ApplicationMessage::deserialize(Bytes{0xed, 0xa0, 0x80}), ProtocolError);
    CHECK_THROWS_AS(ApplicationMessage::deserialize(Bytes{0xf0, 0x9f}), ProtocolError);
    auto tcp = segmentFor({1, 2, 3}).serialize(h1, h2);
    CHECK_THROWS_AS(TCPSegment::deserialize(ByteView(tcp).first(19), h1, h2), ProtocolError);
    CHECK_THROWS_AS(TCPSegment::deserialize(tcp, h2, h2), ProtocolError);
    tcp.back() ^= 1;
    CHECK_THROWS_AS(TCPSegment::deserialize(tcp, h1, h2), ProtocolError);

    auto udp = UDPDatagram{520, 520, {1, 2, 3}}.serialize(h1, ripGroup);
    udp.back() ^= 1;
    CHECK_THROWS_AS(UDPDatagram::deserialize(udp, h1, ripGroup), ProtocolError);
    udp.pop_back();
    CHECK_THROWS_AS(UDPDatagram::deserialize(udp, h1, ripGroup), ProtocolError);

    auto ip = packetFor(Bytes{1, 2, 3}).serialize();
    CHECK_THROWS_AS(IPv4Packet::deserialize(ByteView(ip).first(22)), ProtocolError);
    ip[8] ^= 1;
    CHECK_THROWS_AS(IPv4Packet::deserialize(ip), ProtocolError);
    auto ethernet = frameFor(ip).serialize();
    ethernet[15] ^= 1;
    CHECK_THROWS_AS(EthernetFrame::deserialize(ethernet), ProtocolError);
    CHECK_THROWS_AS(EthernetFrame::deserialize(ByteView(ethernet).first(63)), ProtocolError);
    CHECK_THROWS_AS(frameFor(Bytes(1501)).serialize(), ProtocolError);

    auto signal = BitStream::fromFrame(ethernet);
    signal.bits[0] ^= 1;
    CHECK_THROWS_AS(signal.toFrame(), ProtocolError);
    signal.bits.pop_back();
    CHECK_THROWS_AS(signal.toFrame(), ProtocolError);
}
