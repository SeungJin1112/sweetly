#include "rack.h"

#define COBJMACROS

#include <stdio.h>
#include <string.h>

#include <windows.h>
#include <initguid.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>

#include "../core/log.h"
#include "../core/section.h"

//----------------------------------------------------------------------
typedef struct _RACK_WRITER
{
    FILE* file;
    int   modules;
    int   cables;
} RACK_WRITER, *PRACK_WRITER;
//----------------------------------------------------------------------
static const char* const RACK_VERSION     = "2.6.4";
static const char* const RACK_VALLEY      = "2.0.0";

enum
{
    RACK_ROWS  = SECTION_COUNT + 0x01,
    RACK_PLUCK = SECTION_COUNT
};

enum
{
    RACK_WAVE_NONE  = -0x0001,
    RACK_WAVE_SIN   = 0x0000,
    RACK_WAVE_TRI   = 0x0001,
    RACK_WAVE_SAW   = 0x0002,
    RACK_WAVE_SQR   = 0x0003,
    RACK_MOD_NONE   = 0x0000,
    RACK_MOD_PITCH  = 0x0001,
    RACK_MOD_FM     = 0x0002,
    RACK_KIND_VOICE = 0x0000,
    RACK_KIND_PIANO = 0x0001,
    RACK_KIND_BELL  = 0x0002,
    RACK_ROTATE     = 0x0000,
    RACK_REUSE      = 0x0001,
    RACK_BUS_KEYS   = 0x0000,
    RACK_BUS_DRUMS  = 0x0001,
    RACK_BUSES      = 0x0002,
    RACK_ROW_LINK   = 0x0000,
    RACK_ROW_OSC    = 0x0001,
    RACK_ROW_FILTER = 0x0002,
    RACK_ROW_ADSR   = 0x0003,
    RACK_ROW_AMP    = 0x0004,
    RACK_ROW_GAIN   = 0x0005,
    RACK_ROW_MIX    = 0x0006,
    RACK_ROW_OSC2   = 0x0007,
    RACK_ROW_SOURCE = 0x0008,
    RACK_ROW_ENV2   = 0x0009,
    RACK_ROW_CV     = 0x000A,
    RACK_ROW_INDEX  = 0x000B,
    RACK_ROW_NOISE  = 0x000C,
    RACK_ROW_OSC3   = 0x000D,
    RACK_ROW_ENV3   = 0x000E,
    RACK_ROW_SLOW   = 0x000F,
    RACK_ROW_HOLD   = 0x0010,
    RACK_ROW_SPAN   = 0x0020,
    RACK_OUT_PITCH  = 0x0000,
    RACK_OUT_GATE   = 0x0001,
    RACK_OUT_VEL    = 0x0002,
    RACK_OUT_RETRIG = 0x0006,
    RACK_IN_GATE    = 0x0004,
    RACK_IN_RETRIG  = 0x0005,
    RACK_VCO_PITCH  = 0x0000,
    RACK_VCO_FM     = 0x0001,
    RACK_VCF_FREQ   = 0x0000,
    RACK_VCF_IN     = 0x0003,
    RACK_VCA_CV     = 0x0000,
    RACK_VCA_IN     = 0x0001,
    RACK_MIXER_CH   = 0x0001,
    RACK_MIXER_CV   = 0x0005,
    RACK_WINMM      = 0x0004,
    RACK_WASAPI     = 0x0008,
    RACK_AUDIO      = 0x0400,
    RACK_HALL       = 0x0401,
    RACK_LEFT       = 0x0402,
    RACK_RIGHT      = 0x0403,
    RACK_OUT_LINE   = 0x0004
};

//----------------------------------------------------------------------
// One instrument voice per row, modelled on the reference recording
// (808 kick and sub, bright snare, detuned piano, FM bell keys):
//   osc A (+ osc B or noise) -> source mixer -> VCF -> VCA(amp env) -> VCA(velocity)
//   env2 is a pitch envelope (MOD_PITCH), an FM index envelope (MOD_FM) or a filter envelope.
//   Cutoff CV = env * envelope + pitch * track + velocity * velocity amount (CVMix).
typedef struct _RACK_VOICE
{
    int   voices;
    int   bus;
    int   wave_a;
    float semi_a;
    float level_a;
    int   wave_b;
    float semi_b;
    float level_b;
    float noise;
    int   mod;
    float mod_amount;
    float cutoff;
    float resonance;
    float drive;
    bool  highpass;
    float envelope;
    float track;
    float velocity;
    float amp [0x04];
    float env2[0x04];
    float mix;
} RACK_VOICE, *PRACK_VOICE;

