#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../core/section.h"

//----------------------------------------------------------------------
enum
{
    SONG_CHANNELS = 0x0004,
    SONG_FILTERS  = 0x0005,
    SONG_SLICE    = 0x2000
};
//----------------------------------------------------------------------
typedef struct _SONG_FILTER
{
    float b0;
    float b1;
    float b2;
    float a1;
    float a2;
    float z[0x02][0x02][0x02];
} SONG_FILTER, *PSONG_FILTER;

typedef struct _SONG_BAND
{
    float gain;
    float tone;
    float low  [0x02][0x02];
    float slice[SONG_SLICE][0x02];
} SONG_BAND, *PSONG_BAND;

typedef struct _SONG
{
    int16_t*    data;
    size_t      frames;
    size_t      position;
    SONG_FILTER filters[SONG_FILTERS ];
    SONG_BAND   bands  [SECTION_COUNT];
    float       meters [SECTION_COUNT];
    double      offset;
    double      step;
    float       rate;
    float       smooth;
    bool        loaded;
} SONG, *PSONG;
//----------------------------------------------------------------------
bool SongLoad(SONG* song, const char* path, float rate);

void SongFree(SONG* song);

void SongSync(SONG* song, double offset, double step);

void SongRender(SONG* song, const volatile float* levels, float* out, float* send, int frames);

double SongSeconds(const SONG* song, float rate);
//----------------------------------------------------------------------