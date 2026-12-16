#include "engine.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

#include "../bridge/midi.h"
#include "../capture/capture.h"
#include "../capture/queue.h"
#include "../core/clock.h"
#include "../core/log.h"
#include "../core/section.h"
#include "../music/score.h"
#include "../synth/audio.h"
#include "../synth/song.h"
#include "../synth/synth.h"
#include "sequencer.h"

//----------------------------------------------------------------------
enum
{
    ENGINE_PENDING  = 0x0400,
    ENGINE_PACKETS  = 0x0100,
    ENGINE_NOTES    = 0x0080,
    ENGINE_INTERVAL = 0x0010
};

static const float  ENGINE_FLOOR[SECTION_COUNT] = {  0.12f,  0.00f,  0.00f, 0.00f, 0.00f, 0.00f, 0.00f };
static const double ENGINE_FULL [SECTION_COUNT] = {  40.0,   40.0,  20.0,  20.0,  10.0,  4.0,   4.0   };
static const double ENGINE_RISE                 = 0.25;
static const double ENGINE_FALL                 = 2.00;
static const double ENGINE_WINDOW               = 0.80;
static const double ENGINE_MEMORY               = 30.0;
//----------------------------------------------------------------------
typedef struct _ENGINE
{
    PACKET_QUEUE     queue;
    CAPTURE          capture;
    SYNTH            synth;
    SONG             song;
    MIDI             midi;
    SEQUENCER        sequencer;
    AUDIO            audio;
    CRITICAL_SECTION lock;
    PACKET_EVENT     drain  [QUEUE_CAPACITY];
    PACKET_EVENT     pending[ENGINE_PENDING];
    LONG             totals [PROTOCOL_COUNT];
    double           traffic[PROTOCOL_COUNT];
    double           rates  [SECTION_COUNT ];
    double           peaks  [SECTION_COUNT ];
    float            levels [SECTION_COUNT ];
    int              pending_count;
    HANDLE           conductor;
    volatile LONG    running;
} ENGINE, *PENGINE;
//----------------------------------------------------------------------
static ENGINE* gEngine = NULL;

static void Append(char* buffer, int size, int* used, const char* format, ...)
{
    va_list args;

    if (*used >= size - 0x01)
        return;

    va_start(args, format);
    const int written = vsnprintf(buffer + *used, (size_t)(size - *used), format, args);
    va_end(args);

    if (written < 0x00)
        return;

    *used = (*used + written < size - 0x01) ? *used + written : size - 0x01;
}

static void Conduct(ENGINE* engine, double dt)
{
    const size_t count = QueueDrain(&engine->queue, engine->drain, QUEUE_CAPACITY);
    const double rise  = 1.0 - exp(-dt / ENGINE_RISE  );
    const double fall  = 1.0 - exp(-dt / ENGINE_FALL  );
    const double blend = 1.0 - exp(-dt / ENGINE_WINDOW);
    const double decay =       exp(-dt / ENGINE_MEMORY);

    EnterCriticalSection(&engine->lock);

    for (size_t i = 0x00; i < count && engine->pending_count < ENGINE_PENDING; i++)
    {
        engine->pending[engine->pending_count] = engine->drain[i];
        engine->pending_count++;
    }

    LeaveCriticalSection(&engine->lock);

    for (size_t i = 0x00; i < count; i++)
    {
        const PACKET_EVENT* packet = &engine->drain[i];

        SequencerHit(&engine->sequencer, packet->section, (unsigned long)(packet->outbound ? packet->target : packet->source));
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        engine->rates[s] = 0.0;
    }

    for (int p = 0x00; p < PROTOCOL_COUNT; p++)
    {
        const LONG   total = engine->queue.totals[p];
        const double fresh = (double)(total - engine->totals[p]) / dt;

        engine->totals [p]  = total;
        engine->traffic[p] += (fresh - engine->traffic[p]) * blend;
        engine->rates[ProtocolSection(p)] += engine->traffic[p];
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        engine->peaks[s] = fmax(engine->rates[s], fmax(engine->peaks[s] * decay, ENGINE_FULL[s]));

        const double target = fmin(1.0, log1p(engine->rates[s]) / log1p(engine->peaks[s]));
        const double speed  = (target > engine->levels[s]) ? rise : fall;

        engine->levels[s] += (float)((target - engine->levels[s]) * speed);
        engine->sequencer.levels[s] = fmaxf(engine->levels[s], ENGINE_FLOOR[s]);
    }
}

