#include "queue.h"

#include <string.h>

bool QueueInit(PACKET_QUEUE* queue)
{
    memset(queue, 0x00, sizeof(PACKET_QUEUE));
    InitializeCriticalSection(&queue->lock);

    queue->head  = 0x00;
    queue->count = 0x00;
    queue->ready = true;

    return true;
}

void QueueFree(PACKET_QUEUE* queue)
{
    if (queue->ready == false)
        return;

    DeleteCriticalSection(&queue->lock);
    queue->ready = false;
}

void QueuePush(PACKET_QUEUE* queue, const PACKET_EVENT* event)
{
    if (event->protocol >= 0x00 && event->protocol < PROTOCOL_COUNT)
        InterlockedIncrement(&queue->totals[event->protocol]);

    EnterCriticalSection(&queue->lock);

    if (queue->count < QUEUE_CAPACITY)
    {
        queue->items[(queue->head + queue->count) % QUEUE_CAPACITY] = *event;
        queue->count++;
    }

    LeaveCriticalSection(&queue->lock);
}

size_t QueueDrain(PACKET_QUEUE* queue, PACKET_EVENT* out, size_t capacity)
{
    size_t count = 0x00;

    EnterCriticalSection(&queue->lock);

    while (queue->count > 0x00 && count < capacity)
    {
        out[count] = queue->items[queue->head];
        count++;

        queue->head = (queue->head + 0x01) % QUEUE_CAPACITY;
        queue->count--;
    }

    LeaveCriticalSection(&queue->lock);
    return count;
}