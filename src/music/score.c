#include "score.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/log.h"

//----------------------------------------------------------------------
typedef struct _CHORD_QUALITY
{
    const char* suffix;
    int         tones[SCORE_MAXIMUM_TONES];
    int         count;
} CHORD_QUALITY, *PCHORD_QUALITY;
//----------------------------------------------------------------------
static const char* const SCORE_DEFAULT =
    "title netorch bloom theme\n"
    "bpm 78\n"
    "bar Dmaj7   A4 - D5 - F#5 - E5 D5\n"
    "bar F#m7    C#5 - - - A4 - - .\n"
    "bar Bm7     D5 - F#5 - A5 - G5 F#5\n"
    "bar Gmaj7   E5 - - - D5 - B4 .\n"
    "bar Em7     G5 - F#5 - E5 - D5 E5\n"
    "bar A7sus4  D5 - - - E5 - - .\n"
    "bar Dmaj7   F#5 - E5 - D5 - C#5 D5\n"
    "bar A7      E5 - - - . . A4 B4\n"
    "bar Gmaj7   D5 - - B4 D5 - F#5 -\n"
    "bar A6      E5 - - C#5 E5 - A5 -\n"
    "bar F#m7    A5 - F#5 - E5 - C#5 -\n"
    "bar Bm7     D5 - - - F#5 - E5 D5\n"
    "bar Em9     B4 - D5 - F#5 - G5 F#5\n"
    "bar A13     E5 - - - C#5 - E5 F#5\n"
    "bar Dmaj9   A5 - - - F#5 - - -\n"
    "bar Dmaj9   E5 - - - - - . .\n";

static const CHORD_QUALITY CHORD_QUALITIES[] =
{
    { "",      { 0x00, 0x04, 0x07, 0x0E, 0x09, 0x13 }, 0x06 },
    { "m",     { 0x00, 0x03, 0x07, 0x0A, 0x0E, 0x13 }, 0x06 },
    { "6",     { 0x00, 0x04, 0x07, 0x09, 0x0E, 0x13 }, 0x06 },
    { "7",     { 0x00, 0x04, 0x07, 0x0A, 0x0E, 0x15 }, 0x06 },
    { "9",     { 0x00, 0x04, 0x07, 0x0A, 0x0E, 0x15 }, 0x06 },
    { "13",    { 0x00, 0x04, 0x07, 0x0A, 0x0E, 0x15 }, 0x06 },
    { "m6",    { 0x00, 0x03, 0x07, 0x09, 0x0E, 0x13 }, 0x06 },
    { "m7",    { 0x00, 0x03, 0x07, 0x0A, 0x0E, 0x11 }, 0x06 },
    { "m9",    { 0x00, 0x03, 0x07, 0x0A, 0x0E, 0x11 }, 0x06 },
    { "maj7",  { 0x00, 0x04, 0x07, 0x0B, 0x0E, 0x15 }, 0x06 },
    { "maj9",  { 0x00, 0x04, 0x07, 0x0B, 0x0E, 0x15 }, 0x06 },
    { "sus2",  { 0x00, 0x02, 0x07, 0x0E, 0x09, 0x13 }, 0x06 },
    { "sus4",  { 0x00, 0x05, 0x07, 0x0A, 0x0E, 0x13 }, 0x06 },
    { "7sus4", { 0x00, 0x05, 0x07, 0x0A, 0x0E, 0x15 }, 0x06 },
    { "m7b5",  { 0x00, 0x03, 0x06, 0x0A, 0x0E, 0x11 }, 0x06 },
    { "dim",   { 0x00, 0x03, 0x06, 0x09, 0x0E, 0x11 }, 0x06 }
};
//----------------------------------------------------------------------
static int PitchClass(char letter)
{
    switch (letter)
    {
    case 'C': return 0x00;
    case 'D': return 0x02;
    case 'E': return 0x04;
    case 'F': return 0x05;
    case 'G': return 0x07;
    case 'A': return 0x09;
    case 'B': return 0x0B;
    default:  return -0x01;
    }
}

static const char* Accidental(const char* text, int* pitch)
{
    if (*text == '#')
    {
        *pitch += 0x01;
        return text + 0x01;
    }

    if (*text == 'b')
    {
        *pitch -= 0x01;
        return text + 0x01;
    }

    return text;
}

static bool NoteParse(const char* text, int* note)
{
    if (strcmp(text, "-") == 0x00) return (*note = SCORE_HOLD), true;
    if (strcmp(text, ".") == 0x00) return (*note = SCORE_REST), true;

    int pitch = PitchClass(text[0x00]);
    if (pitch < 0x00)
    {
        Log("[score] invalid note: %s", text);
        return false;
    }

    const char* rest = Accidental(text + 0x01, &pitch);
    char*       end  = NULL;
    const long  oct  = strtol(rest, &end, 0x0A);

    if (end == rest || *end != 0x00)
    {
        Log("[score] invalid octave: %s", text);
        return false;
    }

    *note = (int)(oct + 0x01) * 0x0C + pitch;
    return true;
}

