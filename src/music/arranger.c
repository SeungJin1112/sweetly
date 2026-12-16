#include "arranger.h"

#include "../core/clock.h"
#include "../core/section.h"

//----------------------------------------------------------------------
enum
{
    PIANO_FLOOR  = 0x37,
    BASS_CEILING = 0x2D,
    BASS_SHORTEST = 0x08,
    LEAD_FLOOR   = 0x48,
    TREBLE_FLOOR = 0x4A,
    NOTE_CEILING = 0x5E
};

static const float BEAT_FLOOR = 0.20f;

typedef struct _ARRANGE_CONTEXT
{
    const SCORE* score;
    const CHORD* chord;
    const CHORD* next;
    int          bar;
    int          step;
    int          tick;
    int          scale;
    NOTE_EVENT*  events;
    int          count;
    int          capacity;
    float        soft;
    bool         calm;
} ARRANGE_CONTEXT, *PARRANGE_CONTEXT;
//----------------------------------------------------------------------
static void Emit(ARRANGE_CONTEXT* context, int section, int note, float velocity, int length)
{
    if (context->count >= context->capacity)
        return;

    while (note > NOTE_CEILING)
        note -= 0x0C;

    if (note < 0x18)
        return;

    static uint32_t seed = 0x5EED1234;

    NOTE_EVENT* event = &context->events[context->count];
    const float human = 0.88f + 0.20f * (float)(ClockRandom(&seed) & 0xFFFF) / 65535.0f;

    event->section  = section;
    event->note     = note;
    event->velocity = (velocity * context->soft * human > 1.0f) ? 1.0f : velocity * context->soft * human;
    event->length   = ((length < 0x01) ? 0x01 : length) * context->scale;

    context->count++;
}

static int Voicing(const CHORD* chord, int count, int low, int* notes)
{
    const int base = low + ((chord->root - low) % 0x0C + 0x0C) % 0x0C;

    for (int i = 0x00; i < count; i++)
    {
        notes[i] = base + chord->tones[i % chord->tone_count] + 0x0C * (i / chord->tone_count);
    }

    return count;
}

static bool ChordHas(const CHORD* chord, int note)
{
    const int pitch = ((note - chord->root) % 0x0C + 0x0C) % 0x0C;

    for (int i = 0x00; i < 0x04 && i < chord->tone_count; i++)
    {
        if (chord->tones[i] % 0x0C == pitch)
            return true;
    }

    return false;
}

int ArrangerDensity(float level)
{
    if (level < 0.04f) return 0x00;
    if (level < 0.35f) return 0x01;
    if (level < 0.70f) return 0x02;

    return 0x03;
}
static bool Groove(ARRANGE_CONTEXT* context, int drum, int section, int sound, float level)
{
    const int   density = (context->calm && ArrangerDensity(level) > 0x01) ? 0x01 : ArrangerDensity(level);
    const char  hit     = ScoreHit(context->score, drum, context->bar, context->step);
    const float strong  = 0.45f + 0.5f * level;

    if (density == 0x00 || hit == '.')
        return false;

    if (hit == 'x' && (density >= 0x02 || context->step % 0x08 == 0x00))
    {
        Emit(context, section, sound, strong, 0x02);
        return true;
    }

    if (hit == 'o' && density == 0x03)
    {
        Emit(context, section, sound, strong * 0.55f, 0x01);
        return true;
    }

    return false;
}
//----------------------------------------------------------------------
static int Top(const int* notes, int count, int* second)
{
    int high = -0x01;

    *second = -0x01;
    for (int i = 0x00; i < count; i++)
    {
        if (notes[i] > high)
        {
            *second = high;
            high    = notes[i];
        }
        else if (notes[i] > *second)
        {
            *second = notes[i];
        }
    }

    return high;
}