static const RACK_VOICE RACK_VOICES[RACK_ROWS] =
{
    // chords: lower staff, classical piano (RACK_PIANO)
    { 0x10, RACK_BUS_KEYS,  RACK_WAVE_NONE, 0.00f, 0.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_NONE,  0.000f, 0.00f, 0.00f, 0.00f, false, 0.00f, 0.00f, 0.00f, { 0.00f, 0.00f, 0.00f, 0.00f }, { 0.00f, 0.00f, 0.00f, 0.00f }, 1.26f },
    // kick: 808 punch, sine falling two octaves in ~60 ms
    { 0x04, RACK_BUS_DRUMS, RACK_WAVE_SIN,  0.00f, 1.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_PITCH, 0.200f, 0.95f, 0.00f, 0.15f, false, 0.00f, 0.00f, 0.00f, { 0.00f, 0.70f, 0.00f, 0.45f }, { 0.00f, 0.44f, 0.00f, 0.30f }, 1.00f },
    // bass: 808 sub, mono, slight pitch dip and saturation for audible harmonics
    { 0x01, RACK_BUS_DRUMS, RACK_WAVE_SIN,  0.00f, 1.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_PITCH, 0.012f, 0.80f, 0.00f, 0.25f, false, 0.00f, 0.00f, 0.00f, { 0.00f, 0.86f, 0.00f, 0.80f }, { 0.00f, 0.45f, 0.00f, 0.30f }, 0.80f },
    // lead: upper staff, music box / celesta bell (RACK_BELLS[0])
    { 0x08, RACK_BUS_KEYS,  RACK_WAVE_NONE, 0.00f, 0.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_NONE,  0.000f, 0.00f, 0.00f, 0.00f, false, 0.00f, 0.00f, 0.00f, { 0.00f, 0.00f, 0.00f, 0.00f }, { 0.00f, 0.00f, 0.00f, 0.00f }, 0.64f },
    // snare: white noise plus a 196 Hz body, bright lowpass
    { 0x04, RACK_BUS_DRUMS, RACK_WAVE_TRI, 17.00f, 0.55f, RACK_WAVE_NONE, 0.00f, 0.00f, 1.00f, RACK_MOD_NONE,  0.000f, 0.88f, 0.05f, 0.20f, false, 0.08f, 0.00f, 0.00f, { 0.00f, 0.55f, 0.00f, 0.45f }, { 0.00f, 0.45f, 0.00f, 0.40f }, 1.30f },
    // hats: white noise through the highpass, short shaker
    { 0x04, RACK_BUS_DRUMS, RACK_WAVE_NONE, 0.00f, 0.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 1.00f, RACK_MOD_NONE,  0.000f, 0.88f, 0.15f, 0.25f, true,  0.00f, 0.00f, 0.00f, { 0.00f, 0.42f, 0.00f, 0.35f }, { 0.00f, 0.00f, 0.00f, 0.00f }, 0.75f },
    // air: sparkle an octave above the melody (RACK_BELLS[1])
    { 0x06, RACK_BUS_KEYS,  RACK_WAVE_NONE, 0.00f, 0.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_NONE,  0.000f, 0.00f, 0.00f, 0.00f, false, 0.00f, 0.00f, 0.00f, { 0.00f, 0.00f, 0.00f, 0.00f }, { 0.00f, 0.00f, 0.00f, 0.00f }, 0.40f },
    // pluck: soft mallet, triangle with a quick filter decay
    { 0x06, RACK_BUS_KEYS,  RACK_WAVE_TRI,  0.00f, 1.00f, RACK_WAVE_NONE, 0.00f, 0.00f, 0.00f, RACK_MOD_NONE,  0.000f, 0.55f, 0.05f, 0.00f, false, 0.25f, 1.00f, 0.00f, { 0.10f, 0.74f, 0.00f, 0.55f }, { 0.00f, 0.50f, 0.00f, 0.45f }, 0.30f }
};

static const int RACK_KINDS[RACK_ROWS] = { RACK_KIND_PIANO, RACK_KIND_VOICE, RACK_KIND_VOICE, RACK_KIND_BELL, RACK_KIND_VOICE, RACK_KIND_VOICE, RACK_KIND_BELL, RACK_KIND_VOICE };

//----------------------------------------------------------------------
// Classical piano: three detuned strings and a hammer noise burst, a key- and velocity-tracked
// lowpass that closes after the strike, and a two-stage decay (prompt sound, then aftersound).
typedef struct _RACK_PIANO
{
    int   waves  [0x03];
    float semis  [0x03];
    float levels [0x03];
    float hammer_level;
    float hammer [0x04];
    float bright [0x04];
    float envelope;
    float cutoff;
    float track;
    float velocity;
    float prompt [0x04];
    float after  [0x04];
} RACK_PIANO, *PRACK_PIANO;

static const RACK_PIANO RACK_PIANO_VOICE =
{
    { RACK_WAVE_SAW, RACK_WAVE_SAW, RACK_WAVE_TRI }, { 0.00f, 0.06f, -0.04f }, { 0.70f, 0.70f, 0.80f },
    0.55f, { 0.00f, 0.30f, 0.00f, 0.20f },
    { 0.00f, 0.68f, 0.00f, 0.50f }, 0.22f, 0.56f, 1.00f, 0.10f,
    { 0.00f, 0.50f, 0.40f, 0.60f },
    { 0.00f, 0.86f, 0.00f, 0.62f }
};

// Music box / celesta: harmonic sine partials (1 : 2 : 3); the upper partials die first so each
// note strikes bright and rings as a pure tone. Harmonic ratios keep stacked chords consonant.
typedef struct _RACK_BELL
{
    float octave;
    float semis  [0x03];
    float levels [0x03];
    float decay  [0x02][0x04];
    float cutoff;
    float amp    [0x04];
} RACK_BELL, *PRACK_BELL;

static const RACK_BELL RACK_BELLS[0x02] =
{
    { 0.0f, { 0.00f, 12.00f, 19.02f }, { 1.00f, 0.45f, 0.30f }, { { 0.00f, 0.60f, 0.00f, 0.45f }, { 0.00f, 0.45f, 0.00f, 0.30f } }, 0.90f, { 0.00f, 0.82f, 0.00f, 0.62f } },
    { 1.0f, { 0.00f, 12.00f, 0.00f  }, { 1.00f, 0.40f, 0.00f }, { { 0.00f, 0.55f, 0.00f, 0.40f }, { 0.00f, 0.00f, 0.00f, 0.00f } }, 0.90f, { 0.00f, 0.80f, 0.00f, 0.62f } }
};

