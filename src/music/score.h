#pragma once

#include <stdbool.h>

//----------------------------------------------------------------------
enum
{
    SCORE_MAXIMUM_BARS  = 0x80,
    SCORE_MAXIMUM_TONES = 0x06,
    SCORE_STEPS         = 0x10,
    SCORE_EIGHTHS       = 0x08,
    SCORE_SUB           = 0x03,
    SCORE_TICKS         = 0x30,
    SCORE_LOOP_BARS     = 0x04,
    SCORE_SHEET_BARS    = 0x40,
    SCORE_LOOP          = 0xC00,
    SCORE_PILE          = 0x08,
    SCORE_DRUMS         = 0x03
};

enum
{
    SCORE_HOLD = -0x01,
    SCORE_REST = -0x02
};
//----------------------------------------------------------------------
typedef struct _CHORD
{
    int  root;
    int  tones[SCORE_MAXIMUM_TONES];
    int  tone_count;
    char name [0x10];
} CHORD, *PCHORD;

typedef struct _SCORE
{
    char   title [0x40];
    double offset;
    double tempo;
    int    bpm;
    int    bar_count;
    CHORD  chords[SCORE_MAXIMUM_BARS];
    int    melody[SCORE_MAXIMUM_BARS][SCORE_EIGHTHS];
    unsigned char sheet[SCORE_LOOP][SCORE_PILE];
    unsigned char hold [SCORE_LOOP][SCORE_PILE];
    unsigned char piles[SCORE_LOOP];
    char   groove[SCORE_DRUMS][SCORE_LOOP_BARS][SCORE_STEPS];
    bool   calm  [SCORE_SHEET_BARS];
    int    length;
    int    anchor;
    bool   piano;
    bool   drums;
} SCORE, *PSCORE;
//----------------------------------------------------------------------
bool ScoreLoad(SCORE* score, const char* path);

bool ScoreParse(SCORE* score, const char* text);

const CHORD* ScoreChord(const SCORE* score, int bar);

int ScorePile(const SCORE* score, int bar, int tick, int* notes, int* lengths);

char ScoreHit(const SCORE* score, int drum, int bar, int step);

bool ScoreCalm(const SCORE* score, int bar);
//----------------------------------------------------------------------