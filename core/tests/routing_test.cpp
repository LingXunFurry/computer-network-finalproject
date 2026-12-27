#include "netlab/routing/rip.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace netlab;

namespace {

const IPv4Network remote{IPv4Address::parse("192.168.2.0"), 24};
const IPv4Address first{IPv4Address::parse("10.0.1.2")};
const IPv4Address alternate{IPv4Address::parse("10.0.2.2")};

std::array<RipEntry, 1> advertisement(std::uint8_t metric) {
    return {{{remote, metric, 0, {}}}};
}

} // namespace

TEST_CASE("RIPv2 wire entries use masks and metrics with fixed widths") {
    const auto entries = advertisement(3);
    const RipResponse response{{entries.front()}};
    const auto wire = response.serialize();
    CHECK(wire ==
          Bytes{2, 2, 0, 0, 0, 2, 0, 0, 192, 168, 2, 0, 255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 3});
    const auto decoded = RipResponse::deserialize(wire);
    REQUIRE(decoded.entries.size() == 1);
    CHECK(decoded.entries[0].network == remote);
    CHECK(decoded.entries[0].metric == 3);
    CHECK_THROWS_AS(RipResponse::deserialize(ByteView(wire).first(23)), ProtocolError);
    auto bad = wire;
    bad.back() = 17;
    CHECK_THROWS_AS(RipResponse::deserialize(bad), ProtocolError);
    bad.back() = 3;
    bad[13] = 0;
    CHECK_THROWS_AS(RipResponse::deserialize(bad), ProtocolError);
}

TEST_CASE("Lookup uses longest matching valid prefix") {
    RoutingTable table;
    const auto address = IPv4Address::parse("192.168.2.2");
    table.set({IPv4Network({}, 0), first, 0, 1, RouteSource::rip, 0});
    table.set({remote, alternate, 1, 3, RouteSource::rip, 0});
    table.set({IPv4Network(address, 32), first, 0, 16, RouteSource::rip, 0});
    REQUIRE(table.longestMatch(address) != nullptr);
    CHECK(table.longestMatch(address)->interface == 1);
    CHECK(table.longestMatch(IPv4Address::parse("192.168.3.2"))->interface == 0);
}

TEST_CASE("RIP keeps an incumbent on equal metric in both arrival orders") {
    for (const auto firstInterface : {InterfaceId{0}, InterfaceId{1}}) {
        const auto laterInterface = 1 - firstInterface;
        const std::array peers{first, alternate};
        RIPProtocol rip;
        rip.receive(firstInterface, peers[firstInterface], advertisement(2), 0);
        CHECK(rip.receive(laterInterface, peers[laterInterface], advertisement(2), 1).empty());
        REQUIRE(rip.table().find(remote) != nullptr);
        CHECK(rip.table().find(remote)->interface == firstInterface);

        rip.receive(firstInterface, peers[firstInterface], advertisement(4), 2);
        CHECK(rip.table().find(remote)->interface == laterInterface);
        rip.receive(firstInterface, peers[firstInterface], advertisement(2), 3);
        CHECK(rip.table().find(remote)->interface == laterInterface);
        rip.receive(firstInterface, peers[firstInterface], advertisement(1), 4);
        CHECK(rip.table().find(remote)->interface == firstInterface);
        rip.receive(firstInterface, peers[firstInterface], advertisement(16), 5);
        CHECK(rip.table().find(remote)->interface == laterInterface);
    }
}

TEST_CASE("RIP handles local link changes, poison reverse and timers") {
    RIPProtocol rip;
    const IPv4Network local{first, 30};
    rip.setInterface(0, local, true, 0);
    CHECK(rip.table().find(local)->source == RouteSource::direct);
    rip.receive(0, first, advertisement(14), 0);
    REQUIRE(rip.table().find(remote) != nullptr);
    CHECK(rip.table().find(remote)->metric == 15);
    const auto metricOn = [&](InterfaceId interface) {
        const auto entries = rip.advertise(interface);
        return std::ranges::find(entries, remote, &RipEntry::network)->metric;
    };
    CHECK(metricOn(0) == 16);
    CHECK(metricOn(1) == 15);

    rip.setInterface(0, local, false, 10);
    CHECK_FALSE(rip.table().find(remote)->valid());
    CHECK_FALSE(rip.table().find(local)->valid());
    CHECK(rip.expire(10 + RIPProtocol::garbagePeriod - 1).empty());
    rip.expire(10 + RIPProtocol::garbagePeriod);
    CHECK(rip.table().entries().empty());

    const Time start = 300 * second;
    rip.setInterface(0, local, true, start);
    rip.receive(0, first, advertisement(15), start);
    CHECK(rip.table().find(remote) == nullptr);
    rip.receive(0, first, advertisement(2), start);
    rip.receive(0, first, advertisement(2), start + second);
    CHECK(rip.nextDeadline() == start + second + RIPProtocol::routeTimeout);
    CHECK(rip.expire(start + RIPProtocol::routeTimeout).empty());
    rip.expire(start + second + RIPProtocol::routeTimeout);
    CHECK_FALSE(rip.table().find(remote)->valid());
    CHECK(rip.table().find(local)->valid());
}
