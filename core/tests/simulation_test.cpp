#include "netlab/protocols/ethernet.hpp"
#include "netlab/protocols/tcp.hpp"
#include "netlab/simulation/engine.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <queue>

using namespace netlab;

namespace {

DeviceId deviceNamed(const SimulationEngine& engine, const std::string& name) {
    const auto found = std::ranges::find_if(
        engine.devices(), [&](const auto& device) { return device->name() == name; });
    REQUIRE(found != engine.devices().end());
    return (*found)->id();
}

const MessageRecord& finish(SimulationEngine& engine, MessageId message) {
    for (std::size_t step = 0; step < 4000; ++step) {
        const auto& entry = engine.messages().at(message);
        if (entry.status == MessageStatus::delivered || entry.status == MessageStatus::dropped) {
            return entry;
        }
        REQUIRE(engine.step());
    }
    FAIL("Message did not finish within the event budget");
    return engine.messages().at(message);
}

std::size_t minimumHops(const SimulationEngine& engine, DeviceId source, DeviceId target) {
    std::queue<std::pair<DeviceId, std::size_t>> pending;
    std::vector<bool> visited(engine.devices().size());
    pending.emplace(source, 0);
    visited.at(source) = true;
    while (!pending.empty()) {
        const auto [device, hops] = pending.front();
        pending.pop();
        if (device == target) {
            return hops;
        }
        for (const auto id : engine.devices().at(device)->interfaces()) {
            const auto neighbor = engine.peer(id).device;
            if (engine.interface(id).up && !visited.at(neighbor)) {
                pending.emplace(neighbor, hops + 1);
                visited.at(neighbor) = true;
            }
        }
    }
    FAIL("Target is disconnected");
    return 0;
}

TopologyConfig directTopology() {
    const auto ip = IPv4Address::parse;
    return {{{"Host 1", HostConfig{{}, 49152, 8080, 1000, 2000}},
             {"Host 2", HostConfig{{}, 8080, 49152, 2000, 1000}}},
            {{0, 1, ip("192.168.1.2"), ip("192.168.1.3"), 24}}};
}

} // namespace

TEST_CASE("Direct hosts exchange data and sequence and acknowledgment follow UTF-8 byte counts") {
    SimulationEngine engine(directTopology());
    const auto first = engine.send(0, 1, "您好，CQUer");
    CHECK(finish(engine, first).received == "您好，CQUer");
    const auto secondMessage = engine.send(0, 1, "next");
    CHECK(finish(engine, secondMessage).received == "next");
    const auto reply = engine.send(1, 0, "收到");
    CHECK(finish(engine, reply).received == "收到");
    const auto trace = engine.event(engine.messages().at(reply).lastEvent)->packet;
    const auto packet = IPv4Packet::deserialize(trace->layer(Layer::network));
    const auto tcp =
        TCPSegment::deserialize(packet.payload, packet.header.source, packet.header.destination);
    CHECK(tcp.header.sequence == 2000);
    CHECK(tcp.header.acknowledgment == 1018);
    CHECK(engine.messages().at(first).path == std::vector<LinkId>{0});
}

