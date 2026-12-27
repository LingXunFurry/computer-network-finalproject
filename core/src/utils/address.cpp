#include "netlab/utils/address.hpp"
#include "netlab/utils/bytes.hpp"

#include <bit>
#include <charconv>

namespace netlab {

IPv4Address IPv4Address::parse(std::string_view text) {
    std::uint32_t address = 0;
    for (int index = 0; index < 4; ++index) {
        const auto separator = text.find('.');
        const auto octet = text.substr(0, separator);
        if (octet.empty() || (index < 3) != (separator != std::string_view::npos)) {
            throw ProtocolError("invalid IPv4 address");
        }
        unsigned value = 0;
        const auto end = octet.data() + octet.size();
        const auto [next, error] = std::from_chars(octet.data(), end, value);
        if (error != std::errc{} || next != end || value > 255) {
            throw ProtocolError("invalid IPv4 octet");
        }
        address = (address << 8) | value;
        if (index < 3) {
            text.remove_prefix(separator + 1);
        }
    }
    return {address};
}

std::string IPv4Address::toString() const {
    return std::to_string(value >> 24) + "." + std::to_string((value >> 16) & 0xffu) + "." +
           std::to_string((value >> 8) & 0xffu) + "." + std::to_string(value & 0xffu);
}

IPv4Network::IPv4Network(IPv4Address address, std::uint8_t prefix) : prefix_(prefix) {
    if (prefix > 32) {
        throw ProtocolError("invalid IPv4 prefix length");
    }
    address_ = {address.value & mask().value};
}

IPv4Network IPv4Network::fromMask(IPv4Address address, IPv4Address mask) {
    const auto prefix = static_cast<std::uint8_t>(std::countl_one(mask.value));
    const IPv4Network network(address, prefix);
    if (network.mask() != mask) {
        throw ProtocolError("non-contiguous IPv4 subnet mask");
    }
    return network;
}

IPv4Address IPv4Network::mask() const {
    return {prefix_ == 0 ? 0u : 0xffffffffu << (32 - prefix_)};
}

bool IPv4Network::contains(IPv4Address address) const {
    return (address.value & mask().value) == address_.value;
}

std::string IPv4Network::toString() const {
    return address_.toString() + "/" + std::to_string(prefix_);
}

std::string MacAddress::toString() const {
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string result;
    for (const auto octet : octets) {
        if (!result.empty()) {
            result += ':';
        }
        result += hex[octet >> 4];
        result += hex[octet & 0xf];
    }
    return result;
}

} // namespace netlab
