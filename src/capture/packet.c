#include "packet.h"

#include <string.h>

#include "../core/section.h"

static uint16_t PacketShort(const uint8_t* data)
{
    return (uint16_t)((data[0x00] << 0x08) | data[0x01]);
}

uint32_t PacketLong(const uint8_t* data)
{
    return ((uint32_t)data[0x00] << 0x18) | ((uint32_t)data[0x01] << 0x10) | ((uint32_t)data[0x02] << 0x08) | ((uint32_t)data[0x03]);
}

uint32_t PacketHash(const uint8_t* data, size_t size)
{
    uint32_t hash = 0x811C9DC5;

    for (size_t i = 0x00; i < size; i++)
    {
        hash ^= data[i];
        hash *= 0x01000193;
    }

    return hash;
}

static bool HttpText(const uint8_t* data, size_t size)
{
    if (size < 0x05)
        return false;

    if (memcmp(data, "GET ",  0x04) == 0x00) return true;
    if (memcmp(data, "POST",  0x04) == 0x00) return true;
    if (memcmp(data, "PUT ",  0x04) == 0x00) return true;
    if (memcmp(data, "HEAD",  0x04) == 0x00) return true;
    if (memcmp(data, "HTTP/", 0x05) == 0x00) return true;

    return false;
}

static bool TlsRecord(const uint8_t* data, size_t size)
{
    if (size < 0x05)
        return false;

    return data[0x00] >= 0x14 && data[0x00] <= 0x17 && data[0x01] == 0x03 && data[0x02] <= 0x04;
}

static bool PortIs(uint16_t source, uint16_t target, uint16_t port)
{
    return source == port || target == port;
}

static bool PortIn(uint16_t source, uint16_t target, uint16_t low, uint16_t high)
{
    return (source >= low && source <= high) || (target >= low && target <= high);
}

static int TcpProtocol(uint16_t source, uint16_t target, const uint8_t* payload, size_t size)
{
    if (HttpText(payload, size)       ) return PROTOCOL_HTTP;
    if (TlsRecord(payload, size)      ) return PROTOCOL_HTTPS;
    if (PortIs(source, target, 0x01BB)) return PROTOCOL_HTTPS;
    if (PortIs(source, target, 0x20FB)) return PROTOCOL_HTTPS;
    if (PortIs(source, target, 0x0050)) return PROTOCOL_HTTP;
    if (PortIs(source, target, 0x1F90)) return PROTOCOL_HTTP;
    if (PortIs(source, target, 0x1F40)) return PROTOCOL_HTTP;
    if (PortIs(source, target, 0x0035)) return PROTOCOL_DNS;
    if (PortIs(source, target, 0x0355)) return PROTOCOL_DNS;
    if (PortIs(source, target, 0x0016)) return PROTOCOL_REMOTE;
    if (PortIs(source, target, 0x0D3D)) return PROTOCOL_REMOTE;
    if (PortIs(source, target, 0x008B)) return PROTOCOL_NETBIOS;
    if (PortIs(source, target, 0x01BD)) return PROTOCOL_NETBIOS;
    if (PortIs(source, target, 0x13C4)) return PROTOCOL_RTC;

    return PROTOCOL_TCP;
}

static int UdpProtocol(uint16_t source, uint16_t target)
{
    if (PortIs(source, target, 0x01BB)        ) return PROTOCOL_QUIC;
    if (PortIs(source, target, 0x0035)        ) return PROTOCOL_DNS;
    if (PortIs(source, target, 0x14E9)        ) return PROTOCOL_MDNS;
    if (PortIs(source, target, 0x14EB)        ) return PROTOCOL_MDNS;
    if (PortIs(source, target, 0x076C)        ) return PROTOCOL_SSDP;
    if (PortIs(source, target, 0x0E76)        ) return PROTOCOL_SSDP;
    if (PortIn(source, target, 0x0089, 0x008A)) return PROTOCOL_NETBIOS;
    if (PortIn(source, target, 0x0043, 0x0044)) return PROTOCOL_DHCP;
    if (PortIn(source, target, 0x0222, 0x0223)) return PROTOCOL_DHCP;
    if (PortIs(source, target, 0x007B)        ) return PROTOCOL_NTP;
    if (PortIn(source, target, 0x0D96, 0x0D97)) return PROTOCOL_RTC;
    if (PortIs(source, target, 0x13C4)        ) return PROTOCOL_RTC;
    if (PortIn(source, target, 0x4B66, 0x4B6D)) return PROTOCOL_RTC;
    if (PortIs(source, target, 0x0D3D)        ) return PROTOCOL_REMOTE;

    return PROTOCOL_UDP;
}

