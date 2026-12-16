#include "section.h"

static const char* const SECTION_NAMES      [SECTION_COUNT ] = { "chords",  "kick",    "bass",       "lead",  "snare", "hats",   "air"     };
static const char* const SECTION_INSTRUMENTS[SECTION_COUNT ] = { "strings", "timpani", "contrabass", "flute", "snare", "shaker", "celesta" };
static const char* const PROTOCOL_NAMES     [PROTOCOL_COUNT] =
{
    "HTTPS", "TCP",  "UDP",  "QUIC", "DNS",  "ARP",  "mDNS", "SSDP",
    "NetBIOS", "IGMP", "ICMP", "NTP", "DHCP", "WebRTC", "HTTP", "SSH/RDP"
};
static const int         PROTOCOL_SECTIONS  [PROTOCOL_COUNT] =
{
    SECTION_LEAD,   SECTION_CHORDS, SECTION_BASS, SECTION_BASS, SECTION_KICK, SECTION_SNARE, SECTION_SNARE, SECTION_SNARE,
    SECTION_SNARE,  SECTION_SNARE,  SECTION_HATS, SECTION_HATS, SECTION_HATS, SECTION_KICK,  SECTION_AIR,   SECTION_AIR
};

const char* SectionName(int section)
{
    if (section < 0x00 || section >= SECTION_COUNT)
        return "?";

    return SECTION_NAMES[section];
}

const char* SectionInstrument(int section)
{
    if (section < 0x00 || section >= SECTION_COUNT)
        return "?";

    return SECTION_INSTRUMENTS[section];
}

const char* ProtocolName(int protocol)
{
    if (protocol < 0x00 || protocol >= PROTOCOL_COUNT)
        return "?";

    return PROTOCOL_NAMES[protocol];
}

int ProtocolSection(int protocol)
{
    if (protocol < 0x00 || protocol >= PROTOCOL_COUNT)
        return SECTION_SNARE;

    return PROTOCOL_SECTIONS[protocol];
}