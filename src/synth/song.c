#include "song.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/log.h"

static const float SONG_CROSSOVER[SONG_FILTERS ] = { 250.0f, 1500.0f, 5000.0f, 200.0f,  4000.0f                     };
static const float SONG_FLOOR    [SECTION_COUNT] = { 0.10f,  0.00f,   0.00f,   0.00f,   0.00f,   0.00f,   0.00f    };
static const float SONG_DARK     [SECTION_COUNT] = { 420.0f, 90.0f,   110.0f,  1400.0f, 600.0f,  2500.0f, 3500.0f  };
static const float SONG_SEND     [SECTION_COUNT] = { 0.90f,  0.00f,   0.00f,   0.70f,   0.45f,   0.20f,   1.00f    };
static const float SONG_LEVEL                    = 0.90f;
static const float SONG_BOTTOM                   = 0.12f;
static const float SONG_ATTACK                   = 0.004f;
static const float SONG_TOP                      = 20000.0f;
static const int   SONG_EDGE                     = 0x60;
static const int   SONG_PHRASE                   = 0x08;
static const int   SONG_RECORD                   = 0x0C;

enum
{
    SONG_BASS   = 0x00,
    SONG_CHORDS = 0x01,
    SONG_LEAD   = 0x02,
    SONG_KICK   = 0x03,
    SONG_SNARE  = 0x04
};
//----------------------------------------------------------------------
typedef struct _SONG_SHAPE
{
    float gain;
    float tone;
    float bright;
    float open;
    float tau;
    float span;
    float stutter;
    float send;
} SONG_SHAPE, *PSONG_SHAPE;
//----------------------------------------------------------------------
static uint32_t ReadLittle(const uint8_t* data, int size)
{
    uint32_t value = 0x00;

    for (int i = size - 0x01; i >= 0x00; i--)
    {
        value = (value << 0x08) | data[i];
    }

    return value;
}

static float Smooth(float edge0, float edge1, float x)
{
    const float t = fminf(fmaxf((x - edge0) / (edge1 - edge0), 0.0f), 1.0f);

    return t * t * (3.0f - 2.0f * t);
}

static void FilterInit(SONG_FILTER* filter, float frequency, float rate)
{
    const float omega = 6.2831853f * frequency / rate;
    const float alpha = sinf(omega) / (2.0f * 0.70710678f);
    const float cosw  = cosf(omega);
    const float norm  = 1.0f + alpha;

    memset(filter, 0x00, sizeof(SONG_FILTER));

    filter->b0 = (1.0f - cosw) * 0.5f / norm;
    filter->b1 = (1.0f - cosw)        / norm;
    filter->b2 = (1.0f - cosw) * 0.5f / norm;
    filter->a1 = -2.0f * cosw         / norm;
    filter->a2 = (1.0f - alpha)       / norm;
}

static float FilterProcess(SONG_FILTER* filter, int channel, float input)
{
    float value = input;

    for (int stage = 0x00; stage < 0x02; stage++)
    {
        float*      z      = filter->z[channel][stage];
        const float output = filter->b0 * value + z[0x00];

        z[0x00] = filter->b1 * value - filter->a1 * output + z[0x01];
        z[0x01] = filter->b2 * value - filter->a2 * output;
        value   = output;
    }

    return value;
}

