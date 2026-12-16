#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <windows.h>

#include "../core/section.h"
#include "packet.h"

//----------------------------------------------------------------------
enum
{
    QUEUE_CAPACITY = 0x2000
};
//----------------------------------------------------------------------
typedef struct _PACKET_QUEUE
{
    CRITICAL_SECTION lock;
    PACKET_EVENT     items [QUEUE_CAPACITY];
    volatile LONG    totals[PROTOCOL_COUNT];
    size_t           head;
    size_t           count;
    bool             ready;
} PACKET_QUEUE, *PPACKET_QUEUE;
//----------------------------------------------------------------------
bool QueueInit(PACKET_QUEUE* queue);

void QueueFree(PACKET_QUEUE* queue);

void QueuePush(PACKET_QUEUE* queue, const PACKET_EVENT* event);

size_t QueueDrain(PACKET_QUEUE* queue, PACKET_EVENT* out, size_t capacity);
//----------------------------------------------------------------------