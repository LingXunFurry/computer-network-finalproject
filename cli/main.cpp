#include "netlab/simulation/engine.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

using namespace netlab;

DeviceId hostNamed(const SimulationEngine& engine, std::string_view name) {
    for (const auto& device : engine.devices()) {
        if (device->name() == name && device->routingTable() == nullptr) {
            return device->id();
        }
    }
    throw std::logic_error("course topology host missing");
}

void converge(SimulationEngine& engine) {
    constexpr std::size_t budget = 10000;
    if (engine.advance(engine.time() + 8 * second, budget) == budget) {
        throw std::runtime_error("route demonstration exceeded its event budget");
    }
}

const MessageRecord& exchange(SimulationEngine& engine, DeviceId from, DeviceId to,
                              std::string text) {
    const auto id = engine.send(from, to, std::move(text));
    for (std::size_t step = 0; step < 4000 && engine.step(); ++step) {
        const auto& entry = engine.messages().at(id);
        if (entry.status == MessageStatus::dropped) {
            throw std::runtime_error(entry.dropReason);
        }
        if (entry.status == MessageStatus::delivered) {
            auto node = from;
            std::cout << engine.devices().at(node)->name();
            for (const auto linkId : entry.path) {
                const auto& link = engine.links().at(linkId).config;
                node = link.first == node ? link.second : link.first;
                std::cout << " → " << engine.devices().at(node)->name();
            }
            std::cout << "  " << entry.received << '\n';
            return entry;
        }
    }
    throw std::runtime_error("chat demonstration exceeded its event budget");
}

} // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        SimulationEngine engine;
        const auto h1 = hostNamed(engine, "H1");
        const auto h2 = hostNamed(engine, "H2");
        std::cout << "NetLab · RIPv2 与五层协议仿真\n";
        converge(engine);
        const auto& initial = exchange(engine, h1, h2, "您好，CQUer");
        exchange(engine, h2, h1, "收到，H1");

        const auto onPath = std::ranges::find_if(initial.path, [&](LinkId id) {
            const auto& link = engine.links().at(id).config;
            return engine.devices().at(link.first)->routingTable() != nullptr &&
                   engine.devices().at(link.second)->routingTable() != nullptr;
        });
        if (onPath == initial.path.end()) {
            throw std::runtime_error("no router link in the recorded path");
        }
        const auto failed = *onPath;
        const auto& link = engine.links().at(failed).config;
        std::cout << "断开 " << engine.devices().at(link.first)->name() << " — "
                  << engine.devices().at(link.second)->name() << '\n';
        engine.setLink(failed, false);
        converge(engine);
        exchange(engine, h1, h2, "链路故障后收到");

        std::cout << "恢复链路\n";
        engine.setLink(failed, true);
        converge(engine);
        exchange(engine, h1, h2, "链路恢复后收到");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "NetLab: " << error.what() << '\n';
        return 1;
    }
}
