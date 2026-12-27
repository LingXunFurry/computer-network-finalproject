#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace netlab {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

class ProtocolError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

class ByteReader {
  public:
    explicit ByteReader(ByteView bytes) : bytes_(bytes) {}

    ByteView take(std::size_t count) {
        if (count > bytes_.size()) {
            throw ProtocolError("truncated protocol field");
        }
        const auto result = bytes_.first(count);
        bytes_ = bytes_.subspan(count);
        return result;
    }

    std::uint8_t u8() { return take(1)[0]; }

    std::uint16_t u16() {
        const auto bytes = take(2);
        return static_cast<std::uint16_t>((bytes[0] << 8) | bytes[1]);
    }

    std::uint32_t u32() {
        const auto high = static_cast<std::uint32_t>(u16());
        return (high << 16) | u16();
    }

    ByteView remaining() const { return bytes_; }

  private:
    ByteView bytes_;
};

inline void append16(Bytes& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value));
}

inline void append32(Bytes& bytes, std::uint32_t value) {
    append16(bytes, static_cast<std::uint16_t>(value >> 16));
    append16(bytes, static_cast<std::uint16_t>(value));
}

inline void store16(Bytes& bytes, std::size_t offset, std::uint16_t value) {
    bytes.at(offset) = static_cast<std::uint8_t>(value >> 8);
    bytes.at(offset + 1) = static_cast<std::uint8_t>(value);
}

inline void append(Bytes& destination, ByteView source) {
    destination.insert(destination.end(), source.begin(), source.end());
}

} // namespace netlab
