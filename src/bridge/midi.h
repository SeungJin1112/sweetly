#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "osc.h"

#include <windows.h>
#include <mmsystem.h>

//----------------------------------------------------------------------
enum
{
    MIDI_VOICES = 0x10,
    MIDI_ROWS   = 0x08,
    MIDI_PORT   = 0x1B59
};
//----------------------------------------------------------------------
typedef struct _MIDI_ROW
{
    int   notes [MIDI_VOICES];
    float pitch [MIDI_VOICES];
    float gate  [MIDI_VOICES];
    float weight[MIDI_VOICES];
    int   stamp [MIDI_VOICES];
    bool  fresh [MIDI_VOICES];
    int   dirty;
    int   clock;
    int   count;
} MIDI_ROW, *PMIDI_ROW;

typedef struct _MIDI
{
    HMIDIOUT device;
    OSC      link;
    MIDI_ROW rows    [MIDI_ROWS];
    bool     opened;
    char     name    [0x40];
    int      controls[0x10];
    int      sent    [MIDI_ROWS];
} MIDI, *PMIDI;
//----------------------------------------------------------------------
bool MidiInit(MIDI* midi, const char* match);

void MidiFree(MIDI* midi);

void MidiNoteOn(MIDI* midi, int channel, int note, int velocity);

void MidiNoteOff(MIDI* midi, int channel, int note);

void MidiFlush(MIDI* midi);

void MidiControl(MIDI* midi, int channel, int control, int value);

int MidiList(char* buffer, size_t size);
//----------------------------------------------------------------------