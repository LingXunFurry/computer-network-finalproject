#include "netlab/devices/device.hpp"
#include "netlab/simulation/engine.hpp"
#include "netlab/simulation/inspection.hpp"

#include <emscripten/bind.h>

#include <algorithm>

namespace {

using emscripten::val;
using namespace netlab;

template <typename Range, typename Convert> val asArray(const Range& range, Convert convert) {
    auto result = val::array();
    unsigned index = 0;
    for (const auto& entry : range) {
        result.set(index++, convert(entry));
    }
    return result;
}

template <typename Number> val optionalNumber(const std::optional<Number>& value) {
    return value ? val(static_cast<double>(*value)) : val::null();
}

val routeValue(const Route& route) {
    auto value = val::object();
    value.set("network", route.network.toString());
    value.set("nextHop", route.nextHop ? val(route.nextHop->toString()) : val::null());
    value.set("interface", route.interface);
    value.set("metric", route.metric);
    value.set("source", std::string(route.source == RouteSource::direct ? "direct" : "rip"));
    value.set("valid", route.valid());
    value.set("updatedAt", static_cast<double>(route.updatedAt));
    return value;
}

val eventValue(const Event& event) {
    auto value = val::object();
    value.set("id", static_cast<double>(event.id));
    value.set("time", static_cast<double>(event.time));
    value.set("type", std::string(eventName(event.type)));
    value.set("source", optionalNumber(event.source));
    value.set("target", optionalNumber(event.target));
    value.set("interface", optionalNumber(event.interface));
    value.set("link", optionalNumber(event.link));
    value.set("message", event.message);
    value.set("attempt", event.attempt);
    value.set("layer", event.layer ? val(std::string(layerName(*event.layer))) : val::null());
    value.set("detail", event.detail);
    value.set("packetKind",
              event.packet
                  ? val(std::string(event.packet->kind == PacketKind::chat ? "chat" : "rip"))
                  : val::null());
    return value;
}

val packetValue(const Snapshot& packet) {
    if (!packet) {
        return val::null();
    }
    auto result = val::array();
    unsigned index = 0;
    for (std::size_t layerIndex = 0; layerIndex < packet->data.size(); ++layerIndex) {
        const auto layer = static_cast<Layer>(layerIndex);
        const auto& bytes = packet->layer(layer);
        if (bytes.empty()) {
            continue;
        }
        auto value = val::object();
        value.set("layer", std::string(layerName(layer)));
        const auto putBytes = [&](ByteView data) {
            const val view = val(emscripten::typed_memory_view(data.size(), data.data()));
            value.set("bytes", val::global("Uint8Array").new_(view));
        };
        if (layer == Layer::physical) {
            putBytes(physicalOctets(bytes));
            std::string bits;
            bits.reserve(bytes.size() + bytes.size() / 8);
            for (std::size_t position = 0; position < bytes.size(); ++position) {
                if (position != 0 && position % 8 == 0) {
                    bits += ' ';
                }
                bits += bytes[position] == 0 ? '0' : '1';
            }
            value.set("bits", std::move(bits));
        } else {
            putBytes(bytes);
        }
        value.set("fields", asArray(inspectFields(*packet, layer), [](const PacketField& field) {
                      auto entry = val::object();
                      entry.set("name", field.name);
                      entry.set("offset", field.bitOffset);
                      entry.set("length", field.bitLength);
                      entry.set("value", field.value);
                      entry.set("description", field.description);
                      entry.set("origin", field.origin);
                      return entry;
                  }));
        result.set(index++, value);
    }
    return result;
}

class BrowserSimulation {
  public:
    void reset() { engine_.reset(); }

    bool step() {
        const auto previous = engine_.history().empty() ? 0 : engine_.history().back().id;
        for (int work = 0; work < 64 && engine_.step(); ++work) {
            if (!engine_.history().empty() && engine_.history().back().id != previous) {
                return true;
            }
        }
        return false;
    }

    std::size_t advance(std::uint32_t duration, std::size_t budget) {
        return engine_.advance(engine_.time() + duration, std::min<std::size_t>(budget, 20000));
    }

    MessageId send(DeviceId source, DeviceId target, std::string text) {
        return engine_.send(source, target, std::move(text));
    }

    void setLink(LinkId id, bool up) { engine_.setLink(id, up); }

