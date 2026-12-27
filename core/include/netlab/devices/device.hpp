#pragma once

#include "netlab/devices/link.hpp"
#include "netlab/protocols/ipv4.hpp"
#include "netlab/routing/rip.hpp"
#include "netlab/simulation/event.hpp"

#include <deque>

namespace netlab {

class SimulationEngine;
struct TCPSegment;

class NetworkDevice {
  public:
    NetworkDevice(DeviceId id, std::string name);
    virtual ~NetworkDevice() = default;

    DeviceId id() const { return id_; }
    const std::string& name() const { return name_; }
    const std::vector<InterfaceId>& interfaces() const { return interfaces_; }
    void attach(InterfaceId interface) { interfaces_.push_back(interface); }
    virtual const RoutingTable* routingTable() const { return nullptr; }
    virtual void start(SimulationEngine&) {}
    virtual void linkChanged(SimulationEngine&, const NetworkInterface&) {}
    virtual void receive(SimulationEngine& engine, InterfaceId interface, IPv4Packet packet,
                         PacketTransit transit, Snapshot trace) = 0;

  protected:
    std::uint16_t nextIdentification() { return identification_++; }

  private:
    DeviceId id_;
    std::string name_;
    std::vector<InterfaceId> interfaces_;
    std::uint16_t identification_{1};
};

class Host final : public NetworkDevice {
  public:
    static constexpr Time retransmissionTimeout = 3 * second;

    Host(DeviceId id, std::string name, HostConfig config);
    void send(SimulationEngine& engine, IPv4Address destination, MessageId message,
              const std::string& text, std::uint8_t ttl);
    void receive(SimulationEngine& engine, InterfaceId interface, IPv4Packet packet,
                 PacketTransit transit, Snapshot trace) override;

    const HostConfig& config() const { return config_; }
    std::uint32_t nextSequence() const { return sendNext_; }
    std::uint32_t nextExpected() const { return receiveNext_; }
    const std::vector<MessageId>& chat() const { return chat_; }

  private:
    struct PendingMessage {
        MessageId id;
        IPv4Address destination;
        std::uint8_t ttl;
        Bytes bytes;
        std::uint32_t sequence{};
        std::uint32_t attempt{};
    };

    void transmitPending(SimulationEngine& engine);
    void acknowledge(SimulationEngine& engine, std::uint32_t acknowledgment);
    void sendAck(SimulationEngine& engine, IPv4Address destination);
    void transmitTcp(SimulationEngine& engine, IPv4Address destination, std::uint8_t ttl,
                     TCPSegment segment, PacketTransit transit);

    HostConfig config_;
    std::uint32_t sendNext_;
    std::uint32_t receiveNext_;
    std::vector<MessageId> chat_;
    std::deque<PendingMessage> pending_;
};

class Router final : public NetworkDevice {
  public:
    using NetworkDevice::NetworkDevice;
    const RoutingTable* routingTable() const override { return &rip_.table(); }

    void start(SimulationEngine& engine) override;
    void linkChanged(SimulationEngine& engine, const NetworkInterface& interface) override;
    void receive(SimulationEngine& engine, InterfaceId interface, IPv4Packet packet,
                 PacketTransit transit, Snapshot trace) override;

  private:
    void receiveRip(SimulationEngine& engine, InterfaceId interface, const IPv4Packet& packet,
                    Snapshot trace);
    void transmitRip(SimulationEngine& engine);
    void schedulePeriodic(SimulationEngine& engine);
    void scheduleExpiration(SimulationEngine& engine);
    void routesChanged(SimulationEngine& engine, std::vector<RouteChange> changes);
    void trigger(SimulationEngine& engine);

    RIPProtocol rip_;
    bool triggerPending_{};
    std::optional<Time> expiration_;
};

} // namespace netlab