static bool WaveParse(SONG* song, const uint8_t* bytes, size_t size)
{
    size_t         offset   = 0x0C;
    int            channels = 0x00;
    int            bits     = 0x00;
    const uint8_t* samples  = NULL;
    size_t         length   = 0x00;

    if (size < 0x0C)
    {
        Log("[song] stems file too small");
        return false;
    }

    if (memcmp(bytes, "RIFF", 0x04) != 0x00)
    {
        Log("[song] riff header missing");
        return false;
    }

    if (memcmp(bytes + 0x08, "WAVE", 0x04) != 0x00)
    {
        Log("[song] wave header missing");
        return false;
    }

    while (offset + 0x08 <= size)
    {
        const uint8_t* chunk     = bytes + offset;
        const size_t   chunkSize = ReadLittle(chunk + 0x04, 0x04);

        if (memcmp(chunk, "fmt ", 0x04) == 0x00 && chunkSize >= 0x10)
        {
            channels = (int)ReadLittle(chunk + 0x0A, 0x02);
            bits     = (int)ReadLittle(chunk + 0x16, 0x02);
        }

        if (memcmp(chunk, "data", 0x04) == 0x00)
        {
            samples = chunk + 0x08;
            length  = (chunkSize < size - offset - 0x08) ? chunkSize : size - offset - 0x08;
        }

        offset += 0x08 + chunkSize + (chunkSize & 0x01);
    }

    if (channels != SONG_CHANNELS || bits != 0x10)
    {
        Log("[song] stems must be 4 channel 16 bit");
        return false;
    }

    if (samples == NULL)
    {
        Log("[song] wave data chunk missing");
        return false;
    }

    song->frames = length / (SONG_CHANNELS * sizeof(int16_t));
    song->data   = (int16_t*)malloc(song->frames * SONG_CHANNELS * sizeof(int16_t));
    if (song->data == NULL)
    {
        Log("[song] out of memory");
        return false;
    }

    memcpy(song->data, samples, song->frames * SONG_CHANNELS * sizeof(int16_t));
    return true;
}
//----------------------------------------------------------------------
static void Shape(const SONG* song, const volatile float* levels, SONG_SHAPE* shapes)
{
    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        const float level     = fminf(fmaxf(levels[s], 0.0f), 1.0f);
        const float frequency = SONG_DARK[s] * powf(SONG_TOP / SONG_DARK[s], powf(level, 0.6f));
        SONG_SHAPE* shape     = &shapes[s];

        shape->gain    = fmaxf(SONG_FLOOR[s], powf(level, 0.8f));
        shape->tone    = 1.0f - expf(-6.2831853f * fminf(frequency, song->rate * 0.45f) / song->rate);
        shape->bright  = Smooth(0.75f, 1.00f, level);
        shape->open    = Smooth(0.45f, 0.85f, level);
        shape->tau     = 0.18f + 0.50f * level;
        shape->span    = (level < 0.2f) ? 2.0f : 1.0f;
        shape->stutter = Smooth(0.80f, 0.95f, level);
        shape->send    = SONG_SEND[s] * level * level;
    }
}

static void Split(const int16_t* frame, SONG* song, int channel, float* bands)
{
    const float whole = (float)frame[channel       ] / 32768.0f;
    const float drums = (float)frame[channel + 0x02] / 32768.0f;
    const float tonal = whole - drums;

    bands[SECTION_BASS  ] = FilterProcess(&song->filters[SONG_BASS  ], channel, tonal);
    bands[SECTION_CHORDS] = FilterProcess(&song->filters[SONG_CHORDS], channel, tonal - bands[SECTION_BASS]);
    bands[SECTION_LEAD  ] = FilterProcess(&song->filters[SONG_LEAD  ], channel, tonal - bands[SECTION_BASS] - bands[SECTION_CHORDS]);
    bands[SECTION_AIR   ] = tonal - bands[SECTION_BASS] - bands[SECTION_CHORDS] - bands[SECTION_LEAD];
    bands[SECTION_KICK  ] = FilterProcess(&song->filters[SONG_KICK  ], channel, drums);
    bands[SECTION_SNARE ] = FilterProcess(&song->filters[SONG_SNARE ], channel, drums - bands[SECTION_KICK]);
    bands[SECTION_HATS  ] = drums - bands[SECTION_KICK] - bands[SECTION_SNARE];
}
//----------------------------------------------------------------------
bool SongLoad(SONG* song, const char* path, float rate)
{
    memset(song, 0x00, sizeof(SONG));

    song->data     = NULL;
    song->frames   = 0x00;
    song->position = 0x00;
    song->rate     = rate;
    song->step     = (double)rate * 0.125;
    song->offset   = 0.0;
    song->smooth   = 1.0f - expf(-1.0f / (0.08f * rate));
    song->loaded   = false;

    for (int i = 0x00; i < SONG_FILTERS; i++)
    {
        FilterInit(&song->filters[i], SONG_CROSSOVER[i], rate);
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        song->bands[s].tone = 1.0f;
    }

    if (path == NULL || path[0x00] == 0x00 || strcmp(path, "none") == 0x00)
        return false;

    FILE* file = fopen(path, "rb");
    if (file == NULL)
    {
        Log("[song] stems file not found, orchestra only");
        return false;
    }

    fseek(file, 0x00, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0x00, SEEK_SET);

    uint8_t* bytes = (uint8_t*)malloc((size_t)size);
    if (bytes == NULL)
    {
        Log("[song] out of memory");
        fclose(file);
        return false;
    }

    const size_t read = fread(bytes, 0x01, (size_t)size, file);
    fclose(file);

    if (read != (size_t)size)
    {
        Log("[song] failed to read stems file");
        free(bytes);
        return false;
    }

    song->loaded = WaveParse(song, bytes, read);
    free(bytes);

    if (song->loaded)
        Log("[song] stems loaded: %.1f s", (double)song->frames / (double)rate);

    return song->loaded;
}