// keys / drums, set from VCV loopback measurements: piano ~-21, melody ~-22, drums ~-16 dBFS
static const float RACK_BUS_LEVEL[RACK_BUSES] = { 0.25f, 0.40f };
static const float RACK_MASTER                = 0.45f;

DEFINE_GUID(RACK_ENUMERATOR, 0xBCDE0395, 0xE52F, 0x467C, 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E);
DEFINE_GUID(RACK_DEVICES,    0xA95664D2, 0x9614, 0x4F35, 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6);
//----------------------------------------------------------------------
static bool HasSource(const RACK_VOICE* voice)
{
    int count = (voice->wave_a != RACK_WAVE_NONE) ? 0x01 : 0x00;

    if (voice->noise > 0.0f)
        count++;
    if (voice->wave_b != RACK_WAVE_NONE && voice->mod != RACK_MOD_FM)
        count++;

    return count > 0x01;
}

static bool HasEnv2(const RACK_VOICE* voice)
{
    return voice->mod != RACK_MOD_NONE || voice->envelope > 0.0f;
}

static bool FilterEnv2(const RACK_VOICE* voice)
{
    return voice->mod == RACK_MOD_NONE && voice->envelope > 0.0f;
}

static bool HasCv(const RACK_VOICE* voice)
{
    return voice->envelope > 0.0f || voice->track > 0.0f || voice->velocity > 0.0f;
}

static int ModuleId(int section, int part)
{
    return (section + 0x01) * RACK_ROW_SPAN + part;
}

//----------------------------------------------------------------------
// Layout: every module kind has a fixed column (in HP) so rows line up, keys rows sit above the
// output line and drum rows below it, each chain flowing towards the output line.
static const int RACK_COLUMNS[RACK_ROW_SPAN] =
{
    [RACK_ROW_LINK  ] = 0x00,  // MIDI-CV      8 HP
    [RACK_ROW_OSC   ] = 0x08,  // VCO          9 HP
    [RACK_ROW_OSC2  ] = 0x11,
    [RACK_ROW_OSC3  ] = 0x1A,
    [RACK_ROW_NOISE ] = 0x23,  // Noise        3 HP
    [RACK_ROW_ENV3  ] = 0x26,  // ADSR         9 HP
    [RACK_ROW_INDEX ] = 0x2F,  // VCA-1        3 HP
    [RACK_ROW_SOURCE] = 0x32,  // VCMixer      9 HP
    [RACK_ROW_ENV2  ] = 0x3B,
    [RACK_ROW_CV    ] = 0x44,  // CVMix        3 HP
    [RACK_ROW_FILTER] = 0x47,  // VCF          7 HP
    [RACK_ROW_ADSR  ] = 0x4E,
    [RACK_ROW_AMP   ] = 0x57,
    [RACK_ROW_SLOW  ] = 0x5A,
    [RACK_ROW_HOLD  ] = 0x63,
    [RACK_ROW_GAIN  ] = 0x66,
    [RACK_ROW_MIX   ] = 0x69
};

// chords, kick, bass, lead, snare, hats, air, pluck
static const int RACK_LINES[RACK_ROWS] = { 0x00, 0x08, 0x07, 0x01, 0x06, 0x05, 0x02, 0x03 };

static void Position(int id, int* x, int* y)
{
    switch (id)
    {
    case RACK_HALL:  *x = RACK_COLUMNS[RACK_ROW_MIX];         *y = RACK_OUT_LINE; return;  // Plateau 12 HP
    case RACK_LEFT:  *x = RACK_COLUMNS[RACK_ROW_MIX] + 0x0C;  *y = RACK_OUT_LINE; return;
    case RACK_RIGHT: *x = RACK_COLUMNS[RACK_ROW_MIX] + 0x15;  *y = RACK_OUT_LINE; return;
    case RACK_AUDIO: *x = RACK_COLUMNS[RACK_ROW_MIX] + 0x1E;  *y = RACK_OUT_LINE; return;
    default:         break;
    }

    *x = RACK_COLUMNS[id % RACK_ROW_SPAN];
    *y = RACK_LINES[id / RACK_ROW_SPAN - 0x01];
}

static void ModuleBegin(RACK_WRITER* writer, int id, const char* plugin, const char* model)
{
    const char* version = (strcmp(plugin, "Valley") == 0x00) ? RACK_VALLEY : RACK_VERSION;
    int         x;
    int         y;

    Position(id, &x, &y);

    fprintf(writer->file, "%s\n    {\"id\": %d, \"plugin\": \"%s\", \"model\": \"%s\", \"version\": \"%s\", \"pos\": [%d, %d]", (writer->modules > 0x00) ? "," : "", id, plugin, model, version, x, y);
    writer->modules++;
}

static void ModuleParams(RACK_WRITER* writer, const float* values, const int* ids, int count)
{
    fprintf(writer->file, ", \"params\": [");

    for (int i = 0x00; i < count; i++)
    {
        fprintf(writer->file, "%s{\"id\": %d, \"value\": %.4f}", (i > 0x00) ? ", " : "", ids[i], values[i]);
    }

    fprintf(writer->file, "]");
}

static void ModuleEnd(RACK_WRITER* writer)
{
    fprintf(writer->file, "}");
}

