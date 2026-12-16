#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <windows.h>

#include "queue.h"

//----------------------------------------------------------------------
enum
{
    CAPTURE_MAXIMUM_DEVICES = 0x10,
    CAPTURE_MAXIMUM_LOCALS  = 0x40
};
//----------------------------------------------------------------------
typedef struct _CAPTURE_DEVICE
{
    struct _CAPTURE* owner;
    void*            handle;
    HANDLE           thread;
    int              link;
    char             name[0x100];
} CAPTURE_DEVICE, *PCAPTURE_DEVICE;

typedef struct _CAPTURE
{
    HMODULE        library;
    PACKET_QUEUE*  queue;
    CAPTURE_DEVICE devices[CAPTURE_MAXIMUM_DEVICES];
    uint32_t       locals [CAPTURE_MAXIMUM_LOCALS ];
    int            device_count;
    int            local_count;
    HANDLE         simulator;
    volatile LONG  running;
    bool           simulated;
} CAPTURE, *PCAPTURE;
//----------------------------------------------------------------------
bool CaptureInit(CAPTURE* capture, PACKET_QUEUE* queue, bool simulate);

void CaptureFree(CAPTURE* capture);

int CaptureList(char* buffer, size_t size);
//----------------------------------------------------------------------