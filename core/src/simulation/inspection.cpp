#include "netlab/simulation/inspection.hpp"

#include "netlab/protocols/application.hpp"
#include "netlab/protocols/ethernet.hpp"

#include <iomanip>
#include <sstream>

namespace netlab {
namespace {

std::uint32_t readField(ByteView bytes, std::size_t offset, std::size_t length) {
    std::uint32_t value = 0;
    for (std::size_t bit = offset; bit < offset + length; ++bit) {
        value = (value << 1) | ((bytes[bit / 8] >> (7 - (bit % 8))) & 1u);
    }
    return value;
}

std::string hex(std::uint32_t value, std::size_t bits) {
    std::ostringstream stream;
    stream << "0x" << std::hex << std::uppercase << std::setfill('0')
           << std::setw(static_cast<int>((bits + 3) / 4)) << value;
    return stream.str();
}

std::string lengthLabel(std::size_t length) {
    return std::to_string(length) + " 字节";
}

} // namespace

Bytes physicalOctets(ByteView bits) {
    Bytes bytes((bits.size() + 7) / 8);
    for (std::size_t index = 0; index < bits.size(); ++index) {
        bytes[index / 8] |= static_cast<std::uint8_t>(bits[index] << (index % 8));
    }
    return bytes;
}

std::vector<PacketField> inspectFields(const PacketSnapshot& snapshot, Layer layer) {
    const auto& bytes = snapshot.layer(layer);
    if (bytes.empty()) {
        return {};
    }
    std::vector<PacketField> fields;
    const auto field = [&](std::string name, std::size_t offset, std::size_t length,
                           std::string value, std::string description, std::string origin) {
        fields.push_back({std::move(name), offset, length, std::move(value), std::move(description),
                          std::move(origin)});
    };
    const auto number = [&](const char* name, std::size_t offset, std::size_t length,
                            const char* description, const char* origin, bool hexadecimal = false) {
        const auto value = readField(bytes, offset, length);
        field(name, offset, length, hexadecimal ? hex(value, length) : std::to_string(value),
              description, origin);
    };
    const auto ip = [&](const char* name, std::size_t offset, const char* description,
                        const char* origin) {
        field(name, offset, 32, IPv4Address{readField(bytes, offset, 32)}.toString(), description,
              origin);
    };

    switch (layer) {
    case Layer::application:
        if (snapshot.kind == PacketKind::chat) {
            field("UTF-8 Text", 0, bytes.size() * 8, ApplicationMessage::deserialize(bytes).text,
                  "聊天消息的 UTF-8 字节序列", "发送端输入或接收端恢复");
            break;
        }
        number("Command", 0, 8, "RIP 报文类型，2 表示 Response", "RIPv2");
        number("Version", 8, 8, "RIP 版本", "RIPv2");
        number("Reserved", 16, 16, "保留字段", "RIPv2 设置为零");
        for (std::size_t offset = 4; offset + 20 <= bytes.size(); offset += 20) {
            const auto index = std::to_string(1 + (offset - 4) / 20);
            const auto bit = offset * 8;
            const IPv4Address address{readField(bytes, bit + 32, 32)};
            const IPv4Address mask{readField(bytes, bit + 64, 32)};
            const auto route = IPv4Network::fromMask(address, mask);
            field("RTE " + index, bit, 160,
                  route.toString() + " · " + std::to_string(readField(bytes, bit + 128, 32)),
                  "路由条目，含目的前缀、掩码、下一跳和度量", "本地路由表与毒性逆转结果");
            number("Address Family", bit, 16, "地址族，2 为 IPv4", "RIPv2");
            number("Route Tag", bit + 16, 16, "路由标记", "教学模型设置为零");
            ip("IP Address", bit + 32, "目的网络地址", "发送端本地路由表");
            ip("Subnet Mask", bit + 64, "目的网络掩码", "发送端本地路由表");
            ip("Next Hop", bit + 96, "零值指示接收方使用通告者地址", "RIPv2");
            number("Metric", bit + 128, 32, "跳数度量，16 表示不可达", "通告接口的选路结果");
        }
        break;
    case Layer::transport:
        number("Source Port", 0, 16, "发送端端口", "运输层配置");
        number("Destination Port", 16, 16, "接收端端口", "运输层配置");
        if (snapshot.kind == PacketKind::rip) {
            number("Length", 32, 16, "UDP 首部和载荷的总字节数", "按报文实际长度计算");
            number("Checksum", 48, 16, "UDP 首部、载荷和 IPv4 伪首部校验", "反码校验和", true);
            break;
        }
        number("Sequence Number", 32, 32, "本段载荷首字节序号", "发送端 TCP 状态");
        number("Acknowledgment Number", 64, 32, "期望收到的下一个对端字节序号", "接收累计状态");
        number("Data Offset", 96, 4, "TCP 首部长度，以 32 位字为单位", "固定首部为 5");
        number("Reserved", 100, 4, "保留字段", "首部配置");
        number("Flags", 104, 8, "0x18 为 PSH 和 ACK，0x10 为独立 ACK", "教学连接状态", true);
        number("Window Size", 112, 16, "通告接收窗口", "教学连接配置");
        number("Checksum", 128, 16, "TCP 首部、载荷和 IPv4 伪首部校验", "反码校验和", true);
        number("Urgent Pointer", 144, 16, "紧急数据指针", "教学连接配置");
        break;
    case Layer::network:
        number("Version", 0, 4, "IP 版本", "IPv4 固定值");
        number("IHL", 4, 4, "IPv4 首部长度，以 32 位字为单位", "固定首部为 5");
        number("DSCP", 8, 6, "区分服务代码点", "流量类别配置");
        number("ECN", 14, 2, "显式拥塞通知", "流量类别配置");
        number("Total Length", 16, 16, "IPv4 数据报总字节数", "首部和载荷长度之和");
        number("Identification", 32, 16, "数据报标识", "发送设备分配");
        number("Flags", 48, 3, "分片标志，2 表示 DF", "无分片模型");
        number("Fragment Offset", 51, 13, "分片偏移", "无分片模型");
        number("TTL", 64, 8, "剩余生存跳数，每次转发减少 1", "发送初值或路由器递减");
        number("Protocol", 72, 8, "6 为 TCP，17 为 UDP", "内层协议");
        number("Header Checksum", 80, 16, "只覆盖 IPv4 首部", "封装或修改 TTL 后计算", true);
        ip("Source IP", 96, "原始源 IP", "发送设备");
        ip("Destination IP", 128, "最终目的 IP", "通信目标或 RIP 组播地址");
        if (bytes.size() > 20) {
            field("Payload", 160, (bytes.size() - 20) * 8, lengthLabel(bytes.size() - 20),
                  "内层运输报文", "路由器逐跳保留这段字节");
        }
        break;
    case Layer::ethernet: {
        const auto frame = EthernetFrame::deserialize(bytes);
        field("Destination MAC", 0, 48, frame.header.destination.toString(), "本跳接收 MAC",
              "邻居映射或组播地址映射");
        field("Source MAC", 48, 48, frame.header.source.toString(), "本跳发送 MAC", "发送接口");
        number("EtherType", 96, 16, "0x0800 表示 IPv4", "内层协议", true);
        const auto payloadSize = snapshot.layer(Layer::network).size();
        field("Payload", 112, payloadSize * 8, lengthLabel(payloadSize), "本帧承载的 IPv4 数据报",
              "网络层");
        if (frame.data.size() > payloadSize) {
            const auto padding = frame.data.size() - payloadSize;
            field("Padding", (14 + payloadSize) * 8, padding * 8, lengthLabel(padding),
                  "补足以太网最小数据区", "Ethernet II 帧尺寸");
        }
        field("FCS", (bytes.size() - 4) * 8, 32, hex(frame.fcs, 32), "以太网帧校验序列",
              "CRC-32，覆盖首部、数据和填充");
        break;
    }
    case Layer::physical:
        field("Preamble", 0, 56, "7 × 0x55", "同步前导码", "物理层");
        field("SFD", 56, 8, "0xD5", "帧起始定界符", "物理层");
        field("MAC Frame", 64, bytes.size() - 64, lengthLabel((bytes.size() - 64) / 8),
              "按字节最低有效位先传的帧比特", "以太网帧编码");
        break;
    }
    return fields;
}

} // namespace netlab