static void Piano(ARRANGE_CONTEXT* context, float level)
{
    int notes[SCORE_PILE];
    int lengths[SCORE_PILE];

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;
    if (density == 0x01 && context->tick % (SCORE_TICKS / 0x02) != 0x00)
        return;

    const int count = ScorePile(context->score, context->bar, context->tick, notes, lengths);
    if (count == 0x00)
        return;

    const float velocity = (0.30f + 0.55f * level) * ((context->tick % (SCORE_TICKS / 0x04) == 0x00) ? 1.0f : 0.8f);
    int         played   = 0x00;

    for (int i = 0x00; i < count; i++)
    {
        if (notes[i] < PIANO_FLOOR || notes[i] >= TREBLE_FLOOR)
            continue;
        if (density == 0x01 && played >= 0x03)
            break;

        Emit(context, SECTION_CHORDS, notes[i], velocity, lengths[i]);
        played++;
    }
}

static void Line(ARRANGE_CONTEXT* context, float level)
{
    int notes[SCORE_PILE];
    int lengths[SCORE_PILE];
    int second;

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;
    if (density == 0x01 && context->tick % (SCORE_TICKS / 0x04) != 0x00)
        return;

    const int count = ScorePile(context->score, context->bar, context->tick, notes, lengths);
    const int high  = Top(notes, count, &second);
    if (high < TREBLE_FLOOR)
        return;

    const float velocity = 0.35f + 0.55f * level;

    for (int i = 0x00; i < count; i++)
    {
        if (notes[i] < TREBLE_FLOOR)
            continue;

        Emit(context, SECTION_LEAD, notes[i], velocity * ((notes[i] == high) ? 1.0f : 0.75f), lengths[i]);
    }
}

static void Ground(ARRANGE_CONTEXT* context, float level)
{
    int notes[SCORE_PILE];
    int lengths[SCORE_PILE];

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;
    if (density == 0x01 && context->tick % (SCORE_TICKS / 0x02) != 0x00)
        return;

    const int   count    = ScorePile(context->score, context->bar, context->tick, notes, lengths);
    const float velocity = 0.45f + 0.5f * level;
    int         lowest   = -0x01;

    for (int i = 0x00; i < count; i++)
    {
        if (notes[i] < PIANO_FLOOR && (lowest < 0x00 || notes[i] < notes[lowest]))
            lowest = i;
    }

    if (lowest < 0x00)
        return;

    for (int i = 0x00; i < count; i++)
    {
        if (notes[i] >= PIANO_FLOOR)
            continue;

        Emit(context, SECTION_CHORDS, notes[i], velocity * ((i == lowest) ? 0.75f : 0.6f), lengths[i]);

        // eighth and triplet-eighth runs (the left-hand arpeggio) stay on the piano, not the 808
        if (i != lowest || lengths[i] < BASS_SHORTEST)
            continue;

        int sub = notes[i];
        while (sub > BASS_CEILING)
            sub -= 0x0C;

        Emit(context, SECTION_BASS, sub, velocity, lengths[i]);
    }
}

static void Bell(ARRANGE_CONTEXT* context, float level)
{
    static const int INTERVALS[0x04] = { 0x00, SCORE_TICKS * 0x02, SCORE_TICKS * 0x02, SCORE_TICKS };
    int              notes[SCORE_PILE];
    int              lengths[SCORE_PILE];
    int              second;

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;

    const int position = context->tick + (context->bar % 0x02) * SCORE_TICKS;
    if (position % INTERVALS[density] != 0x00)
        return;

    const int count = ScorePile(context->score, context->bar, context->tick, notes, lengths);
    const int high  = Top(notes, count, &second);
    if (high < LEAD_FLOOR)
        return;

    Emit(context, SECTION_AIR, high, 0.15f + 0.35f * level, SCORE_TICKS);
}

