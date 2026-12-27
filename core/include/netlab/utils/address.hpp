#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

namespace netlab {

struct IPv4Address {
    std::uint32_t value{};

    static IPv4Address parse(std::string_view text);
    std::string toString() const;
    auto operator<=>(const IPv4Address&) const = default;
};

class IPv4Network {
  public:
    IPv4Network(IPv4Address address = {}, std::uint8_t prefix = 0);

    static IPv4Network fromMask(IPv4Address address, IPv4Address mask);
    IPv4Address address() const { return address_; }
    std::uint8_t prefix() const { return prefix_; }
    IPv4Address mask() const;
    bool contains(IPv4Address address) const;
    std::string toString() const;
    auto operator<=>(const IPv4Network&) const = default;

  private:
    IPv4Address address_;
    std::uint8_t prefix_;
};

struct MacAddress {
    std::array<std::uint8_t, 6> octets{};

    std::string toString() const;
    auto operator<=>(const MacAddress&) const = default;
};

} // namespace netlab
