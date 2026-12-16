#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "../core/section.h"

//----------------------------------------------------------------------
enum
{
    SYNTH_VOICES      = 0x0040,
    SYNTH_COMBS       = 0x0004,
    SYNTH_ALLPASSES   = 0x0002,
    SYNTH_COMB_LENGTH = 0x0800,
    SYNTH_PASS_LENGTH = 0x0300
};
//----------------------------------------------------------------------
typedef struct _VOICE
{
    bool     active;
    bool     released;
    bool     pluck;
    int      section;
    int      note;
    int      stage;
    float    frequency;
    float    velocity;
    float    envelope;
    float    attack;
    float    decay;
    float    release;
    float    sustain;
    float    pan;
    float    low  [0x02];
    double   phase[0x03];
    double   time;
    uint32_t noise;
    uint64_t serial;
} VOICE, *PVOICE;

typedef struct _REVERB
{
    float comb      [SYNTH_COMBS    ][SYNTH_COMB_LENGTH];
    float pass      [SYNTH_ALLPASSES][SYNTH_PASS_LENGTH];
    float damp      [SYNTH_COMBS    ];
    int   comb_size [SYNTH_COMBS    ];
    int   pass_size [SYNTH_ALLPASSES];
    int   comb_index[SYNTH_COMBS    ];
    int   pass_index[SYNTH_ALLPASSES];
} REVERB, *PREVERB;

typedef struct _SYNTH
{
    VOICE    voices[SYNTH_VOICES];
    REVERB   reverb[0x02];
    float    meters[SECTION_COUNT];
    float    cutoff[SECTION_COUNT];
    float    rate;
    float    volume;
    uint64_t serial;
} SYNTH, *PSYNTH;
//----------------------------------------------------------------------
void SynthInit(SYNTH* synth, float rate);

void SynthNoteOn(SYNTH* synth, int section, int note, float velocity);

void SynthNoteOff(SYNTH* synth, int section, int note);

void SynthPluck(SYNTH* synth, int section, int note, float velocity, float pan);

void SynthRender(SYNTH* synth, float* out, const float* send, int frames);
//----------------------------------------------------------------------