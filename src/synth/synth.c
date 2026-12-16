#include "synth.h"

#include <math.h>
#include <string.h>

#include "../music/arranger.h"

static const float SYNTH_ATTACK [SECTION_COUNT] = {  0.450f,  0.001f,  0.006f,  0.050f,  0.001f,  0.001f,  0.002f };
static const float SYNTH_DECAY  [SECTION_COUNT] = {  0.800f,  0.350f,  0.700f,  0.200f,  0.180f,  0.080f,  1.100f };
static const float SYNTH_SUSTAIN[SECTION_COUNT] = {  0.800f,  0.000f,  0.450f,  0.850f,  0.000f,  0.000f,  0.000f };
static const float SYNTH_RELEASE[SECTION_COUNT] = {  1.400f,  0.100f,  0.180f,  0.200f,  0.100f,  0.050f,  0.600f };
static const float SYNTH_GAIN   [SECTION_COUNT] = {  0.075f,  0.450f,  0.260f,  0.140f,  0.300f,  0.220f,  0.100f };
static const float SYNTH_PAN    [SECTION_COUNT] = { -0.400f,  0.000f,  0.050f,  0.150f,  0.100f,  0.350f,  0.400f };
static const float SYNTH_SEND   [SECTION_COUNT] = {  0.450f,  0.050f,  0.120f,  0.350f,  0.250f,  0.200f,  0.500f };
static const float SYNTH_CUTOFF [SECTION_COUNT] = {  2400.0f, 6000.0f, 750.0f,  3500.0f, 6000.0f, 9000.0f, 9000.0f };
static const float SYNTH_TWO_PI                 = 6.2831853f;
static const float SYNTH_PLUCK_GAIN             = 0.040f;
static const float SYNTH_PLUCK_SEND             = 0.800f;
static const float SYNTH_PLUCK_DECAY            = 1.600f;

static const int REVERB_COMBS [SYNTH_COMBS    ] = { 0x069F, 0x06E0, 0x0657, 0x060C };
static const int REVERB_PASSES[SYNTH_ALLPASSES] = { 0x025D, 0x01E0 };
//----------------------------------------------------------------------
static float Blep(double t, double dt)
{
    if (t < dt)
    {
        t /= dt;
        return (float)(t + t - t * t - 1.0);
    }

    if (t > 1.0 - dt)
    {
        t = (t - 1.0) / dt;
        return (float)(t * t + t + t + 1.0);
    }

    return 0.0f;
}

static float Saw(double phase, double dt)
{
    return (float)(2.0 * phase - 1.0) - Blep(phase, dt);
}

static float Sine(double phase)
{
    return sinf(SYNTH_TWO_PI * (float)phase);
}

static double Advance(double phase, double step)
{
    phase += step;
    return phase - floor(phase);
}

static float Noise(VOICE* voice)
{
    uint32_t x = voice->noise;

    x ^= (x << 0x0D);
    x ^= (x >> 0x11);
    x ^= (x << 0x05);

    voice->noise = x;
    return (float)(x >> 0x08) / 8388608.0f - 1.0f;
}

static float Lowpass(float* state, float input, float coefficient)
{
    *state += coefficient * (input - *state);
    return *state;
}
//----------------------------------------------------------------------
static float StringsSample(SYNTH* synth, VOICE* voice, double step)
{
    static const double DETUNE[0x03] = { 0.9985, 1.0000, 1.0016 };
    const double        vibrato      = (voice->time > 0.3) ? 1.0 + 0.0035 * sin(SYNTH_TWO_PI * 5.1 * voice->time) : 1.0;
    float               value        = 0.0f;

    for (int k = 0x00; k < 0x03; k++)
    {
        const double dt = step * DETUNE[k] * vibrato;

        voice->phase[k] = Advance(voice->phase[k], dt);
        value          += Saw(voice->phase[k], dt);
    }

    value = Lowpass(&voice->low[0x00], value * 0.33f, synth->cutoff[SECTION_CHORDS]);
    return Lowpass(&voice->low[0x01], value,         synth->cutoff[SECTION_CHORDS]);
}

static float FluteSample(SYNTH* synth, VOICE* voice, double step)
{
    const double vibrato  = (voice->time > 0.25) ? 1.0 + 0.004 * sin(SYNTH_TWO_PI * 5.4 * voice->time) : 1.0;
    const double phase    = voice->phase[0x00];
    const float  breath   = Lowpass(&voice->low[0x01], Noise(voice), 0.15f) * 0.08f;
    const float  triangle = 1.0f - 4.0f * fabsf((float)phase - 0.5f);

    voice->phase[0x00] = Advance(phase, step * vibrato);

    return Lowpass(&voice->low[0x00], Sine(phase) + 0.15f * triangle + breath, synth->cutoff[SECTION_LEAD]);
}

static float CelestaSample(VOICE* voice, double step)
{
    const float  index = 2.2f * expf(-(float)voice->time * 7.0f);
    const double phase = voice->phase[0x00];
    const double ratio = voice->phase[0x01];

    voice->phase[0x00] = Advance(phase, step);
    voice->phase[0x01] = Advance(ratio, step * 3.5);

    return sinf(SYNTH_TWO_PI * (float)phase + index * Sine(ratio));
}