static void Cable(RACK_WRITER* writer, int output, int outputPort, int input, int inputPort, const char* color)
{
    fprintf(writer->file, "%s\n    {\"id\": %d, \"outputModuleId\": %d, \"outputId\": %d, \"inputModuleId\": %d, \"inputId\": %d, \"color\": \"%s\"}", (writer->cables > 0x00) ? "," : "", 0x1000 + writer->cables, output, outputPort, input, inputPort, color);
    writer->cables++;
}
//----------------------------------------------------------------------
static bool DefaultOutput(char* name, int size)
{
    IMMDeviceEnumerator* enumerator = NULL;
    IMMDevice*           device     = NULL;
    IPropertyStore*      store      = NULL;
    PROPVARIANT          value;
    bool                 found      = false;

    const HRESULT start = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    PropVariantInit(&value);

    if (SUCCEEDED(CoCreateInstance(&RACK_ENUMERATOR, NULL, CLSCTX_ALL, &RACK_DEVICES, (void**)&enumerator))
        && SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device))
        && SUCCEEDED(IMMDevice_OpenPropertyStore(device, STGM_READ, &store))
        && SUCCEEDED(IPropertyStore_GetValue(store, &PKEY_Device_FriendlyName, &value))
        && value.vt == VT_LPWSTR)
    {
        found = WideCharToMultiByte(CP_UTF8, 0x00, value.pwszVal, -0x01, name, size, NULL, NULL) > 0x00;
    }

    PropVariantClear(&value);

    if (store != NULL)
        IPropertyStore_Release(store);
    if (device != NULL)
        IMMDevice_Release(device);
    if (enumerator != NULL)
        IMMDeviceEnumerator_Release(enumerator);
    if (SUCCEEDED(start))
        CoUninitialize();

    return found;
}

static void Speaker(RACK_WRITER* writer)
{
    char name[0x100];

    if (DefaultOutput(name, sizeof(name)) == false)
    {
        Log("[rack] no default audio output, choose one in vcv rack");
        return;
    }

    fprintf(writer->file, ", \"data\": {\"audio\": {\"driver\": %d, \"deviceName\": \"", RACK_WASAPI);

    for (const char* c = name; *c != 0x00; c++)
    {
        if (*c == '"' || *c == '\\')
            fputc('\\', writer->file);
        fputc(*c, writer->file);
    }

    fprintf(writer->file, "\", \"sampleRate\": 48000.0, \"blockSize\": 2048, \"inputOffset\": 0, \"outputOffset\": 0}, \"dcFilter\": true}");
    Log("[rack] audio output: %s", name);
}

