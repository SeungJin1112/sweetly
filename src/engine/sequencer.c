#include "sequencer.h"

#include <math.h>
#include <string.h>

#include "../synth/audio.h"

static const float SEQUENCER_LAYER   [SECTION_COUNT] = { 0.45f, 0.25f, 0.45f, 0.40f, 0.20f, 0.25f, 0.45f };
static const int   SEQUENCER_OCTAVE  [SECTION_COUNT] = { 0x00,  -0x0C, -0x0C, 0x0C,  0x00,  0x0C,  0x0C  };
static const int   SEQUENCER_ARPEGGIO[SCORE_EIGHTHS] = { 0x00,  0x01,  0x02,  0x03,  0x02,  0x01,  0x02,  0x03  };
static const int   SEQUENCER_REGISTER                = 0x3C;
static const int   SEQUENCER_GRID                    = 0x04;
//----------------------------------------------------------------------

static float Knee(float value)
{
    const float size = fabsf(value);

    if (size <= 0.8f)
        return value;

    return copysignf(0.8f + 0.2f * tanhf((size - 0.8f) / 0.2f), value);
}

static void NoteStop(SEQUENCER* sequencer, int index)
{
    const ACTIVE_NOTE* note = &sequencer->notes[index];

    if (note->target == SEQUENCER_SYNTH)
        SynthNoteOff(sequencer->synth, note->section, note->note);
    else
        MidiNoteOff(sequencer->midi, note->section, note->note);

    sequencer->notes[index] = sequencer->notes[sequencer->note_count - 0x01];
    sequencer->note_count--;
}

static void NoteStart(SEQUENCER* sequencer, int target, const NOTE_EVENT* event)
{
    for (int i = sequencer->note_count - 0x01; i >= 0x00; i--)
    {
        const ACTIVE_NOTE* note = &sequencer->notes[i];

        if (note->target == target && note->section == event->section && note->note == event->note)
            NoteStop(sequencer, i);
    }

    if (sequencer->note_count >= SEQUENCER_MAXIMUM_NOTES)
        NoteStop(sequencer, 0x00);

    ACTIVE_NOTE* slot = &sequencer->notes[sequencer->note_count];

    slot->target    = target;
    slot->section   = event->section;
    slot->note      = event->note;
    slot->remaining = event->length;
    sequencer->note_count++;

    if (target == SEQUENCER_SYNTH)
        SynthNoteOn(sequencer->synth, event->section, event->note, event->velocity);
    else
        MidiNoteOn(sequencer->midi, event->section, event->note, (int)(event->velocity * 127.0f));
}

static void PluckStart(SEQUENCER* sequencer, int note, float velocity)
{
    const NOTE_EVENT pluck = { SEQUENCER_PLUCK, note, velocity, SEQUENCER_GRID * SCORE_SUB };

    NoteStart(sequencer, SEQUENCER_MIDI, &pluck);
}

static void NoteLog(SEQUENCER* sequencer, const NOTE_EVENT* event)
{
    EnterCriticalSection(&sequencer->lock);

    if (sequencer->played_count < SEQUENCER_LOG)
    {
        sequencer->played[sequencer->played_count] = *event;
        sequencer->played_count++;
    }

    LeaveCriticalSection(&sequencer->lock);
}

static void Sprinkle(SEQUENCER* sequencer)
{
    const CHORD* chord = ScoreChord(&sequencer->score, sequencer->bar);
    const int    step  = sequencer->step;
    LONG         most  = 0x00;
    LONG         total = 0x00;
    int          lead  = -0x01;

    if (step % SEQUENCER_GRID != 0x00 || sequencer->sub != 0x00)
        return;

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        const LONG hits = InterlockedExchange(&sequencer->hits[s], 0x00);

        total += hits;
        if (hits > most)
        {
            most = hits;
            lead = s;
        }
    }

    if (lead < 0x00)
        return;

    const int   tones    = (chord->tone_count < 0x04) ? chord->tone_count : 0x04;
    const int   base     = SEQUENCER_REGISTER + ((chord->root - SEQUENCER_REGISTER) % 0x0C + 0x0C) % 0x0C;
    const int   tone     = chord->tones[SEQUENCER_ARPEGGIO[step / SEQUENCER_GRID] % tones] % 0x0C;
    const int   note     = base + tone + SEQUENCER_OCTAVE[lead];
    const float velocity = 0.20f + 0.30f * fminf(1.0f, (float)total / 24.0f);
    const float pan      = ((float)(sequencer->hosts[lead] & 0xFF) / 127.5f - 1.0f) * 0.4f;

    SynthPluck(sequencer->synth, lead, note, velocity, pan);
    PluckStart(sequencer, note, velocity);
}
static void Tick(SEQUENCER* sequencer)
{
    NOTE_EVENT events[ARRANGER_MAXIMUM_EVENTS];
    float      levels[SECTION_COUNT];

    const bool layered = sequencer->song != NULL && sequencer->song->loaded;

    for (int i = sequencer->note_count - 0x01; i >= 0x00; i--)
    {
        sequencer->notes[i].remaining--;
        if (sequencer->notes[i].remaining <= 0x00)
            NoteStop(sequencer, i);
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        levels[s] = sequencer->levels[s];
        if (sequencer->sub == 0x00)
            MidiControl(sequencer->midi, s, 0x01, (int)(levels[s] * 127.0f));
    }

    const int count = ArrangerStep(&sequencer->score, sequencer->bar, sequencer->step * SCORE_SUB + sequencer->sub, levels, events, ARRANGER_MAXIMUM_EVENTS);

    for (int i = 0x00; i < count; i++)
    {
        NOTE_EVENT layer = events[i];

        if (layered)
            layer.velocity *= SEQUENCER_LAYER[layer.section];

        NoteStart(sequencer, SEQUENCER_MIDI,  &events[i]);
        NoteStart(sequencer, SEQUENCER_SYNTH, &layer    );
        NoteLog  (sequencer,                  &events[i]);
    }

    Sprinkle(sequencer);
    MidiFlush(sequencer->midi);
}
static void Advance(SEQUENCER* sequencer)
{
    if (++sequencer->sub < SCORE_SUB)
        return;

    sequencer->sub = 0x00;

    if (sequencer->step + 0x01 >= SCORE_STEPS)
    {
        InterlockedExchange(&sequencer->step, 0x00);
        InterlockedExchange(&sequencer->bar,  (sequencer->bar + 0x01) % sequencer->score.bar_count);
    }
    else
    {
        InterlockedIncrement(&sequencer->step);
    }
}

