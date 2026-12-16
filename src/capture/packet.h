#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

//----------------------------------------------------------------------
enum
{
    LINK_NULL     = 0x00,
    LINK_ETHERNET = 0x01,
    LINK_RAW      = 0x0C,
    LINK_RAWTYPE  = 0x65,
    LINK_LOOP     = 0x6C,
    LINK_IPV4     = 0xE4,
    LINK_IPV6     = 0xE5
};
//----------------------------------------------------------------------
typedef struct _PACKET_EVENT
{
    int      protocol;
    int      section;
    uint32_t source;
    uint32_t target;
    uint16_t source_port;
    uint16_t target_port;
    uint32_t length;
    bool     outbound;
} PACKET_EVENT, *PPACKET_EVENT;
//----------------------------------------------------------------------
bool PacketClassify(const uint8_t* data, size_t size, int link, PACKET_EVENT* event);

uint32_t PacketHash(const uint8_t* data, size_t size);

uint32_t PacketLong(const uint8_t* data);
//----------------------------------------------------------------------