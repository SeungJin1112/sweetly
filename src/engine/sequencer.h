#pragma once

#include <stdbool.h>

#include <windows.h>

#include "../bridge/midi.h"
#include "../core/section.h"
#include "../music/arranger.h"
#include "../music/score.h"
#include "../synth/song.h"
#include "../synth/synth.h"

//----------------------------------------------------------------------
enum
{
    SEQUENCER_MAXIMUM_NOTES = 0x0100,
    SEQUENCER_LOG           = 0x0100,
    SEQUENCER_BLOCK         = 0x1000,
    SEQUENCER_SYNTH         = 0x0000,
    SEQUENCER_MIDI          = 0x0001,
    SEQUENCER_PLUCK         = 0x0007
};
//----------------------------------------------------------------------
typedef struct _ACTIVE_NOTE
{
    int target;
    int section;
    int note;
    int remaining;
} ACTIVE_NOTE, *PACTIVE_NOTE;

typedef struct _SEQUENCER
{
    SCORE            score;
    SYNTH*           synth;
    MIDI*            midi;
    SONG*            song;
    CRITICAL_SECTION lock;
    ACTIVE_NOTE      notes [SEQUENCER_MAXIMUM_NOTES];
    NOTE_EVENT       played[SEQUENCER_LOG          ];
    volatile float   levels[SECTION_COUNT          ];
    volatile LONG    hits  [SECTION_COUNT          ];
    volatile LONG    hosts [SECTION_COUNT          ];
    float            mix   [SEQUENCER_BLOCK * 0x02 ];
    float            send  [SEQUENCER_BLOCK        ];
    double           samples_per_tick;
    double           offset;
    double           countdown;
    long long        last;
    int              note_count;
    int              played_count;
    volatile LONG    bar;
    volatile LONG    step;
    int              sub;
    bool             audible;
    bool             ready;
} SEQUENCER, *PSEQUENCER;
//----------------------------------------------------------------------
bool SequencerInit(
    SEQUENCER*   sequencer,
    const SCORE* score,
    SYNTH*       synth,
    MIDI*        midi,
    SONG*        song,
    bool         audible);

void SequencerFree(SEQUENCER* sequencer);

void SequencerRender(void* context, float* out, int frames);

int SequencerPlayed(SEQUENCER* sequencer, NOTE_EVENT* out, int capacity);

void SequencerHit(SEQUENCER* sequencer, int section, unsigned long host);
//----------------------------------------------------------------------