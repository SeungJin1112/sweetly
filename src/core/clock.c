#include "clock.h"

#include <windows.h>

double ClockNow(void)
{
    static LARGE_INTEGER frequency = { 0x00 };
    LARGE_INTEGER        counter;

    if (frequency.QuadPart == 0x00)
        QueryPerformanceFrequency(&frequency);

    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart / (double)frequency.QuadPart;
}

uint32_t ClockRandom(uint32_t* seed)
{
    uint32_t x = (*seed != 0x00) ? *seed : 0x9E3779B9;

    x ^= (x << 0x0D);
    x ^= (x >> 0x11);
    x ^= (x << 0x05);

    *seed = x;
    return x;
}

float ClockUniform(uint32_t* seed)
{
    return (float)(ClockRandom(seed) >> 0x08) / 16777216.0f;
}