static float BassSample(SYNTH* synth, VOICE* voice, double step)
{
    const double phase = voice->phase[0x00];

    voice->phase[0x00] = Advance(phase, step);

    return Lowpass(&voice->low[0x00], Sine(phase) + 0.35f * Saw(phase, step), synth->cutoff[SECTION_BASS]);
}

static float KickSample(SYNTH* synth, VOICE* voice)
{
    const float  time  = (float)voice->time;
    const double step  = 50.0 * (1.0 + 3.0 * exp(-time * 35.0)) / (double)synth->rate;
    const double phase = voice->phase[0x00];

    voice->phase[0x00] = Advance(phase, step);
    return Sine(phase) + Noise(voice) * 0.25f * expf(-time * 300.0f);
}

static float SnareSample(SYNTH* synth, VOICE* voice)
{
    const float  time  = (float)voice->time;
    const float  noise = Noise(voice);
    const double phase = voice->phase[0x00];

    voice->phase[0x00] = Advance(phase, 190.0 / (double)synth->rate);
    return Sine(phase) * 0.5f * expf(-time * 20.0f) + (noise - Lowpass(&voice->low[0x00], noise, 0.2f)) * 0.8f;
}

static float HatsSample(VOICE* voice)
{
    const float noise = Noise(voice);

    if (voice->note == PERCUSSION_CYMBAL)
        return (noise - Lowpass(&voice->low[0x00], noise, 0.55f)) * 0.35f;

    return (noise - Lowpass(&voice->low[0x00], noise, 0.35f)) * 0.8f;
}

static float PluckSample(VOICE* voice, double step)
{
    const float  time  = (float)voice->time;
    const double phase = voice->phase[0x00];
    const double upper = voice->phase[0x01];
    const double click = voice->phase[0x02];
    const float  body  = Sine(phase) + 0.18f * expf(-time * 6.0f) * Sine(upper) + 0.04f * expf(-time * 40.0f) * Sine(click);

    voice->phase[0x00] = Advance(phase, step      );
    voice->phase[0x01] = Advance(upper, step * 2.0);
    voice->phase[0x02] = Advance(click, step * 3.0);

    return body;
}

static float VoiceSample(SYNTH* synth, VOICE* voice)
{
    const double step = (double)voice->frequency / (double)synth->rate;

    if (voice->pluck)
        return PluckSample(voice, step);

    switch (voice->section)
    {
    case SECTION_CHORDS: return StringsSample(synth, voice, step);
    case SECTION_KICK:   return KickSample   (synth, voice      );
    case SECTION_BASS:   return BassSample   (synth, voice, step);
    case SECTION_LEAD:   return FluteSample  (synth, voice, step);
    case SECTION_SNARE:  return SnareSample  (synth, voice      );
    case SECTION_HATS:   return HatsSample   (       voice      );
    case SECTION_AIR:    return CelestaSample(       voice, step);
    default:             return 0.0f;
    }
}

static void Envelope(VOICE* voice)
{
    switch (voice->stage)
    {
    case 0x00:
        voice->envelope += voice->attack;
        if (voice->envelope >= 1.0f)
        {
            voice->envelope = 1.0f;
            voice->stage    = 0x01;
        }
        break;

    case 0x01:
        voice->envelope += (voice->sustain - voice->envelope) * voice->decay;
        if (voice->sustain <= 0.0f && voice->envelope < 0.0005f)
            voice->active = false;
        break;

    default:
        voice->envelope -= voice->envelope * voice->release;
        if (voice->envelope < 0.0005f)
            voice->active = false;
        break;
    }
}
//----------------------------------------------------------------------
static float ReverbProcess(REVERB* reverb, float input)
{
    float output = 0.0f;

    for (int i = 0x00; i < SYNTH_COMBS; i++)
    {
        float* line  = reverb->comb[i];
        int*   index = &reverb->comb_index[i];
        float  value = line[*index];

        reverb->damp[i] = value * 0.75f + reverb->damp[i] * 0.25f;
        line[*index]    = input + reverb->damp[i] * 0.82f;
        output         += value;

        *index = (*index + 0x01) % reverb->comb_size[i];
    }

    for (int i = 0x00; i < SYNTH_ALLPASSES; i++)
    {
        float* line   = reverb->pass[i];
        int*   index  = &reverb->pass_index[i];
        float  buffer = line[*index];

        line[*index] = output + buffer * 0.5f;
        output       = buffer - output;

        *index = (*index + 0x01) % reverb->pass_size[i];
    }

    return output;
}

