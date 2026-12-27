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

const MessageRecord& waitForMessage(SimulationEngine& engine, MessageId message,
                                    bool expectRetry = false) {
    for (std::size_t step = 0; step < 4000; ++step) {
        const auto& entry = engine.messages().at(message);
        if (entry.status == MessageStatus::delivered || entry.status == MessageStatus::dropped ||
            (expectRetry && entry.status == MessageStatus::retrying)) {
            return entry;
        }
        REQUIRE(engine.step());
    }
    FAIL("Message did not finish within the event budget");
    return engine.messages().at(message);
}

const MessageRecord& finish(SimulationEngine& engine, MessageId message) {
    return waitForMessage(engine, message);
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
    CHECK(waitForMessage(engine, cold, true).dropReason == "Destination network unreachable");
    engine.reset();
    engine.advance(8 * second, 10000);
    const auto expired = engine.send(h1, h2, "TTL", 1);
    CHECK(waitForMessage(engine, expired, true).dropReason == "IPv4 TTL expired");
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
    CHECK(waitForMessage(inFlight, id, true).dropReason ==
          "Link changed while the frame was in transit");
    CHECK(finish(inFlight, id).received == "wire");

    auto topology = directTopology();
    topology.links[0].corruptionRate = 1.0;
    SimulationEngine corrupted(topology, 7);
    const auto corruptOnce = [&]() {
        const auto message = corrupted.send(0, 1, "wire");
        CHECK(waitForMessage(corrupted, message, true).status == MessageStatus::retrying);
        return corrupted.event(corrupted.messages().at(message).lastEvent)
            ->packet->layer(Layer::physical);
    };
    const auto first = corruptOnce();
    corrupted.reset();
    CHECK(corruptOnce() == first);
}

TEST_CASE("Queued TCP messages recover in sequence after RIP becomes reachable") {
    SimulationEngine engine;
    const auto h1 = deviceNamed(engine, "H1");
    const auto h2 = deviceNamed(engine, "H2");
    const auto a = deviceNamed(engine, "A");
    std::vector<LinkId> exits;
    for (const auto id : engine.devices().at(a)->interfaces()) {
        if (engine.devices().at(engine.peer(id).device)->routingTable()) {
            exits.push_back(engine.interface(id).link);
            engine.setLink(exits.back(), false);
        }
    }
    REQUIRE(exits.size() == 2);
    engine.advance(8 * second, 10000);

    const auto first = engine.send(h1, h2, "🙂");
    const auto secondMessage = engine.send(h1, h2, "还在吗");
    engine.advance(engine.time() + 5 * second, 10000);
    REQUIRE(engine.messages().at(first).status == MessageStatus::retrying);
    CHECK(engine.messages().at(first).dropReason == "Destination network unreachable");
    CHECK(engine.messages().at(first).attempts >= 2);
    CHECK(engine.messages().at(secondMessage).status == MessageStatus::queued);
    CHECK(engine.messages().at(secondMessage).attempts == 0);

    bool sawRetry = false;
    const auto source = engine.interface(engine.devices().at(h1)->interfaces().front()).address;
    const auto target = engine.interface(engine.devices().at(h2)->interfaces().front()).address;
    for (const auto& event : engine.history()) {
        if (event.message == first && event.type == EventType::tcpRetransmit) {
            const auto tcp =
                TCPSegment::deserialize(event.packet->layer(Layer::transport), source, target);
            CHECK(tcp.header.sequence == 1000);
            sawRetry = true;
        }
    }
    REQUIRE(sawRetry);

    engine.setLink(exits.front(), true);
    const auto last = engine.send(h1, h2, "你好");
    REQUIRE(finish(engine, last).received == "你好");
    CHECK(engine.messages().at(first).received == "🙂");
    CHECK(engine.messages().at(secondMessage).received == "还在吗");
    CHECK(engine.messages().at(first).path.size() == minimumHops(engine, h1, h2));
    const auto& receiver = dynamic_cast<const Host&>(*engine.devices().at(h2));
    CHECK(receiver.chat() == std::vector<MessageId>{first, secondMessage, last});
}

TEST_CASE("Losing a TCP ACK resends the segment without delivering it twice") {
    SimulationEngine engine(directTopology());
    const auto first = engine.send(0, 1, "one");
    REQUIRE(finish(engine, first).received == "one");
    for (std::size_t step = 0; step < 12; ++step) {
        REQUIRE(engine.step());
        if (engine.history().back().type == EventType::frameTransmit) {
            break;
        }
    }
    const auto& acknowledgment = engine.history().back();
    REQUIRE(acknowledgment.type == EventType::frameTransmit);
    REQUIRE(acknowledgment.source == 1);
    REQUIRE(acknowledgment.message == 0);
    engine.setLink(0, false);
    engine.setLink(0, true);
    const auto next = engine.send(0, 1, "two");
    REQUIRE(finish(engine, next).received == "two");
    CHECK(engine.messages().at(first).attempts == 2);
    CHECK(engine.messages().at(first).status == MessageStatus::delivered);
    CHECK(engine.messages().at(first).path == std::vector<LinkId>{0});
    const auto& receiver = dynamic_cast<const Host&>(*engine.devices().at(1));
    CHECK(receiver.chat() == std::vector<MessageId>{first, next});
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
