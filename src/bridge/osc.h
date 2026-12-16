#pragma once

#include <stdbool.h>

#include <winsock2.h>

//----------------------------------------------------------------------
typedef struct _OSC
{
    SOCKET             socket;
    struct sockaddr_in target;
    bool               opened;
} OSC, *POSC;
//----------------------------------------------------------------------
bool OscInit(OSC* osc, const char* host, int port);

void OscFree(OSC* osc);

bool OscSendText(OSC* osc, const char* address, const char* text);

bool OscSendFloats(OSC* osc, const char* address, const float* values, int count);
//----------------------------------------------------------------------