static DWORD WINAPI ConductorThread(LPVOID context)
{
    ENGINE* engine = (ENGINE*)context;
    double  last   = ClockNow();

    while (engine->running != 0x00)
    {
        Sleep(ENGINE_INTERVAL);

        const double now = ClockNow();
        const double dt  = now - last;

        if (dt <= 0.0)
            continue;

        last = now;
        Conduct(engine, dt);
    }

    return 0x00;
}
//----------------------------------------------------------------------
void EngineDefaults(ENGINE_OPTIONS* options)
{
    memset(options, 0x00, sizeof(ENGINE_OPTIONS));

    options->simulate = false;
    options->audible  = false;
    options->volume   = 0.8f;
}

bool EngineRunning(void)
{
    return gEngine != NULL;
}

bool EngineStart(const ENGINE_OPTIONS* options)
{
    SCORE score;

    if (gEngine != NULL)
        return true;

    if (options->log[0x00] != 0x00)
        LogOpen(options->log);

    if (ScoreLoad(&score, options->score) == false)
    {
        Log("[engine] failed to load score");
        return false;
    }

    gEngine = (ENGINE*)calloc(0x01, sizeof(ENGINE));
    if (gEngine == NULL)
    {
        Log("[engine] out of memory");
        return false;
    }

    ENGINE* engine = gEngine;
    InitializeCriticalSection(&engine->lock);
    engine->running = 0x01;

    if (QueueInit(&engine->queue) == false)
    {
        Log("[engine] failed to create queue");
        EngineStop();
        return false;
    }

    SynthInit(&engine->synth, (float)AUDIO_RATE);
    engine->synth.volume = options->volume;

    MidiInit(&engine->midi, options->midi);

    SongLoad(&engine->song, options->song, (float)AUDIO_RATE);

    if (SequencerInit(&engine->sequencer, &score, &engine->synth, &engine->midi, &engine->song, options->audible) == false)
    {
        Log("[engine] failed to create sequencer");
        EngineStop();
        return false;
    }

    if (CaptureInit(&engine->capture, &engine->queue, options->simulate) == false)
    {
        Log("[engine] failed to start capture");
        EngineStop();
        return false;
    }

    if (AudioInit(&engine->audio, SequencerRender, &engine->sequencer) == false)
    {
        Log("[engine] failed to start audio");
        EngineStop();
        return false;
    }

    engine->conductor = CreateThread(NULL, 0x00, ConductorThread, engine, 0x00, NULL);
    if (engine->conductor == NULL)
    {
        Log("[engine] failed to start conductor");
        EngineStop();
        return false;
    }

    Log("[engine] started: %s, %d bpm, %d bars", score.title, score.bpm, score.bar_count);
    return true;
}

void EngineStop(void)
{
    ENGINE* engine = gEngine;

    if (engine == NULL)
        return;

    InterlockedExchange(&engine->running, 0x00);

    if (engine->conductor != NULL)
    {
        WaitForSingleObject(engine->conductor, INFINITE);
        CloseHandle(engine->conductor);
    }

    AudioFree    (&engine->audio    );
    CaptureFree  (&engine->capture  );
    SequencerFree(&engine->sequencer);
    SongFree     (&engine->song     );
    MidiFree     (&engine->midi     );
    QueueFree    (&engine->queue    );

    DeleteCriticalSection(&engine->lock);
    free(engine);
    gEngine = NULL;

    Log("[engine] stopped");
    LogClose();
}
//----------------------------------------------------------------------
static void FloatArray(char* buffer, int size, int* used, const char* name, const float* values, int count)
{
    Append(buffer, size, used, ",\"%s\":[", name);

    for (int i = 0x00; i < count; i++)
    {
        Append(buffer, size, used, "%s%.3f", (i > 0x00) ? "," : "", values[i]);
    }

    Append(buffer, size, used, "]");
}