static void MidiPort(char* name, size_t size)
{
    const UINT count = midiInGetNumDevs();

    name[0x00] = 0x00;
    for (UINT i = 0x00; i < count; i++)
    {
        MIDIINCAPSW caps;
        char        text[0x80];

        if (midiInGetDevCapsW(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
            continue;
        if (WideCharToMultiByte(CP_UTF8, 0x00, caps.szPname, -0x01, text, (int)sizeof(text), NULL, NULL) == 0x00)
            continue;
        if (_strnicmp(text, "loopMIDI", 0x08) != 0x00)
            continue;

        snprintf(name, size, "%s %u", text, i);
        return;
    }
}

static void Receiver(RACK_WRITER* writer, int s)
{
    static char      port[0x90];
    static bool      found = false;

    if (found == false)
    {
        MidiPort(port, sizeof(port));
        found = true;
        if (port[0x00] == 0x00)
            Log("[rack] loopMIDI port not found, choose the midi device in vcv rack");
        else
            Log("[rack] midi input: %s", port);
    }

    fprintf(writer->file, ", \"data\": {\"pwRange\": 0.0, \"smooth\": false, \"channels\": %d, \"polyMode\": %d, \"clockDivision\": 24, \"lastPitch\": 8192, \"lastMod\": 0, \"midi\": {\"driver\": %d, \"deviceName\": \"%s\", \"channel\": %d}}", RACK_VOICES[s].voices, (RACK_VOICES[s].bus == RACK_BUS_KEYS) ? RACK_REUSE : RACK_ROTATE, RACK_WINMM, port, s);
}

static void Vco(RACK_WRITER* writer, int id, float semitones, int mod, float amount)
{
    static const int IDS[0x03] = { 0x02, 0x04, 0x07 };
    const float      values[0x03] = { semitones, amount, (mod == RACK_MOD_FM) ? 1.0f : 0.0f };

    ModuleBegin(writer, id, "Fundamental", "VCO");
    ModuleParams(writer, values, IDS, (mod == RACK_MOD_NONE) ? 0x01 : 0x03);
    ModuleEnd(writer);
}

static void Envelope(RACK_WRITER* writer, int id, const float* values)
{
    static const int IDS[0x04] = { 0x00, 0x01, 0x02, 0x03 };

    ModuleBegin(writer, id, "Fundamental", "ADSR");
    ModuleParams(writer, values, IDS, 0x04);
    ModuleEnd(writer);
}

static void Amplifier(RACK_WRITER* writer, int id)
{
    static const int   IDS   [0x02] = { 0x00, 0x01 };
    static const float VALUES[0x02] = { 1.0f, 1.0f };

    ModuleBegin(writer, id, "Fundamental", "VCA-1");
    ModuleParams(writer, VALUES, IDS, 0x02);
    ModuleEnd(writer);
}

static void Mixer(RACK_WRITER* writer, int id, float master, float a, float b, float c, float d)
{
    static const int IDS[0x05] = { 0x00, 0x01, 0x02, 0x03, 0x04 };
    const float      values[0x05] = { master, a, b, c, d };

    ModuleBegin(writer, id, "Fundamental", "VCMixer");
    ModuleParams(writer, values, IDS, 0x05);
    ModuleEnd(writer);
}

static void VoiceModules(RACK_WRITER* writer, int s, bool last)
{
    static const int FILTER_IDS[0x04] = { 0x00, 0x02, 0x03, 0x04 };
    static const int CV_IDS    [0x03] = { 0x00, 0x01, 0x02 };

    const RACK_VOICE* voice  = &RACK_VOICES[s];
    const float       filter[] = { voice->cutoff, voice->resonance, HasCv(voice) ? 1.0f : 0.0f, voice->drive };
    const float       cv    [] = { voice->envelope, voice->track, voice->velocity };

    ModuleBegin(writer, ModuleId(s, RACK_ROW_LINK), "Core", "MIDIToCVInterface");
    Receiver(writer, s);
    ModuleEnd(writer);

    if (voice->wave_a != RACK_WAVE_NONE)
    {
        Vco(writer, ModuleId(s, RACK_ROW_OSC), voice->semi_a, voice->mod, voice->mod_amount);
    }

    if (voice->wave_b != RACK_WAVE_NONE)
    {
        Vco(writer, ModuleId(s, RACK_ROW_OSC2), voice->semi_b, RACK_MOD_NONE, 0.0f);
    }

    if (voice->noise > 0.0f)
    {
        ModuleBegin(writer, ModuleId(s, RACK_ROW_NOISE), "Fundamental", "Noise");
        ModuleEnd(writer);
    }

    if (voice->mod == RACK_MOD_FM)
    {
        Amplifier(writer, ModuleId(s, RACK_ROW_INDEX));
    }

    if (HasSource(voice))
    {
        const bool fm = voice->mod == RACK_MOD_FM;

        Mixer(writer, ModuleId(s, RACK_ROW_SOURCE), 1.0f, voice->level_a, fm ? 0.0f : voice->level_b, voice->noise, 0.0f);
    }

    if (HasEnv2(voice))
    {
        Envelope(writer, ModuleId(s, RACK_ROW_ENV2), voice->env2);
    }

    if (HasCv(voice))
    {
        ModuleBegin(writer, ModuleId(s, RACK_ROW_CV), "Fundamental", "CVMix");
        ModuleParams(writer, cv, CV_IDS, 0x03);
        ModuleEnd(writer);
    }

    ModuleBegin(writer, ModuleId(s, RACK_ROW_FILTER), "Fundamental", "VCF");
    ModuleParams(writer, filter, FILTER_IDS, 0x04);
    ModuleEnd(writer);

    Envelope(writer, ModuleId(s, RACK_ROW_ADSR), voice->amp);

    Amplifier(writer, ModuleId(s, RACK_ROW_AMP));

    Amplifier(writer, ModuleId(s, RACK_ROW_GAIN));

    Mixer(writer, ModuleId(s, RACK_ROW_MIX), last ? RACK_BUS_LEVEL[voice->bus] : 1.0f, voice->mix, 1.0f, 0.0f, 0.0f);
}

static void VoiceCables(RACK_WRITER* writer, int s, int previous)
{
    const RACK_VOICE* voice  = &RACK_VOICES[s];
    const int         link   = ModuleId(s, RACK_ROW_LINK  );
    const int         osc    = ModuleId(s, RACK_ROW_OSC   );
    const int         osc2   = ModuleId(s, RACK_ROW_OSC2  );
    const int         noise  = ModuleId(s, RACK_ROW_NOISE );
    const int         index  = ModuleId(s, RACK_ROW_INDEX );
    const int         source = ModuleId(s, RACK_ROW_SOURCE);
    const int         env2   = ModuleId(s, RACK_ROW_ENV2  );
    const int         cv     = ModuleId(s, RACK_ROW_CV    );
    const int         filter = ModuleId(s, RACK_ROW_FILTER);
    const int         adsr   = ModuleId(s, RACK_ROW_ADSR  );
    const int         amp    = ModuleId(s, RACK_ROW_AMP   );
    const int         gain   = ModuleId(s, RACK_ROW_GAIN  );
    const int         mix    = ModuleId(s, RACK_ROW_MIX   );
    const bool        fm     = voice->mod == RACK_MOD_FM;

    if (voice->wave_a != RACK_WAVE_NONE)
        Cable(writer, link, RACK_OUT_PITCH, osc, RACK_VCO_PITCH, "#0986ad");
    if (voice->wave_b != RACK_WAVE_NONE)
        Cable(writer, link, RACK_OUT_PITCH, osc2, RACK_VCO_PITCH, "#0986ad");

    if (HasEnv2(voice))
    {
        Cable(writer, link, RACK_OUT_GATE,   env2, RACK_IN_GATE,   "#c91847");
        Cable(writer, link, RACK_OUT_RETRIG, env2, RACK_IN_RETRIG, "#c91847");
    }

    if (voice->mod == RACK_MOD_PITCH)
        Cable(writer, env2, 0x00, osc, RACK_VCO_FM, "#c91847");

    if (fm)
    {
        Cable(writer, osc2,  RACK_WAVE_SIN, index, RACK_VCA_IN, "#c9b70e");
        Cable(writer, env2,  0x00,          index, RACK_VCA_CV, "#c91847");
        Cable(writer, index, 0x00,          osc,   RACK_VCO_FM, "#c9b70e");
    }

    if (HasSource(voice))
    {
        if (voice->wave_a != RACK_WAVE_NONE)
            Cable(writer, osc, voice->wave_a, source, RACK_MIXER_CH + 0x00, "#c9b70e");
        if (voice->wave_b != RACK_WAVE_NONE && fm == false)
            Cable(writer, osc2, voice->wave_b, source, RACK_MIXER_CH + 0x01, "#c9b70e");
        if (voice->noise > 0.0f)
            Cable(writer, noise, 0x00, source, RACK_MIXER_CH + 0x02, "#c9b70e");
        Cable(writer, source, 0x00, filter, RACK_VCF_IN, "#c9b70e");
    }
    else if (voice->wave_a != RACK_WAVE_NONE)
    {
        Cable(writer, osc, voice->wave_a, filter, RACK_VCF_IN, "#c9b70e");
    }
    else
    {
        Cable(writer, noise, 0x00, filter, RACK_VCF_IN, "#c9b70e");
    }

    if (HasCv(voice))
    {
        if (voice->envelope > 0.0f)
            Cable(writer, FilterEnv2(voice) ? env2 : adsr, 0x00, cv, 0x00, "#c91847");
        if (voice->track > 0.0f)
            Cable(writer, link, RACK_OUT_PITCH, cv, 0x01, "#0986ad");
        if (voice->velocity > 0.0f)
            Cable(writer, link, RACK_OUT_VEL, cv, 0x02, "#0c8e15");
        Cable(writer, cv, 0x00, filter, RACK_VCF_FREQ, "#c91847");
    }

    Cable(writer, link,   RACK_OUT_GATE,          adsr, RACK_IN_GATE,   "#c91847");
    Cable(writer, link,   RACK_OUT_RETRIG,        adsr, RACK_IN_RETRIG, "#c91847");
    Cable(writer, filter, voice->highpass ? 0x01 : 0x00, amp, RACK_VCA_IN, "#c9b70e");
    Cable(writer, adsr,   0x00,                   amp,  RACK_VCA_CV,    "#c91847");
    Cable(writer, amp,    0x00,                   gain, RACK_VCA_IN,    "#c9b70e");
    Cable(writer, link,   RACK_OUT_VEL,           gain, RACK_VCA_CV,    "#0c8e15");

    Cable(writer, gain, 0x00, mix, RACK_MIXER_CH + 0x00, "#ffffff");

    if (previous >= 0x00)
        Cable(writer, ModuleId(previous, RACK_ROW_MIX), 0x00, mix, RACK_MIXER_CH + 0x01, "#ffffff");
}
static void Link(RACK_WRITER* writer, int s)
{
    ModuleBegin(writer, ModuleId(s, RACK_ROW_LINK), "Core", "MIDIToCVInterface");
    Receiver(writer, s);
    ModuleEnd(writer);
}

static void Output(RACK_WRITER* writer, int s, bool last)
{
    const RACK_VOICE* voice = &RACK_VOICES[s];

    Amplifier(writer, ModuleId(s, RACK_ROW_GAIN));
    Mixer(writer, ModuleId(s, RACK_ROW_MIX), last ? RACK_BUS_LEVEL[voice->bus] : 1.0f, voice->mix, 1.0f, 0.0f, 0.0f);
}

static void OutputCables(RACK_WRITER* writer, int s, int source, int previous)
{
    const int link = ModuleId(s, RACK_ROW_LINK);
    const int gain = ModuleId(s, RACK_ROW_GAIN);
    const int mix  = ModuleId(s, RACK_ROW_MIX );

    Cable(writer, source, 0x00,         gain, RACK_VCA_IN, "#c9b70e");
    Cable(writer, link,   RACK_OUT_VEL, gain, RACK_VCA_CV, "#0c8e15");
    Cable(writer, gain,   0x00,         mix,  RACK_MIXER_CH + 0x00, "#ffffff");

    if (previous >= 0x00)
        Cable(writer, ModuleId(previous, RACK_ROW_MIX), 0x00, mix, RACK_MIXER_CH + 0x01, "#ffffff");
}

static void Gated(RACK_WRITER* writer, int s, int envelope)
{
    const int link = ModuleId(s, RACK_ROW_LINK);

    Cable(writer, link, RACK_OUT_GATE,   envelope, RACK_IN_GATE,   "#c91847");
    Cable(writer, link, RACK_OUT_RETRIG, envelope, RACK_IN_RETRIG, "#c91847");
}

static void PianoModules(RACK_WRITER* writer, int s, bool last)
{
    static const int FILTER_IDS[0x04] = { 0x00, 0x02, 0x03, 0x04 };
    static const int CV_IDS    [0x03] = { 0x00, 0x01, 0x02 };

    const RACK_PIANO* piano    = &RACK_PIANO_VOICE;
    const float       filter[] = { piano->cutoff, 0.0f, 1.0f, 0.0f };
    const float       cv    [] = { piano->envelope, piano->track, piano->velocity };
    static const int  OSCS  [0x03] = { RACK_ROW_OSC, RACK_ROW_OSC2, RACK_ROW_OSC3 };

    Link(writer, s);

    for (int i = 0x00; i < 0x03; i++)
    {
        Vco(writer, ModuleId(s, OSCS[i]), piano->semis[i], RACK_MOD_NONE, 0.0f);
    }

    ModuleBegin(writer, ModuleId(s, RACK_ROW_NOISE), "Fundamental", "Noise");
    ModuleEnd(writer);
    Envelope (writer, ModuleId(s, RACK_ROW_ENV3), piano->hammer);
    Amplifier(writer, ModuleId(s, RACK_ROW_INDEX));
    Mixer    (writer, ModuleId(s, RACK_ROW_SOURCE), 1.0f, piano->levels[0x00], piano->levels[0x01], piano->levels[0x02], piano->hammer_level);
    Envelope (writer, ModuleId(s, RACK_ROW_ENV2), piano->bright);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_CV), "Fundamental", "CVMix");
    ModuleParams(writer, cv, CV_IDS, 0x03);
    ModuleEnd(writer);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_FILTER), "Fundamental", "VCF");
    ModuleParams(writer, filter, FILTER_IDS, 0x04);
    ModuleEnd(writer);

    Envelope (writer, ModuleId(s, RACK_ROW_ADSR), piano->prompt);
    Amplifier(writer, ModuleId(s, RACK_ROW_AMP));
    Envelope (writer, ModuleId(s, RACK_ROW_SLOW), piano->after);
    Amplifier(writer, ModuleId(s, RACK_ROW_HOLD));
    Output(writer, s, last);
}