static void Strings(ARRANGE_CONTEXT* context, float level)
{
    int notes[0x08];

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;

    const bool start = context->step == 0x00;
    const bool comp  = density == 0x03 && (context->step == 0x06 || context->step == 0x0A);
    if (start == false && comp == false)
        return;

    const int   count    = Voicing(context->chord, 0x02 + (int)(level * 4.0f), 0x32, notes);
    const float velocity = (0.25f + 0.55f * level) * (start ? 1.0f : 0.6f);
    const int   length   = start ? SCORE_STEPS : 0x02;

    for (int i = 0x00; i < count; i++)
    {
        Emit(context, SECTION_CHORDS, notes[i], velocity, length);
    }

    if (start && level > 0.75f)
        Emit(context, SECTION_CHORDS, notes[0x01] + 0x0C, velocity * 0.7f, SCORE_STEPS);
}

static void Kick(ARRANGE_CONTEXT* context, float level)
{
    static const int PATTERNS[0x04] = { 0x0000, 0x0101, 0x0501, 0x0941 };

    if (context->score->drums)
    {
        Groove(context, 0x00, SECTION_KICK, PERCUSSION_KICK, level);
        return;
    }

    const int density = ArrangerDensity(level);
    if (((PATTERNS[density] >> context->step) & 0x01) == 0x00)
        return;

    Emit(context, SECTION_KICK, PERCUSSION_KICK, (0.45f + 0.5f * level) * ((context->step == 0x00) ? 1.0f : 0.8f), 0x02);
}

static void Lead(ARRANGE_CONTEXT* context, float level)
{
    if (ArrangerDensity(level) == 0x00)
        return;

    if (context->step % 0x02 != 0x00)
        return;

    const int* line  = context->score->melody[context->bar % context->score->bar_count];
    const int  index = context->step / 0x02;
    const int  note  = line[index];

    if (note < 0x00)
        return;

    int holds = 0x00;
    while (index + holds + 0x01 < SCORE_EIGHTHS && line[index + holds + 0x01] == SCORE_HOLD)
    {
        holds++;
    }

    const int   length   = 0x02 * (holds + 0x01);
    const float velocity = 0.35f + 0.55f * level;

    Emit(context, SECTION_LEAD, note, velocity, length);

    if (level > 0.5f)
    {
        for (int gap = 0x03; gap <= 0x09; gap++)
        {
            if (ChordHas(context->chord, note - gap) == false)
                continue;

            Emit(context, SECTION_LEAD, note - gap, velocity * 0.6f, length);
            break;
        }
    }

    if (level > 0.8f)
        Emit(context, SECTION_LEAD, note + 0x0C, velocity * 0.45f, length);
}

static void Air(ARRANGE_CONTEXT* context, float level)
{
    static const int INTERVALS[0x04] = { 0x00, 0x04, 0x02, 0x01 };
    int              notes[0x08];

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;

    const int interval = INTERVALS[density];
    if (context->step % interval != 0x00)
        return;

    const int count    = Voicing(context->chord, (density == 0x03) ? 0x06 : 0x04, 0x48, notes);
    const int period   = 0x02 * count - 0x02;
    const int position = ((context->bar * SCORE_STEPS + context->step) / interval) % period;
    const int index    = (position < count) ? position : period - position;

    Emit(context, SECTION_AIR, notes[index], 0.2f + 0.5f * level, interval * 0x02);
}

static void Bass(ARRANGE_CONTEXT* context, float level)
{
    const int   density  = ArrangerDensity(level);
    const int   root     = 0x24 + context->chord->root;
    const int   next     = 0x24 + context->next->root;
    const float velocity = 0.45f + 0.5f * level;

    switch (density)
    {
    case 0x01:
        if (context->step == 0x00)
            Emit(context, SECTION_BASS, root, velocity, SCORE_STEPS);
        break;

    case 0x02:
        if (context->step == 0x00) Emit(context, SECTION_BASS, root,        velocity,        0x08);
        if (context->step == 0x08) Emit(context, SECTION_BASS, root + 0x07, velocity * 0.8f, 0x08);
        break;

    case 0x03:
        if (context->step == 0x00) Emit(context, SECTION_BASS, root,        velocity,        0x04);
        if (context->step == 0x04) Emit(context, SECTION_BASS, root + 0x07, velocity * 0.8f, 0x04);
        if (context->step == 0x08) Emit(context, SECTION_BASS, root + 0x0C, velocity * 0.8f, 0x04);
        if (context->step == 0x0C) Emit(context, SECTION_BASS, next - 0x01, velocity * 0.7f, 0x04);
        break;

    default:
        break;
    }
}

