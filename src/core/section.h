#pragma once

//----------------------------------------------------------------------
typedef enum _SECTION
{
    SECTION_CHORDS = 0x00,
    SECTION_KICK   = 0x01,
    SECTION_BASS   = 0x02,
    SECTION_LEAD   = 0x03,
    SECTION_SNARE  = 0x04,
    SECTION_HATS   = 0x05,
    SECTION_AIR    = 0x06,
    SECTION_COUNT  = 0x07
} SECTION;

typedef enum _PROTOCOL
{
    PROTOCOL_HTTPS   = 0x00,
    PROTOCOL_TCP     = 0x01,
    PROTOCOL_UDP     = 0x02,
    PROTOCOL_QUIC    = 0x03,
    PROTOCOL_DNS     = 0x04,
    PROTOCOL_ARP     = 0x05,
    PROTOCOL_MDNS    = 0x06,
    PROTOCOL_SSDP    = 0x07,
    PROTOCOL_NETBIOS = 0x08,
    PROTOCOL_IGMP    = 0x09,
    PROTOCOL_ICMP    = 0x0A,
    PROTOCOL_NTP     = 0x0B,
    PROTOCOL_DHCP    = 0x0C,
    PROTOCOL_RTC     = 0x0D,
    PROTOCOL_HTTP    = 0x0E,
    PROTOCOL_REMOTE  = 0x0F,
    PROTOCOL_COUNT   = 0x10
} PROTOCOL;
//----------------------------------------------------------------------
const char* SectionName(int section);

const char* SectionInstrument(int section);

const char* ProtocolName(int protocol);

int ProtocolSection(int protocol);
//----------------------------------------------------------------------