void SynthInit(SYNTH* synth, float rate)
{
    memset(synth, 0x00, sizeof(SYNTH));

    synth->rate   = rate;
    synth->volume = 1.0f;
    synth->serial = 0x00;

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        synth->cutoff[s] = 1.0f - expf(-SYNTH_TWO_PI * SYNTH_CUTOFF[s] / rate);
    }

    for (int side = 0x00; side < 0x02; side++)
    {
        REVERB* reverb = &synth->reverb[side];

        for (int i = 0x00; i < SYNTH_COMBS; i++)
        {
            reverb->comb_size[i] = REVERB_COMBS[i] + side * 0x19;
        }

        for (int i = 0x00; i < SYNTH_ALLPASSES; i++)
        {
            reverb->pass_size[i] = REVERB_PASSES[i] + side * 0x19;
        }
    }
}

void SynthNoteOn(SYNTH* synth, int section, int note, float velocity)
{
    VOICE* slot = NULL;

    for (int i = 0x00; i < SYNTH_VOICES && slot == NULL; i++)
    {
        if (synth->voices[i].active == false)
            slot = &synth->voices[i];
    }

    for (int i = 0x00; i < SYNTH_VOICES && slot == NULL; i++)
    {
        if (synth->voices[i].released)
            slot = &synth->voices[i];
    }

    if (slot == NULL)
    {
        slot = &synth->voices[0x00];
        for (int i = 0x01; i < SYNTH_VOICES; i++)
        {
            if (synth->voices[i].serial < slot->serial)
                slot = &synth->voices[i];
        }
    }

    const float rate  = synth->rate;
    float       decay = SYNTH_DECAY[section];

    if (section == SECTION_HATS && note == PERCUSSION_CYMBAL)
        decay = 1.60f;

    memset(slot, 0x00, sizeof(VOICE));

    slot->active    = true;
    slot->released  = false;
    slot->section   = section;
    slot->note      = note;
    slot->stage     = 0x00;
    slot->frequency = 440.0f * powf(2.0f, (float)(note - 0x45) / 12.0f);
    slot->velocity  = velocity;
    slot->envelope  = 0.0f;
    slot->attack    = 1.0f / (SYNTH_ATTACK[section] * rate);
    slot->decay     = 1.0f - expf(-4.0f / (decay * rate));
    slot->release   = 1.0f - expf(-4.0f / (SYNTH_RELEASE[section] * rate));
    slot->sustain   = SYNTH_SUSTAIN[section];
    slot->time      = 0.0;
    slot->noise     = 0x2545F491 ^ (uint32_t)(note * 0x9E37 + section);
    slot->serial    = ++synth->serial;
}

void SynthNoteOff(SYNTH* synth, int section, int note)
{
    for (int i = 0x00; i < SYNTH_VOICES; i++)
    {
        VOICE* voice = &synth->voices[i];

        if (voice->active == false || voice->released)
            continue;

        if (voice->section != section || voice->note != note)
            continue;

        voice->released = true;
        voice->stage    = 0x02;
    }
}

void SynthPluck(SYNTH* synth, int section, int note, float velocity, float pan)
{
    SynthNoteOn(synth, section, note, velocity);

    for (int i = 0x00; i < SYNTH_VOICES; i++)
    {
        VOICE* voice = &synth->voices[i];

        if (voice->serial != synth->serial)
            continue;

        voice->pluck   = true;
        voice->pan     = pan;
        voice->attack  = 1.0f / (0.006f * synth->rate);
        voice->decay   = 1.0f - expf(-4.0f / (SYNTH_PLUCK_DECAY * synth->rate));
        voice->sustain = 0.0f;
        break;
    }
}

void SynthRender(SYNTH* synth, float* out, const float* send, int frames)
{
    const double tick = 1.0 / (double)synth->rate;
    float        sums[SECTION_COUNT];

    memset(sums, 0x00, sizeof(sums));

    for (int f = 0x00; f < frames; f++)
    {
        float left  = 0.0f;
        float right = 0.0f;
        float wet   = (send != NULL) ? send[f] : 0.0f;

        for (int i = 0x00; i < SYNTH_VOICES; i++)
        {
            VOICE* voice = &synth->voices[i];

            if (voice->active == false)
                continue;

            Envelope(voice);

            const int   s     = voice->section;
            const float pan   = voice->pluck ? voice->pan       : SYNTH_PAN [s];
            const float gain  = voice->pluck ? SYNTH_PLUCK_GAIN : SYNTH_GAIN[s];
            const float value = VoiceSample(synth, voice) * voice->envelope * voice->velocity * gain;

            left        += value * (0.5f - 0.5f * pan);
            right       += value * (0.5f + 0.5f * pan);
            wet         += value * (voice->pluck ? SYNTH_PLUCK_SEND : SYNTH_SEND[s]);
            sums[s]     += fabsf(value);
            voice->time += tick;
        }

        left  += ReverbProcess(&synth->reverb[0x00], wet * 0.03f);
        right += ReverbProcess(&synth->reverb[0x01], wet * 0.03f);

        out[f * 0x02       ] = tanhf(left  * 1.6f * synth->volume);
        out[f * 0x02 + 0x01] = tanhf(right * 1.6f * synth->volume);
    }

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        const float average = (frames > 0x00) ? sums[s] / (float)frames : 0.0f;
        synth->meters[s] = synth->meters[s] * 0.8f + average * 4.0f * 0.2f;
    }
}