void SongFree(SONG* song)
{
    free(song->data);
    song->data   = NULL;
    song->loaded = false;
}

void SongSync(SONG* song, double offset, double step)
{
    song->offset = offset;
    song->step   = step;
}

void SongRender(SONG* song, const volatile float* levels, float* out, float* send, int frames)
{
    SONG_SHAPE shapes[SECTION_COUNT];
    float      sums  [SECTION_COUNT];

    if (song->loaded == false)
        return;

    Shape(song, levels, shapes);
    memset(sums, 0x00, sizeof(sums));

    const double beatFrames = song->step * 4.0;
    const int    stepFrames = (int)song->step;

    for (int f = 0x00; f < frames; f++)
    {
        const int16_t*  frame    = song->data + song->position * SONG_CHANNELS;
        const double    relative = (double)song->position - song->offset;
        const long long index    = (long long)floor(relative / song->step);
        const long long bar      = (long long)floor((double)index / 16.0);
        const int       step     = (int)(index - bar * 0x10);
        const int       inside   = (int)(relative - (double)index * song->step);
        const float     beat     = (float)(((double)step * song->step + (double)inside) / beatFrames);
        const bool      fill     = ((bar % SONG_PHRASE) + SONG_PHRASE) % SONG_PHRASE == SONG_PHRASE - 0x01 && step > SONG_RECORD;
        const bool      record   = step == SONG_RECORD && inside < SONG_SLICE;
        const int       repeat   = (inside < SONG_SLICE && inside < stepFrames) ? inside : SONG_SLICE - 0x01;
        const float     edge     = fminf(1.0f, fminf((float)repeat, (float)(stepFrames - repeat)) / (float)SONG_EDGE);
        float           gates[SECTION_COUNT];
        float           bands[0x02][SECTION_COUNT];

        for (int s = 0x00; s < SECTION_COUNT; s++)
        {
            const SONG_SHAPE* shape   = &shapes[s];
            SONG_BAND*        band    = &song->bands[s];
            const float       since   = fmodf(beat, shape->span);
            const float       seconds = since * (float)beatFrames / song->rate;
            const float       pulse   = fminf(1.0f, seconds / SONG_ATTACK) * expf(-since / shape->tau);

            band->gain += (shape->gain - band->gain) * song->smooth;
            band->tone += (shape->tone - band->tone) * song->smooth;
            gates[s]    = shape->open + (1.0f - shape->open) * (SONG_BOTTOM + (1.0f - SONG_BOTTOM) * pulse);
        }

        Split(frame, song, 0x00, bands[0x00]);
        Split(frame, song, 0x01, bands[0x01]);

        for (int c = 0x00; c < 0x02; c++)
        {
            float mix = 0.0f;
            float wet = 0.0f;

            for (int s = 0x00; s < SECTION_COUNT; s++)
            {
                const SONG_SHAPE* shape = &shapes[s];
                SONG_BAND*        band  = &song->bands[s];
                const float       input = bands[c][s];
                const float       first = band->low[c][0x00] += band->tone * (input - band->low[c][0x00]);
                const float       dark  = band->low[c][0x01] += band->tone * (first - band->low[c][0x01]);
                float             value = (dark + (input - dark) * shape->bright) * gates[s];

                if (record)
                    band->slice[inside][c] = value;

                if (fill && shape->stutter > 0.0f)
                    value += (band->slice[repeat][c] * edge - value) * shape->stutter;

                value   *= band->gain;
                mix     += value;
                wet     += value * shape->send;
                sums[s] += fabsf(value);
            }

            out[f * 0x02 + c] += mix * SONG_LEVEL;
            send[f]           += wet * SONG_LEVEL * 0.5f;
        }

        song->position++;
        if (song->position >= song->frames)
            song->position = 0x00;
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        const float average = (frames > 0x00) ? sums[s] / (float)(frames * 0x02) : 0.0f;
        song->meters[s] = song->meters[s] * 0.8f + average * 6.0f * 0.2f;
    }
}

double SongSeconds(const SONG* song, float rate)
{
    return (double)song->position / (double)rate;
}