TEST_CASE("RIP selects a shortest course path and recomputes after a break on the actual path") {
    SimulationEngine engine;
    const auto h1 = deviceNamed(engine, "H1");
    const auto h2 = deviceNamed(engine, "H2");
    const auto a = deviceNamed(engine, "A");
    const auto& table = *engine.devices().at(a)->routingTable();
    CHECK(table.entries().size() == 3);
    CHECK(engine.advance(8 * second, 10000) < 10000);

    const auto message = engine.send(h1, h2, "您好，CQUer");
    const auto& delivered = finish(engine, message);
    REQUIRE(delivered.status == MessageStatus::delivered);
    CHECK(delivered.received == "您好，CQUer");
    CHECK(delivered.path.size() == minimumHops(engine, h1, h2));
    CHECK(delivered.path.size() == 4);

    std::uint8_t ttl = 64;
    for (const auto& event : engine.history()) {
        if (event.type != EventType::forward || event.message != message) {
            continue;
        }
        REQUIRE(event.before);
        REQUIRE(event.packet);
        const auto before = IPv4Packet::deserialize(event.before->layer(Layer::network));
        const auto after = IPv4Packet::deserialize(event.packet->layer(Layer::network));
        CHECK(before.header.ttl == ttl);
        CHECK(after.header.ttl == --ttl);
        CHECK(before.header.source == after.header.source);
        CHECK(before.header.destination == after.header.destination);
        CHECK(before.header.checksum != after.header.checksum);
        CHECK(before.payload == after.payload);
        const auto firstFrame = EthernetFrame::deserialize(event.before->layer(Layer::ethernet));
        const auto newFrame = EthernetFrame::deserialize(event.packet->layer(Layer::ethernet));
        CHECK(firstFrame.header.source != newFrame.header.source);
        CHECK(firstFrame.header.destination != newFrame.header.destination);
        CHECK(firstFrame.fcs != newFrame.fcs);
    }
    CHECK(ttl == 61);

    const auto back = engine.send(h2, h1, "收到");
    CHECK(finish(engine, back).received == "收到");
    const auto onPath = std::ranges::find_if(delivered.path, [&](LinkId id) {
        const auto& cfg = engine.links().at(id).config;
        return engine.devices().at(cfg.first)->routingTable() != nullptr &&
               engine.devices().at(cfg.second)->routingTable() != nullptr;
    });
    REQUIRE(onPath != delivered.path.end());
    engine.setLink(*onPath, false);
    engine.advance(engine.time() + 8 * second, 10000);
    const auto rerouted = engine.send(h1, h2, "链路切换");
    const auto& replacement = finish(engine, rerouted);
    REQUIRE(replacement.status == MessageStatus::delivered);
    CHECK(replacement.received == "链路切换");
    CHECK(std::ranges::find(replacement.path, *onPath) == replacement.path.end());
    CHECK(replacement.path.size() == minimumHops(engine, h1, h2));
    CHECK(replacement.path != delivered.path);

    engine.setLink(*onPath, true);
    engine.advance(engine.time() + 8 * second, 10000);
    const auto recovered = engine.send(h1, h2, "恢复");
    CHECK(finish(engine, recovered).received == "恢复");
    CHECK(engine.messages().at(recovered).path == replacement.path);
}

TEST_CASE("Unreachable destinations, exhausted TTL and excessive MTU yield drop events") {
    SimulationEngine engine;
    const auto h1 = deviceNamed(engine, "H1");
    const auto h2 = deviceNamed(engine, "H2");
    const auto cold = engine.send(h1, h2, "before RIP");
    CHECK(finish(engine, cold).dropReason == "Destination network unreachable");
    engine.reset();
    engine.advance(8 * second, 10000);
    const auto expired = engine.send(h1, h2, "TTL", 1);
    CHECK(finish(engine, expired).dropReason == "IPv4 TTL expired");
    const auto oversized = engine.send(h1, h2, std::string(1461, 'x'));
    CHECK(finish(engine, oversized).dropReason == "Chat exceeds the link MTU");
}

TEST_CASE("A link interruption invalidates in-flight frames and seeded errors are reproducible") {
    SimulationEngine inFlight(directTopology());
    const auto id = inFlight.send(0, 1, "wire");
    for (std::size_t step = 0; step < 10; ++step) {
        REQUIRE(inFlight.step());
        if (inFlight.history().back().type == EventType::frameTransmit) {
            break;
        }
    }
    REQUIRE(inFlight.history().back().type == EventType::frameTransmit);
    inFlight.setLink(0, false);
    inFlight.setLink(0, true);
    CHECK(finish(inFlight, id).dropReason == "Link changed while the frame was in transit");

    auto topology = directTopology();
    topology.links[0].corruptionRate = 1.0;
    SimulationEngine corrupted(topology, 7);
    const auto corruptOnce = [&]() {
        const auto message = corrupted.send(0, 1, "wire");
        CHECK(finish(corrupted, message).status == MessageStatus::dropped);
        return corrupted.event(corrupted.messages().at(message).lastEvent)
            ->packet->layer(Layer::physical);
    };
    const auto first = corruptOnce();
    corrupted.reset();
    CHECK(corruptOnce() == first);
}

TEST_CASE("Virtual time is bounded and reset restores direct routes") {
    SimulationEngine engine;
    CHECK(engine.advance(1000 * second, 1) == 1);
    CHECK(engine.time() < 1000 * second);
    REQUIRE(engine.nextTime());
    CHECK(*engine.nextTime() >= engine.time());
    engine.reset();
    CHECK(engine.time() == 0);
    CHECK(engine.messages().empty());
    CHECK(engine.devices().at(deviceNamed(engine, "A"))->routingTable()->entries().size() == 3);
}
