#pragma once

#include "score.h"

//----------------------------------------------------------------------
enum
{
    ARRANGER_MAXIMUM_EVENTS = 0x40,
    PERCUSSION_KICK         = 0x24,
    PERCUSSION_SNARE        = 0x26,
    PERCUSSION_SHAKER       = 0x2A,
    PERCUSSION_CYMBAL       = 0x31
};
//----------------------------------------------------------------------
typedef struct _NOTE_EVENT
{
    int   section;
    int   note;
    float velocity;
    int   length;
} NOTE_EVENT, *PNOTE_EVENT;
//----------------------------------------------------------------------
int ArrangerDensity(float level);

int ArrangerStep(
    const SCORE* score,
    int          bar,
    int          tick,
    const float* levels,
    NOTE_EVENT*  events,
    int          capacity);
//----------------------------------------------------------------------