static bool ChordParse(const char* text, CHORD* chord)
{
    int pitch = PitchClass(text[0x00]);
    if (pitch < 0x00)
    {
        Log("[score] invalid chord root: %s", text);
        return false;
    }

    const char* suffix = Accidental(text + 0x01, &pitch);
    char        quality[0x10];

    snprintf(quality, sizeof(quality), "%s", suffix);

    char* slash = strchr(quality, '/');
    if (slash != NULL)
        *slash = 0x00;

    for (size_t i = 0x00; i < sizeof(CHORD_QUALITIES) / sizeof(CHORD_QUALITIES[0x00]); i++)
    {
        if (strcmp(CHORD_QUALITIES[i].suffix, quality) != 0x00)
            continue;

        chord->root       = (pitch + 0x0C) % 0x0C;
        chord->tone_count = CHORD_QUALITIES[i].count;
        memcpy(chord->tones, CHORD_QUALITIES[i].tones, sizeof(chord->tones));
        snprintf(chord->name, sizeof(chord->name), "%s", text);
        return true;
    }

    Log("[score] unknown chord quality: %s", text);
    return false;
}

static bool LineParse(SCORE* score, char* line)
{
    char* context = NULL;
    char* word    = strtok_s(line, " \t\r", &context);

    if (word == NULL)
        return true;

    if (word[0x00] == '#')
        return true;

    if (strcmp(word, "title") == 0x00)
    {
        const char* rest = strtok_s(NULL, "\r", &context);
        snprintf(score->title, sizeof(score->title), "%s", (rest != NULL) ? rest : "");
        return true;
    }

    if (strcmp(word, "bpm") == 0x00)
    {
        const char* value = strtok_s(NULL, " \t\r", &context);
        score->tempo = (value != NULL) ? atof(value) : 0.0;
        score->bpm   = (int)(score->tempo + 0.5);
        if (score->bpm < 0x28 || score->bpm > 0xC8)
        {
            Log("[score] bpm out of range");
            return false;
        }
        return true;
    }

    if (strcmp(word, "offset") == 0x00)
    {
        const char* value = strtok_s(NULL, " \t\r", &context);
        score->offset = (value != NULL) ? atof(value) : 0.0;
        if (score->offset < 0.0)
        {
            Log("[score] negative offset");
            return false;
        }
        return true;
    }

    if (strcmp(word, "anchor") == 0x00)
    {
        const char* value = strtok_s(NULL, " \t\r", &context);
        score->anchor = (value != NULL) ? atoi(value) - 0x01 : 0x00;
        return true;
    }

    if (strcmp(word, "piano") == 0x00)
    {
        const char* value = strtok_s(NULL, " \t\r", &context);
        const char* colon = (value != NULL) ? strchr(value, ':') : NULL;
        const char* tail  = (colon != NULL) ? strchr(colon + 0x01, ':') : NULL;
        const int   tick  = (colon != NULL) ? atoi(colon + 0x01) : -0x01;
        const int   hold  = (tail  != NULL) ? atoi(tail  + 0x01) : SCORE_TICKS / 0x04;
        const int   unit  = (value == NULL || tick < 0x00 || tick >= SCORE_TICKS) ? -0x01 : atoi(value) * SCORE_TICKS + tick;

        if (unit < 0x00 || unit >= SCORE_LOOP || hold < 0x01 || hold > 0xFF)
        {
            Log("[score] piano unit out of range");
            return false;
        }

        if (unit / SCORE_TICKS + 0x01 > score->length)
            score->length = unit / SCORE_TICKS + 0x01;

        for (const char* token = strtok_s(NULL, " \t\r", &context); token != NULL; token = strtok_s(NULL, " \t\r", &context))
        {
            int note;

            if (score->piles[unit] >= SCORE_PILE)
                break;
            if (NoteParse(token, &note) == false || note < 0x00)
                return false;

            score->sheet[unit][score->piles[unit]] = (unsigned char)note;
            score->hold [unit][score->piles[unit]] = (unsigned char)hold;
            score->piles[unit]++;
        }

        score->piano = true;
        return true;
    }

    static const char* DRUMS[SCORE_DRUMS] = { "kick", "snare", "hats" };

    for (int drum = 0x00; drum < SCORE_DRUMS; drum++)
    {
        if (strcmp(word, DRUMS[drum]) != 0x00)
            continue;

        const char* value   = strtok_s(NULL, " \t\r", &context);
        const char* pattern = strtok_s(NULL, " \t\r", &context);
        const int   loop    = (value != NULL) ? atoi(value) : -0x01;

        if (loop < 0x00 || loop >= SCORE_LOOP_BARS || pattern == NULL || strlen(pattern) != SCORE_STEPS)
        {
            Log("[score] invalid %s pattern", word);
            return false;
        }

        memcpy(score->groove[drum][loop], pattern, SCORE_STEPS);
        score->drums = true;
        return true;
    }

    if (strcmp(word, "calm") == 0x00)
    {
        for (const char* token = strtok_s(NULL, " \t\r", &context); token != NULL; token = strtok_s(NULL, " \t\r", &context))
        {
            const int bar = atoi(token);

            if (bar < 0x00 || bar >= SCORE_SHEET_BARS)
            {
                Log("[score] calm bar out of range");
                return false;
            }

            score->calm[bar] = true;
        }
        return true;
    }

    if (strcmp(word, "bar") != 0x00)
    {
        Log("[score] unknown keyword: %s", word);
        return false;
    }

    if (score->bar_count >= SCORE_MAXIMUM_BARS)
    {
        Log("[score] too many bars");
        return false;
    }

    const int   bar  = score->bar_count;
    const char* name = strtok_s(NULL, " \t\r", &context);

    if (name == NULL)
    {
        Log("[score] bar without chord");
        return false;
    }

    if (ChordParse(name, &score->chords[bar]) == false)
        return false;

    for (int i = 0x00; i < SCORE_EIGHTHS; i++)
    {
        const char* token = strtok_s(NULL, " \t\r", &context);

        score->melody[bar][i] = SCORE_HOLD;
        if (token == NULL)
            continue;

        if (NoteParse(token, &score->melody[bar][i]) == false)
            return false;
    }

    score->bar_count++;
    return true;
}
//----------------------------------------------------------------------
bool ScoreParse(SCORE* score, const char* text)
{
    const size_t length = strlen(text);
    char*        copy   = (char*)malloc(length + 0x01);
    char*        line   = NULL;
    bool         ok     = true;

    if (copy == NULL)
    {
        Log("[score] out of memory");
        return false;
    }

    memcpy(copy, text, length + 0x01);
    memset(score, 0x00, sizeof(SCORE));
    score->bpm   = 0x4E;
    score->tempo = 78.0;

    line = copy;
    while (line != NULL && ok)
    {
        char* next = strchr(line, '\n');
        if (next != NULL)
            *next++ = 0x00;

        ok   = LineParse(score, line);
        line = next;
    }

    free(copy);

    if (ok == false)
        return false;

    if (score->bar_count <= 0x00)
    {
        Log("[score] score has no bars");
        return false;
    }

    return true;
}