static void Snare(ARRANGE_CONTEXT* context, float level)
{
    static const int PATTERNS[0x04] = { 0x0000, 0x1010, 0x5010, 0x50B0 };

    if (context->score->drums)
    {
        Groove(context, 0x01, SECTION_SNARE, PERCUSSION_SNARE, level);
        return;
    }

    const int density = ArrangerDensity(level);
    if (((PATTERNS[density] >> context->step) & 0x01) == 0x00)
        return;

    const bool  back     = context->step == 0x04 || context->step == 0x0C;
    const float velocity = (0.35f + 0.55f * level) * (back ? 1.0f : 0.4f);

    Emit(context, SECTION_SNARE, PERCUSSION_SNARE, velocity, 0x01);
}

static void Hats(ARRANGE_CONTEXT* context, float level)
{
    static const int INTERVALS[0x04] = { 0x00, 0x04, 0x02, 0x01 };

    const int density = ArrangerDensity(level);
    if (density == 0x00)
        return;

    if (context->score->drums && (Groove(context, 0x02, SECTION_HATS, PERCUSSION_CYMBAL, level) || density == 0x01 || context->calm))
        return;

    if (context->step % INTERVALS[density] != 0x00)
        return;

    const float accent = (context->step % 0x04 == 0x02) ? 0.9f : 0.5f;
    Emit(context, SECTION_HATS, PERCUSSION_SHAKER, (0.3f + 0.5f * level) * accent, 0x01);

    if (density == 0x03 && context->step == 0x00 && context->bar % 0x04 == 0x00)
        Emit(context, SECTION_HATS, PERCUSSION_CYMBAL, 0.5f * level, 0x08);
}
static float Beat(const ARRANGE_CONTEXT* context, float level)
{
    if (context->calm || level >= BEAT_FLOOR)
        return level;

    return BEAT_FLOOR;
}
//----------------------------------------------------------------------
int ArrangerStep(
    const SCORE* score,
    int          bar,
    int          tick,
    const float* levels,
    NOTE_EVENT*  events,
    int          capacity)
{
    ARRANGE_CONTEXT context;

    context.score    = score;
    context.chord    = ScoreChord(score, bar);
    context.next     = ScoreChord(score, bar + 0x01);
    context.bar      = bar;
    context.step     = tick / SCORE_SUB;
    context.tick     = tick;
    context.scale    = 0x01;
    context.events   = events;
    context.count    = 0x00;
    context.capacity = capacity;
    context.calm     = ScoreCalm(score, bar);
    context.soft     = context.calm ? 0.6f : 1.0f;

    if (score->piano)
    {
        Piano (&context, levels[SECTION_CHORDS]);
        Ground(&context, levels[SECTION_BASS  ]);
        Line  (&context, levels[SECTION_LEAD  ]);
        Bell  (&context, levels[SECTION_AIR   ]);
    }

    if (tick % SCORE_SUB != 0x00)
        return context.count;

    context.scale = SCORE_SUB;

    if (score->piano == false)
    {
        Strings(&context, levels[SECTION_CHORDS]);
        Bass   (&context, levels[SECTION_BASS  ]);
        Lead   (&context, levels[SECTION_LEAD  ]);
        Air    (&context, levels[SECTION_AIR   ]);
    }

    Kick (&context, Beat(&context, levels[SECTION_KICK ]));
    Snare(&context, Beat(&context, levels[SECTION_SNARE]));
    Hats (&context, Beat(&context, levels[SECTION_HATS ]));

    return context.count;
}