int EngineFrame(char* buffer, int size)
{
    static PACKET_EVENT packets[ENGINE_PENDING];
    NOTE_EVENT          notes  [ENGINE_NOTES  ];
    float               rates  [SECTION_COUNT ];
    float               meters [SECTION_COUNT ];
    float               traffic[PROTOCOL_COUNT];
    float               totals [PROTOCOL_COUNT];
    int                 used = 0x00;

    ENGINE* engine = gEngine;
    if (engine == NULL || size < 0x40)
        return 0x00;

    EnterCriticalSection(&engine->lock);
    const int count = engine->pending_count;
    memcpy(packets, engine->pending, sizeof(PACKET_EVENT) * (size_t)count);
    engine->pending_count = 0x00;
    LeaveCriticalSection(&engine->lock);

    const int    played = SequencerPlayed(&engine->sequencer, notes, ENGINE_NOTES);
    const int    bar    = engine->sequencer.bar;
    const CHORD* chord  = ScoreChord(&engine->sequencer.score, bar);

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        rates [s] = (float)engine->rates[s];
        meters[s] = engine->synth.meters[s] + engine->song.meters[s];
    }

    for (int p = 0x00; p < PROTOCOL_COUNT; p++)
    {
        traffic[p] = (float)engine->traffic[p];
        totals [p] = (float)engine->queue.totals[p];
    }

    Append(buffer, size, &used, "{\"mode\":\"%s\",\"midi\":\"%s\",\"title\":\"%s\",\"song\":%d,\"position\":%.2f,\"bpm\":%d,\"bar\":%d,\"bars\":%d,\"step\":%d,\"chord\":\"%s\"",
        engine->capture.simulated ? "simulate" : "capture",
        (engine->midi.opened || engine->midi.link.opened) ? engine->midi.name : "",
        engine->sequencer.score.title,
        engine->song.loaded ? 0x01 : 0x00,
        SongSeconds(&engine->song, (float)AUDIO_RATE),
        engine->sequencer.score.bpm,
        bar,
        engine->sequencer.score.bar_count,
        (int)engine->sequencer.step,
        chord->name);

    FloatArray(buffer, size, &used, "levels",    (const float*)engine->sequencer.levels, SECTION_COUNT );
    FloatArray(buffer, size, &used, "rates",     rates,                                  SECTION_COUNT );
    FloatArray(buffer, size, &used, "meters",    meters,                                 SECTION_COUNT );
    FloatArray(buffer, size, &used, "protocols", traffic,                                PROTOCOL_COUNT);
    FloatArray(buffer, size, &used, "totals",    totals,                                 PROTOCOL_COUNT);

    Append(buffer, size, &used, ",\"packets\":[");
    for (int i = 0x00; i < count && i < ENGINE_PACKETS; i++)
    {
        const PACKET_EVENT* packet = &packets[count - 0x01 - i];
        Append(buffer, size, &used, "%s[%d,%d,%u,%u,%d,%u]", (i > 0x00) ? "," : "", packet->protocol, packet->section, packet->source, packet->target, packet->outbound ? 0x01 : 0x00, packet->length);
    }

    Append(buffer, size, &used, "],\"notes\":[");
    for (int i = 0x00; i < played; i++)
    {
        Append(buffer, size, &used, "%s[%d,%d,%.2f]", (i > 0x00) ? "," : "", notes[i].section, notes[i].note, notes[i].velocity);
    }

    Append(buffer, size, &used, "]}");
    return used;
}

int EngineStatus(char* buffer, int size)
{
    int used = 0x00;

    ENGINE* engine = gEngine;
    if (engine == NULL)
        return 0x00;

    const int    bar   = engine->sequencer.bar;
    const CHORD* chord = ScoreChord(&engine->sequencer.score, bar);

    Append(buffer, size, &used, " netorch | %-8s | %s %s | bar %02d/%02d | %-8s | %d bpm | midi: %s\n\n",
        engine->capture.simulated ? "simulate" : "capture",
        engine->sequencer.score.title,
        engine->song.loaded ? "(stems)" : "(orchestra)",
        bar + 0x01,
        engine->sequencer.score.bar_count,
        chord->name,
        engine->sequencer.score.bpm,
        (engine->midi.opened || engine->midi.link.opened) ? engine->midi.name : "off");

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        char      meter[0x21];
        const int fill = (int)(engine->sequencer.levels[s] * 32.0f);

        for (int k = 0x00; k < 0x20; k++)
        {
            meter[k] = (k < fill) ? '#' : '.';
        }
        meter[0x20] = 0x00;

        Append(buffer, size, &used, " %-7s %-11s %s %8.1f pps\n", SectionName(s), SectionInstrument(s), meter, engine->rates[s]);

        for (int p = 0x00; p < PROTOCOL_COUNT; p++)
        {
            if (ProtocolSection(p) != s)
                continue;

            Append(buffer, size, &used, "      - %-9s %8.1f pps %10ld pkts\n", ProtocolName(p), engine->traffic[p], (long)engine->queue.totals[p]);
        }
    }

    return used;
}