static void ProtocolSet(PACKET_EVENT* event, int protocol)
{
    event->protocol = protocol;
    event->section  = ProtocolSection(protocol);
}

static bool TransportClassify(const uint8_t* data, size_t size, size_t offset, int protocol, PACKET_EVENT* event)
{
    switch (protocol)
    {
    case 0x06:
        if (size < offset + 0x14)
        {
            ProtocolSet(event, PROTOCOL_TCP);
            return true;
        }
        {
            const size_t header = (size_t)((data[offset + 0x0C] >> 0x04) * 0x04);
            const size_t start  = offset + header;
            const size_t remain = (start < size) ? size - start : 0x00;

            event->source_port = PacketShort(data + offset       );
            event->target_port = PacketShort(data + offset + 0x02);
            ProtocolSet(event, TcpProtocol(event->source_port, event->target_port, data + start, remain));
        }
        return true;

    case 0x11:
        if (size < offset + 0x08)
        {
            ProtocolSet(event, PROTOCOL_UDP);
            return true;
        }
        event->source_port = PacketShort(data + offset       );
        event->target_port = PacketShort(data + offset + 0x02);
        ProtocolSet(event, UdpProtocol(event->source_port, event->target_port));
        return true;

    case 0x02:
        ProtocolSet(event, PROTOCOL_IGMP);
        return true;

    default:
        ProtocolSet(event, PROTOCOL_ICMP);
        return true;
    }
}

static bool Ipv4Classify(const uint8_t* data, size_t size, size_t offset, PACKET_EVENT* event)
{
    if (size < offset + 0x14)
        return false;

    const size_t header   = (size_t)((data[offset] & 0x0F) * 0x04);
    const int    protocol = data[offset + 0x09];

    event->source = PacketLong(data + offset + 0x0C);
    event->target = PacketLong(data + offset + 0x10);

    return TransportClassify(data, size, offset + header, protocol, event);
}

static bool Ipv6Classify(const uint8_t* data, size_t size, size_t offset, PACKET_EVENT* event)
{
    if (size < offset + 0x28)
        return false;

    int    protocol = data[offset + 0x06];
    size_t next     = offset + 0x28;

    event->source = PacketHash(data + offset + 0x08, 0x10);
    event->target = PacketHash(data + offset + 0x18, 0x10);

    while (protocol == 0x00 || protocol == 0x2B || protocol == 0x3C)
    {
        if (size < next + 0x08)
            break;

        protocol = data[next];
        next    += (size_t)((data[next + 0x01] + 0x01) * 0x08);
    }

    return TransportClassify(data, size, next, protocol, event);
}

bool PacketClassify(const uint8_t* data, size_t size, int link, PACKET_EVENT* event)
{
    size_t   offset = 0x00;
    uint16_t type   = 0x0000;

    memset(event, 0x00, sizeof(PACKET_EVENT));
    event->length = (uint32_t)size;
    ProtocolSet(event, PROTOCOL_ARP);

    switch (link)
    {
    case LINK_ETHERNET:
        if (size < 0x0E)
            return false;
        type   = PacketShort(data + 0x0C);
        offset = 0x0E;
        if (type == 0x8100 && size >= 0x12)
        {
            type   = PacketShort(data + 0x10);
            offset = 0x12;
        }
        break;

    case LINK_NULL:
    case LINK_LOOP:
        offset = 0x04;
        break;

    case LINK_RAW:
    case LINK_RAWTYPE:
    case LINK_IPV4:
    case LINK_IPV6:
        offset = 0x00;
        break;

    default:
        return false;
    }

    if (type == 0x0000)
    {
        if (size <= offset)
            return false;

        if      ((data[offset] >> 0x04) == 0x04) type = 0x0800;
        else if ((data[offset] >> 0x04) == 0x06) type = 0x86DD;
    }

    switch (type)
    {
    case 0x0800:
        return Ipv4Classify(data, size, offset, event);

    case 0x86DD:
        return Ipv6Classify(data, size, offset, event);

    case 0x0806:
        if (size >= offset + 0x1C)
        {
            event->source = PacketLong(data + offset + 0x0E);
            event->target = PacketLong(data + offset + 0x18);
        }
        ProtocolSet(event, PROTOCOL_ARP);
        return true;

    default:
        ProtocolSet(event, PROTOCOL_ARP);
        return true;
    }
}