static void PianoCables(RACK_WRITER* writer, int s, int previous)
{
    static const int  OSCS[0x03] = { RACK_ROW_OSC, RACK_ROW_OSC2, RACK_ROW_OSC3 };
    const RACK_PIANO* piano  = &RACK_PIANO_VOICE;
    const int         link   = ModuleId(s, RACK_ROW_LINK  );
    const int         noise  = ModuleId(s, RACK_ROW_NOISE );
    const int         hammer = ModuleId(s, RACK_ROW_ENV3  );
    const int         strike = ModuleId(s, RACK_ROW_INDEX );
    const int         source = ModuleId(s, RACK_ROW_SOURCE);
    const int         bright = ModuleId(s, RACK_ROW_ENV2  );
    const int         cv     = ModuleId(s, RACK_ROW_CV    );
    const int         filter = ModuleId(s, RACK_ROW_FILTER);
    const int         prompt = ModuleId(s, RACK_ROW_ADSR  );
    const int         amp    = ModuleId(s, RACK_ROW_AMP   );
    const int         after  = ModuleId(s, RACK_ROW_SLOW  );
    const int         hold   = ModuleId(s, RACK_ROW_HOLD  );

    for (int i = 0x00; i < 0x03; i++)
    {
        Cable(writer, link, RACK_OUT_PITCH, ModuleId(s, OSCS[i]), RACK_VCO_PITCH, "#0986ad");
        Cable(writer, ModuleId(s, OSCS[i]), piano->waves[i], source, RACK_MIXER_CH + i, "#c9b70e");
    }

    Gated(writer, s, hammer);
    Cable(writer, noise,  0x00, strike, RACK_VCA_IN, "#c9b70e");
    Cable(writer, hammer, 0x00, strike, RACK_VCA_CV, "#c91847");
    Cable(writer, strike, 0x00, source, RACK_MIXER_CH + 0x03, "#c9b70e");
    Cable(writer, source, 0x00, filter, RACK_VCF_IN, "#c9b70e");

    Gated(writer, s, bright);
    Cable(writer, bright, 0x00,           cv, 0x00, "#c91847");
    Cable(writer, link,   RACK_OUT_PITCH, cv, 0x01, "#0986ad");
    Cable(writer, link,   RACK_OUT_VEL,   cv, 0x02, "#0c8e15");
    Cable(writer, cv,     0x00,           filter, RACK_VCF_FREQ, "#c91847");

    Gated(writer, s, prompt);
    Gated(writer, s, after);
    Cable(writer, filter, 0x00, amp,  RACK_VCA_IN, "#c9b70e");
    Cable(writer, prompt, 0x00, amp,  RACK_VCA_CV, "#c91847");
    Cable(writer, amp,    0x00, hold, RACK_VCA_IN, "#c9b70e");
    Cable(writer, after,  0x00, hold, RACK_VCA_CV, "#c91847");
    OutputCables(writer, s, hold, previous);
}