    val topology() const {
        auto result = val::object();
        result.set("devices", asArray(engine_.devices(), [](const auto& device) {
                       auto value = val::object();
                       value.set("id", device->id());
                       value.set("name", device->name());
                       const auto* host = dynamic_cast<const Host*>(device.get());
                       value.set("kind", std::string(host ? "host" : "router"));
                       if (host != nullptr) {
                           value.set("gateway", host->config().gateway.toString());
                           value.set("port", host->config().port);
                       }
                       return value;
                   }));
        result.set("links", asArray(engine_.links(), [](const Link& link) {
                       auto value = val::object();
                       value.set("id", link.id);
                       value.set("source", link.config.first);
                       value.set("target", link.config.second);
                       value.set("bandwidth", static_cast<double>(link.config.bitsPerSecond));
                       value.set("delay", static_cast<double>(link.config.propagation));
                       return value;
                   }));
        result.set("interfaces", asArray(engine_.interfaces(), [](const NetworkInterface& port) {
                       auto value = val::object();
                       value.set("id", port.id);
                       value.set("device", port.device);
                       value.set("link", port.link);
                       value.set("address", port.address.toString());
                       value.set("network", port.network.toString());
                       value.set("mac", port.mac.toString());
                       value.set("mtu", port.mtu);
                       return value;
                   }));
        return result;
    }

    val state() const {
        auto result = val::object();
        result.set("time", static_cast<double>(engine_.time()));
        result.set("linkUp", asArray(engine_.links(), [](const Link& link) { return link.up; }));
        result.set("devices", asArray(engine_.devices(), [](const auto& device) {
                       auto value = val::object();
                       if (const auto* host = dynamic_cast<const Host*>(device.get())) {
                           value.set("sequence", host->nextSequence());
                           value.set("acknowledgment", host->nextExpected());
                       } else {
                           const auto& routes = device->routingTable()->entries();
                           value.set("routes", asArray(routes, [](const auto& entry) {
                                         return routeValue(entry.second);
                                     }));
                       }
                       return value;
                   }));
        result.set("messages", asArray(engine_.messages(), [](const auto& entry) {
                       const auto& record = entry.second;
                       constexpr std::array<std::string_view, 5> statuses{
                           "queued", "inFlight", "delivered", "dropped", "retrying"};
                       auto value = val::object();
                       value.set("id", record.id);
                       value.set("source", record.source);
                       value.set("target", record.target);
                       value.set("text", record.text);
                       value.set("received", record.received);
                       value.set("status",
                                 std::string(statuses.at(static_cast<std::size_t>(record.status))));
                       value.set("reason", record.dropReason);
                       value.set("attempts", record.attempts);
                       value.set("path", asArray(record.path, [](LinkId id) { return id; }));
                       value.set("event", static_cast<double>(record.lastEvent));
                       return value;
                   }));
        return result;
    }

    val eventsAfter(double cursor) const {
        auto result = val::array();
        unsigned index = 0;
        for (const auto& event : engine_.history()) {
            if (static_cast<double>(event.id) > cursor) {
                result.set(index++, eventValue(event));
            }
        }
        return result;
    }

    val eventDetail(double eventId) const {
        const auto* event = engine_.event(static_cast<std::uint64_t>(eventId));
        if (event == nullptr) {
            return val::null();
        }
        const auto differences = asArray(event->changes, [](const RouteChange& change) {
            constexpr std::array<std::string_view, 4> kinds{"added", "changed", "invalidated",
                                                            "removed"};
            auto value = val::object();
            value.set("network", change.network.toString());
            value.set("kind", std::string(kinds.at(static_cast<std::size_t>(change.kind))));
            return value;
        });
        auto value = eventValue(*event);
        value.set("layers", packetValue(event->packet));
        value.set("before", packetValue(event->before));
        value.set("routes", asArray(event->routes, routeValue));
        value.set("changes", differences);
        return value;
    }

  private:
    SimulationEngine engine_;
};

} // namespace

EMSCRIPTEN_BINDINGS(netlab) {
    emscripten::class_<BrowserSimulation>("Simulation")
        .constructor<>()
        .function("reset", &BrowserSimulation::reset)
        .function("step", &BrowserSimulation::step)
        .function("advance", &BrowserSimulation::advance)
        .function("send", &BrowserSimulation::send)
        .function("setLink", &BrowserSimulation::setLink)
        .function("topology", &BrowserSimulation::topology)
        .function("state", &BrowserSimulation::state)
        .function("eventsAfter", &BrowserSimulation::eventsAfter)
        .function("eventDetail", &BrowserSimulation::eventDetail);
}
