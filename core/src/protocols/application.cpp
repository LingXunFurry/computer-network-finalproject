#include "netlab/protocols/application.hpp"

#include <bit>

namespace netlab {
namespace {

void validateUtf8(ByteView bytes) {
    ByteReader reader(bytes);
    while (!reader.remaining().empty()) {
        const auto lead = reader.u8();
        if (lead < 0x80u) {
            continue;
        }
        const int width = std::countl_one(lead);
        if (width < 2 || width > 4) {
            throw ProtocolError("invalid UTF-8 leading byte");
        }
        std::uint32_t codePoint = lead & (0x7fu >> width);
        for (const auto continuation : reader.take(static_cast<std::size_t>(width - 1))) {
            if ((continuation & 0xc0u) != 0x80u) {
                throw ProtocolError("invalid UTF-8 continuation byte");
            }
            codePoint = (codePoint << 6) | (continuation & 0x3fu);
        }
        constexpr std::uint32_t minima[] = {0x80, 0x800, 0x10000};
        if (codePoint < minima[width - 2] || codePoint > 0x10ffff ||
            (codePoint >= 0xd800 && codePoint <= 0xdfff)) {
            throw ProtocolError("invalid UTF-8 code point");
        }
    }
}

} // namespace

Bytes ApplicationMessage::serialize() const {
    Bytes bytes(text.begin(), text.end());
    validateUtf8(bytes);
    return bytes;
}

ApplicationMessage ApplicationMessage::deserialize(ByteView bytes) {
    validateUtf8(bytes);
    return {std::string(bytes.begin(), bytes.end())};
}

} // namespace netlab