static int SongChunk(SEQUENCER* sequencer)
{
    const double relative = (double)sequencer->song->position - sequencer->offset;

    if (relative < 0.0)
        return (int)ceil(-relative);

    const long long index = (long long)floor(relative / sequencer->samples_per_tick);

    if (index != sequencer->last)
    {
        sequencer->last = index;
        sequencer->sub  = (int)(index % SCORE_SUB);
        InterlockedExchange(&sequencer->bar,  (LONG)((index / SCORE_TICKS) % sequencer->score.bar_count));
        InterlockedExchange(&sequencer->step, (LONG)((index % SCORE_TICKS) / SCORE_SUB));
        Tick(sequencer);
    }

    return (int)ceil((double)(index + 0x01) * sequencer->samples_per_tick - relative);
}

static int FreeChunk(SEQUENCER* sequencer)
{
    if (sequencer->countdown <= 0.0)
    {
        Tick(sequencer);
        Advance(sequencer);
        sequencer->countdown += sequencer->samples_per_tick;
    }

    return (int)ceil(sequencer->countdown);
}
//----------------------------------------------------------------------
bool SequencerInit(
    SEQUENCER*   sequencer,
    const SCORE* score,
    SYNTH*       synth,
    MIDI*        midi,
    SONG*        song,
    bool         audible)
{
    memset(sequencer, 0x00, sizeof(SEQUENCER));
    InitializeCriticalSection(&sequencer->lock);

    sequencer->score            = *score;
    sequencer->synth            = synth;
    sequencer->midi             = midi;
    sequencer->song             = song;
    sequencer->samples_per_tick = (double)AUDIO_RATE * 60.0 / ((score->tempo > 0.0) ? score->tempo : (double)score->bpm) / (double)(SCORE_TICKS / 0x04);
    sequencer->offset           = score->offset * (double)AUDIO_RATE;
    sequencer->countdown        = 0.0;
    sequencer->last             = -0x01;
    sequencer->note_count       = 0x00;
    sequencer->played_count     = 0x00;
    sequencer->bar              = 0x00;
    sequencer->step             = 0x00;
    sequencer->sub              = 0x00;
    sequencer->audible          = audible;
    sequencer->ready            = true;

    if (song != NULL)
        SongSync(song, sequencer->offset, sequencer->samples_per_tick * SCORE_SUB);

    return true;
}

void SequencerFree(SEQUENCER* sequencer)
{
    if (sequencer->ready == false)
        return;

    while (sequencer->note_count > 0x00)
    {
        NoteStop(sequencer, sequencer->note_count - 0x01);
    }

    DeleteCriticalSection(&sequencer->lock);
    sequencer->ready = false;
}

void SequencerRender(void* context, float* out, int frames)
{
    SEQUENCER* sequencer = (SEQUENCER*)context;
    int        done      = 0x00;

    const bool layered = sequencer->song != NULL && sequencer->song->loaded;

    while (done < frames)
    {
        int chunk = layered ? SongChunk(sequencer) : FreeChunk(sequencer);

        if (chunk > frames - done    ) chunk = frames - done;
        if (chunk > SEQUENCER_BLOCK  ) chunk = SEQUENCER_BLOCK;
        if (chunk < 0x01             ) chunk = 0x01;

        memset(sequencer->mix,  0x00, sizeof(float) * (size_t)chunk * 0x02);
        memset(sequencer->send, 0x00, sizeof(float) * (size_t)chunk);

        if (layered)
            SongRender(sequencer->song, sequencer->levels, sequencer->mix, sequencer->send, chunk);
        else
            sequencer->countdown -= (double)chunk;

        SynthRender(sequencer->synth, out + done * 0x02, sequencer->send, chunk);

        for (int i = 0x00; i < chunk * 0x02; i++)
        {
            out[done * 0x02 + i] = Knee(out[done * 0x02 + i] + sequencer->mix[i]);
        }

        done += chunk;
    }
    if (sequencer->audible == false)
        memset(out, 0x00, sizeof(float) * (size_t)frames * 0x02);
}

int SequencerPlayed(SEQUENCER* sequencer, NOTE_EVENT* out, int capacity)
{
    EnterCriticalSection(&sequencer->lock);

    const int count = (sequencer->played_count < capacity) ? sequencer->played_count : capacity;

    memcpy(out, sequencer->played, sizeof(NOTE_EVENT) * (size_t)count);
    sequencer->played_count = 0x00;

    LeaveCriticalSection(&sequencer->lock);
    return count;
}

void SequencerHit(SEQUENCER* sequencer, int section, unsigned long host)
{
    if (section < 0x00 || section >= SECTION_COUNT)
        return;

    InterlockedIncrement(&sequencer->hits[section]);
    InterlockedExchange (&sequencer->hosts[section], (LONG)host);
}