bool ScoreLoad(SCORE* score, const char* path)
{
    if (path == NULL || path[0x00] == 0x00)
        return ScoreParse(score, SCORE_DEFAULT);

    FILE* file = fopen(path, "rb");
    if (file == NULL)
    {
        Log("[score] score file not found, using built-in theme");
        return ScoreParse(score, SCORE_DEFAULT);
    }

    static char  text[0x10000];
    const size_t size = fread(text, 0x01, sizeof(text) - 0x01, file);

    fclose(file);
    text[size] = 0x00;

    if (ScoreParse(score, text) == false)
    {
        Log("[score] score file invalid, using built-in theme");
        return ScoreParse(score, SCORE_DEFAULT);
    }

    return true;
}

static int SheetBar(const SCORE* score, int bar)
{
    const int length = (score->length > 0x00) ? score->length : SCORE_LOOP_BARS;

    return ((bar - score->anchor) % length + length) % length;
}

bool ScoreCalm(const SCORE* score, int bar)
{
    return score->calm[SheetBar(score, bar)];
}

int ScorePile(const SCORE* score, int bar, int tick, int* notes, int* lengths)
{
    const int unit  = SheetBar(score, bar) * SCORE_TICKS + tick;
    const int count = score->piles[unit];

    for (int i = 0x00; i < count; i++)
    {
        notes  [i] = score->sheet[unit][i];
        lengths[i] = score->hold [unit][i];
    }

    return count;
}

char ScoreHit(const SCORE* score, int drum, int bar, int step)
{
    const int  loop = ((bar - score->anchor) % SCORE_LOOP_BARS + SCORE_LOOP_BARS) % SCORE_LOOP_BARS;
    const char hit  = score->groove[drum][loop][step];

    return (hit == 'x' || hit == 'o') ? hit : '.';
}

const CHORD* ScoreChord(const SCORE* score, int bar)
{
    return &score->chords[bar % score->bar_count];
}