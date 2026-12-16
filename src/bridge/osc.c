#include "osc.h"

#include <stdlib.h>
#include <string.h>

#include <ws2tcpip.h>

#include "../core/log.h"

enum
{
    OSC_MAXIMUM = 0xFF00
};

static size_t Pad(size_t size)
{
    return (size + 0x04) & ~(size_t)0x03;
}

bool OscInit(OSC* osc, const char* host, int port)
{
    WSADATA data;

    memset(osc, 0x00, sizeof(OSC));
    osc->socket = INVALID_SOCKET;
    osc->opened = false;

    if (WSAStartup(MAKEWORD(0x02, 0x02), &data) != 0x00)
    {
        Log("[osc] winsock startup failed");
        return false;
    }

    osc->socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (osc->socket == INVALID_SOCKET)
    {
        Log("[osc] failed to create socket");
        WSACleanup();
        return false;
    }

    osc->target.sin_family = AF_INET;
    osc->target.sin_port   = htons((u_short)port);

    if (inet_pton(AF_INET, host, &osc->target.sin_addr) != 0x01)
    {
        Log("[osc] invalid host address");
        closesocket(osc->socket);
        WSACleanup();
        return false;
    }

    osc->opened = true;
    return true;
}

void OscFree(OSC* osc)
{
    if (osc->opened == false)
        return;

    closesocket(osc->socket);
    WSACleanup();
    osc->opened = false;
}

bool OscSendText(OSC* osc, const char* address, const char* text)
{
    if (osc->opened == false)
        return false;

    const size_t name   = strlen(address);
    const size_t length = strlen(text);
    const size_t total  = Pad(name) + 0x04 + Pad(length);

    if (total > OSC_MAXIMUM)
    {
        Log("[osc] message too large");
        return false;
    }

    char* packet = (char*)calloc(total, 0x01);
    if (packet == NULL)
    {
        Log("[osc] out of memory");
        return false;
    }

    memcpy(packet,                    address, name  );
    memcpy(packet + Pad(name),        ",s",    0x02  );
    memcpy(packet + Pad(name) + 0x04, text,    length);

    const int sent = sendto(osc->socket, packet, (int)total, 0x00, (const struct sockaddr*)&osc->target, sizeof(osc->target));
    free(packet);

    if (sent == SOCKET_ERROR)
    {
        Log("[osc] send failed");
        return false;
    }

    return true;
}

bool OscSendFloats(OSC* osc, const char* address, const float* values, int count)
{
    char packet[0x200];

    if (osc->opened == false || count < 0x01 || count > 0x10)
        return false;

    const size_t name  = strlen(address);
    const size_t tags  = Pad((size_t)count + 0x01);
    const size_t total = Pad(name) + tags + (size_t)count * 0x04;

    if (total > sizeof(packet))
        return false;

    memset(packet, 0x00, total);
    memcpy(packet, address, name);
    packet[Pad(name)] = ',';

    for (int i = 0x00; i < count; i++)
    {
        u_long bits;

        memcpy(&bits, &values[i], sizeof(bits));
        bits = htonl(bits);

        packet[Pad(name) + 0x01 + (size_t)i] = 'f';
        memcpy(packet + Pad(name) + tags + (size_t)i * 0x04, &bits, sizeof(bits));
    }

    return sendto(osc->socket, packet, (int)total, 0x00, (const struct sockaddr*)&osc->target, sizeof(osc->target)) != SOCKET_ERROR;
}