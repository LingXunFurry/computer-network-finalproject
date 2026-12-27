#pragma once

#include "netlab/devices/device.hpp"
#include "netlab/simulation/event_queue.hpp"

#include <deque>
#include <map>
#include <random>

namespace netlab {

class SimulationEngine {
  public:
    static constexpr std::size_t historyLimit = 4096;

    explicit SimulationEngine(TopologyConfig config = courseTopology(), std::uint32_t seed = 1);
    SimulationEngine(const SimulationEngine&) = delete;
    SimulationEngine& operator=(const SimulationEngine&) = delete;

    void reset();
    bool step();
    std::size_t advance(Time until, std::size_t budget);
    std::optional<Time> nextTime() const { return queue_.nextTime(); }
    Time time() const { return now_; }
    MessageId send(DeviceId source, DeviceId target, std::string text, std::uint8_t ttl = 64);
    void setLink(LinkId link, bool up);

    const auto& devices() const { return devices_; }
    const auto& interfaces() const { return interfaces_; }
    const auto& links() const { return links_; }
    const auto& messages() const { return messages_; }
    const auto& history() const { return history_; }
    const Event* event(std::uint64_t id) const;
    const NetworkInterface& interface(InterfaceId id) const { return interfaces_.at(id); }
    const NetworkInterface& peer(InterfaceId id) const;

  private:
    friend class Host;
    friend class Router;

    struct Transfer {
        InterfaceId from;
        InterfaceId to;
        PacketTransit transit;
        Snapshot trace;
        std::uint64_t generation;
    };

    void schedule(Time when, std::function<void()> work);
    std::uint64_t record(Event event);
    void drop(DeviceId device, const PacketTransit& transit, std::string reason,
              std::optional<InterfaceId> interface = {}, Snapshot trace = {});
    void deliver(DeviceId device, PacketTransit transit, std::string text, Snapshot trace);
    void stage(Event event, std::initializer_list<Layer> layers);

    void transmitIPv4(InterfaceId from, IPv4Address nextHop, const IPv4Packet& packet,
                      PacketTransit transit, Bytes application = {}, Snapshot before = {});
    void depart(Transfer transfer);
    void arrive(Transfer transfer);
    void makeDevicesAndInterfaces();

    TopologyConfig config_;
    std::uint32_t seed_;
    std::mt19937 random_;
    Time now_{};
    MessageId nextMessage_{1};
    std::uint64_t nextEvent_{1};
    std::vector<std::unique_ptr<NetworkDevice>> devices_;
    std::vector<NetworkInterface> interfaces_;
    std::vector<Link> links_;
    std::map<MessageId, MessageRecord> messages_;
    std::deque<Event> history_;
    EventQueue queue_;
};

} // namespace netlab
