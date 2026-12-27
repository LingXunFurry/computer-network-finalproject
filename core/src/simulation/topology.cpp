#include "netlab/simulation/topology.hpp"

namespace netlab {

TopologyConfig courseTopology() {
    enum Endpoints : DeviceId { h1, a, b, c, d, e, h2 };
    const auto ip = IPv4Address::parse;
    return {
        {{"H1", HostConfig{ip("192.168.1.1"), 49152, 8080, 1000, 2000}},
         {"A", std::nullopt},
         {"B", std::nullopt},
         {"C", std::nullopt},
         {"D", std::nullopt},
         {"E", std::nullopt},
         {"H2", HostConfig{ip("192.168.2.1"), 8080, 49152, 2000, 1000}}},
        {{h1, a, ip("192.168.1.2"), ip("192.168.1.1"), 24},
         {a, b, ip("10.0.1.1"), ip("10.0.1.2"), 30},
         {a, c, ip("10.0.2.1"), ip("10.0.2.2"), 30},
         {b, c, ip("10.0.3.1"), ip("10.0.3.2"), 30},
         {b, d, ip("10.0.4.1"), ip("10.0.4.2"), 30},
         {b, e, ip("10.0.5.1"), ip("10.0.5.2"), 30},
         {c, e, ip("10.0.6.1"), ip("10.0.6.2"), 30},
         {d, e, ip("10.0.7.1"), ip("10.0.7.2"), 30},
         {e, h2, ip("192.168.2.1"), ip("192.168.2.2"), 24}},
    };
}

} // namespace netlab