static const RACK_BELL* Bell(int s)
{
    return &RACK_BELLS[(s == SECTION_LEAD) ? 0x00 : 0x01];
}

static int BellPartials(const RACK_BELL* bell)
{
    return (bell->levels[0x02] > 0.0f) ? 0x03 : 0x02;
}

static void BellModules(RACK_WRITER* writer, int s, bool last)
{
    static const int  OSCS[0x03] = { RACK_ROW_OSC, RACK_ROW_OSC2, RACK_ROW_OSC3 };
    static const int  ENVS[0x02] = { RACK_ROW_ENV2, RACK_ROW_ENV3 };
    static const int  FILTER_IDS[0x01] = { 0x00 };
    const RACK_BELL*  bell     = Bell(s);
    const int         partials = BellPartials(bell);

    Link(writer, s);

    for (int i = 0x00; i < partials; i++)
    {
        Vco(writer, ModuleId(s, OSCS[i]), bell->semis[i] + bell->octave * 12.0f, RACK_MOD_NONE, 0.0f);
    }

    Mixer(writer, ModuleId(s, RACK_ROW_SOURCE), 1.0f, bell->levels[0x00], bell->levels[0x01], bell->levels[0x02], 0.0f);

    for (int i = 0x01; i < partials; i++)
    {
        Envelope(writer, ModuleId(s, ENVS[i - 0x01]), bell->decay[i - 0x01]);
    }

    ModuleBegin(writer, ModuleId(s, RACK_ROW_FILTER), "Fundamental", "VCF");
    ModuleParams(writer, &bell->cutoff, FILTER_IDS, 0x01);
    ModuleEnd(writer);

    Envelope (writer, ModuleId(s, RACK_ROW_ADSR), bell->amp);
    Amplifier(writer, ModuleId(s, RACK_ROW_AMP));

    Output(writer, s, last);
}

static void BellCables(RACK_WRITER* writer, int s, int previous)
{
    static const int OSCS[0x03] = { RACK_ROW_OSC, RACK_ROW_OSC2, RACK_ROW_OSC3 };
    static const int ENVS[0x02] = { RACK_ROW_ENV2, RACK_ROW_ENV3 };
    const RACK_BELL* bell     = Bell(s);
    const int        partials = BellPartials(bell);
    const int        link     = ModuleId(s, RACK_ROW_LINK  );
    const int        source   = ModuleId(s, RACK_ROW_SOURCE);
    const int        filter   = ModuleId(s, RACK_ROW_FILTER);
    const int        adsr     = ModuleId(s, RACK_ROW_ADSR  );
    const int        amp      = ModuleId(s, RACK_ROW_AMP   );

    for (int i = 0x00; i < partials; i++)
    {
        Cable(writer, link, RACK_OUT_PITCH, ModuleId(s, OSCS[i]), RACK_VCO_PITCH, "#0986ad");
        Cable(writer, ModuleId(s, OSCS[i]), RACK_WAVE_SIN, source, RACK_MIXER_CH + i, "#c9b70e");

        if (i == 0x00)
            continue;

        Gated(writer, s, ModuleId(s, ENVS[i - 0x01]));
        Cable(writer, ModuleId(s, ENVS[i - 0x01]), 0x00, source, RACK_MIXER_CV + i, "#c91847");
    }

    Cable(writer, source, 0x00, filter, RACK_VCF_IN, "#c9b70e");
    Gated(writer, s, adsr);
    Cable(writer, filter, 0x00, amp, RACK_VCA_IN, "#c9b70e");
    Cable(writer, adsr,   0x00, amp, RACK_VCA_CV, "#c91847");

    OutputCables(writer, s, amp, previous);
}

static void SectionModules(RACK_WRITER* writer, int s, bool last)
{
    if (RACK_KINDS[s] == RACK_KIND_PIANO)
        PianoModules(writer, s, last);
    else if (RACK_KINDS[s] == RACK_KIND_BELL)
        BellModules(writer, s, last);
    else
        VoiceModules(writer, s, last);
}

static void SectionCables(RACK_WRITER* writer, int s, int previous)
{
    if (RACK_KINDS[s] == RACK_KIND_PIANO)
        PianoCables(writer, s, previous);
    else if (RACK_KINDS[s] == RACK_KIND_BELL)
        BellCables(writer, s, previous);
    else
        VoiceCables(writer, s, previous);
}
//----------------------------------------------------------------------
bool RackExport(const char* path)
{
    RACK_WRITER writer = { 0x00 };
    int         last [RACK_BUSES];
    int         previous[RACK_ROWS];

    for (int b = 0x00; b < RACK_BUSES; b++)
    {
        last[b] = -0x01;
    }

    for (int s = 0x00; s < RACK_ROWS; s++)
    {
        const int bus = RACK_VOICES[s].bus;

        previous[s] = last[bus];
        last[bus]   = s;
    }

    writer.file = fopen(path, "wb");
    if (writer.file == NULL)
    {
        Log("[rack] failed to create patch file");
        return false;
    }

    fprintf(writer.file, "{\n  \"version\": \"%s\",\n  \"zoom\": 0.8,\n  \"gridOffset\": [-1.0, -1.0],\n  \"modules\": [", RACK_VERSION);

    for (int s = 0x00; s < RACK_ROWS; s++)
    {
        SectionModules(&writer, s, last[RACK_VOICES[s].bus] == s);
    }

    static const int   HALL_IDS   [] = { 0x00,  0x01,  0x02,   0x03,  0x05,  0x06,  0x07,  0x0A, 0x0B, 0x0C };
    static const float HALL_VALUES[] = { 1.0f,  0.30f, 0.015f, 3.50f, 0.65f, 10.0f, 0.60f, 0.1f, 0.5f, 0.5f };

    ModuleBegin(&writer, RACK_HALL, "Valley", "Plateau");
    ModuleParams(&writer, HALL_VALUES, HALL_IDS, (int)(sizeof(HALL_IDS) / sizeof(HALL_IDS[0x00])));
    ModuleEnd(&writer);

    Mixer(&writer, RACK_LEFT, RACK_MASTER, 1.0f, 1.0f, 0.0f, 0.0f);
    Mixer(&writer, RACK_RIGHT, RACK_MASTER, 1.0f, 1.0f, 0.0f, 0.0f);

    ModuleBegin(&writer, RACK_AUDIO, "Core", "AudioInterface2");
    Speaker(&writer);
    ModuleEnd(&writer);

    fprintf(writer.file, "\n  ],\n  \"cables\": [");

    for (int s = 0x00; s < RACK_ROWS; s++)
    {
        SectionCables(&writer, s, previous[s]);
    }

    const int keys  = ModuleId(last[RACK_BUS_KEYS ], RACK_ROW_MIX);
    const int drums = ModuleId(last[RACK_BUS_DRUMS], RACK_ROW_MIX);

    Cable(&writer, keys,       0x00, RACK_HALL,  0x00,                 "#ffffff");
    Cable(&writer, keys,       0x00, RACK_HALL,  0x01,                 "#ffffff");
    Cable(&writer, RACK_HALL,  0x00, RACK_LEFT,  RACK_MIXER_CH + 0x00, "#ffffff");
    Cable(&writer, RACK_HALL,  0x01, RACK_RIGHT, RACK_MIXER_CH + 0x00, "#ffffff");
    Cable(&writer, drums,      0x00, RACK_LEFT,  RACK_MIXER_CH + 0x01, "#ffffff");
    Cable(&writer, drums,      0x00, RACK_RIGHT, RACK_MIXER_CH + 0x01, "#ffffff");
    Cable(&writer, RACK_LEFT,  0x00, RACK_AUDIO, 0x00,                 "#ffffff");
    Cable(&writer, RACK_RIGHT, 0x00, RACK_AUDIO, 0x01,                 "#ffffff");

    fprintf(writer.file, "\n  ]\n}\n");
    fclose(writer.file);

    Log("[rack] patch written: %s", path);
    return true;
}
