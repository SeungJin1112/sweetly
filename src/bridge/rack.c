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

static const float RACK_CUTOFF   [RACK_ROWS]       = { 0.58f, 0.55f, 0.36f, 0.60f, 0.70f, 0.85f, 0.90f, 0.75f };
static const float RACK_RESONANCE[RACK_ROWS]       = { 0.10f, 0.10f, 0.05f, 0.05f, 0.35f, 0.30f, 0.05f, 0.05f };
static const float RACK_SWEEP    [RACK_ROWS]       = { 0.24f, 0.40f, 0.40f, 0.20f, 0.40f, 0.40f, 0.40f, 0.40f };
static const float RACK_ENVELOPE [RACK_ROWS][0x04] =
{
    { 0.00f, 0.82f, 0.10f, 0.66f },
    { 0.00f, 0.30f, 0.00f, 0.15f },
    { 0.00f, 0.68f, 0.00f, 0.45f },
    { 0.00f, 0.76f, 0.10f, 0.60f },
    { 0.00f, 0.48f, 0.00f, 0.30f },
    { 0.00f, 0.12f, 0.00f, 0.10f },
    { 0.00f, 0.75f, 0.00f, 0.60f },
    { 0.19f, 0.80f, 0.00f, 0.55f }
};
static const float RACK_MIX      [RACK_ROWS]       = { 0.66f, 0.80f, 0.70f, 0.52f, 0.70f, 0.60f, 0.30f, 0.30f };

enum
{
    RACK_WAVE_SIN   = 0x0000,
    RACK_WAVE_TRI   = 0x0001,
    RACK_WAVE_SAW   = 0x0002,
    RACK_WAVE_SQR   = 0x0003,
    RACK_ROW_LINK   = 0x0000,
    RACK_ROW_OSC    = 0x0001,
    RACK_ROW_FILTER = 0x0002,
    RACK_ROW_ADSR   = 0x0003,
    RACK_ROW_AMP    = 0x0004,
    RACK_ROW_GAIN   = 0x0005,
    RACK_ROW_MIX    = 0x0006,
    RACK_OUT_PITCH  = 0x0000,
    RACK_OUT_GATE   = 0x0001,
    RACK_OUT_VEL    = 0x0002,
    RACK_OUT_MOD    = 0x0005,
    RACK_OUT_RETRIG = 0x0006,
    RACK_IN_RETRIG  = 0x0005,
    RACK_WINMM      = 0x0004,
    RACK_WIDTH      = 0x0008,
    RACK_WASAPI     = 0x0008,
    RACK_AUDIO      = 0x0100,
    RACK_HALL       = 0x0101,
    RACK_HALL_WIDTH = 0x000C
};

DEFINE_GUID(RACK_ENUMERATOR, 0xBCDE0395, 0xE52F, 0x467C, 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E);
DEFINE_GUID(RACK_DEVICES,    0xA95664D2, 0x9614, 0x4F35, 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6);

static const int RACK_WAVES[RACK_ROWS] = { RACK_WAVE_SAW, RACK_WAVE_SIN, RACK_WAVE_SAW, RACK_WAVE_TRI, RACK_WAVE_SIN, RACK_WAVE_SIN, RACK_WAVE_SIN, RACK_WAVE_SIN };
//----------------------------------------------------------------------
static bool NoiseRow(int section)
{
    return section == SECTION_SNARE || section == SECTION_HATS;
}

static int ModuleId(int section, int part)
{
    return (section + 0x01) * 0x10 + part;
}

static void ModuleBegin(RACK_WRITER* writer, int id, const char* plugin, const char* model, int x, int y)
{
    const char* version = (strcmp(plugin, "Valley") == 0x00) ? RACK_VALLEY : RACK_VERSION;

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
    static const int VOICES[RACK_ROWS] = { 0x10, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x06 };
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

    fprintf(writer->file, ", \"data\": {\"pwRange\": 0.0, \"smooth\": false, \"channels\": %d, \"polyMode\": 0, \"clockDivision\": 24, \"lastPitch\": 8192, \"lastMod\": 0, \"midi\": {\"driver\": %d, \"deviceName\": \"%s\", \"channel\": %d}}", VOICES[s], RACK_WINMM, port, s);
}

static void SectionModules(RACK_WRITER* writer, int s)
{
    static const int FILTER_IDS[0x03] = { 0x00, 0x02, 0x03 };
    static const int ADSR_IDS  [0x04] = { 0x00, 0x01, 0x02, 0x03 };
    static const int LEVEL_IDS [0x01] = { 0x00 };
    static const int OSC_IDS   [0x01] = { 0x02 };
    static const int MIXER_IDS [0x05] = { 0x00, 0x01, 0x02, 0x03, 0x04 };

    const int   row      = s;
    const float filter[] = { RACK_CUTOFF[s], RACK_RESONANCE[s], RACK_SWEEP[s] };
    const float level [] = { 1.0f };
    const float pitch [] = { 0.0f };
    const float mix   [] = { (s == RACK_ROWS - 0x01) ? 0.40f : 1.0f, RACK_MIX[s], 1.0f, 0.0f, 0.0f };

    ModuleBegin(writer, ModuleId(s, RACK_ROW_LINK), "Core", "MIDIToCVInterface", 0x00, row);
    Receiver(writer, s);
    ModuleEnd(writer);

    if (NoiseRow(s))
    {
        ModuleBegin(writer, ModuleId(s, RACK_ROW_OSC), "Fundamental", "Noise", RACK_WIDTH, row);
        ModuleEnd(writer);
    }
    else
    {
        ModuleBegin(writer, ModuleId(s, RACK_ROW_OSC), "Fundamental", "VCO", RACK_WIDTH, row);
        ModuleParams(writer, pitch, OSC_IDS, 0x01);
        ModuleEnd(writer);
    }

    ModuleBegin(writer, ModuleId(s, RACK_ROW_FILTER), "Fundamental", "VCF", RACK_WIDTH + 0x0B, row);
    ModuleParams(writer, filter, FILTER_IDS, 0x03);
    ModuleEnd(writer);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_ADSR), "Fundamental", "ADSR", RACK_WIDTH + 0x14, row);
    ModuleParams(writer, RACK_ENVELOPE[s], ADSR_IDS, 0x04);
    ModuleEnd(writer);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_AMP), "Fundamental", "VCA-1", RACK_WIDTH + 0x1E, row);
    ModuleParams(writer, level, LEVEL_IDS, 0x01);
    ModuleEnd(writer);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_GAIN), "Fundamental", "VCA-1", RACK_WIDTH + 0x22, row);
    ModuleParams(writer, level, LEVEL_IDS, 0x01);
    ModuleEnd(writer);

    ModuleBegin(writer, ModuleId(s, RACK_ROW_MIX), "Fundamental", "VCMixer", RACK_WIDTH + 0x25, row);
    ModuleParams(writer, mix, MIXER_IDS, 0x05);
    ModuleEnd(writer);
}

static void SectionCables(RACK_WRITER* writer, int s)
{
    const int link   = ModuleId(s, RACK_ROW_LINK  );
    const int osc    = ModuleId(s, RACK_ROW_OSC   );
    const int filter = ModuleId(s, RACK_ROW_FILTER);
    const int adsr   = ModuleId(s, RACK_ROW_ADSR  );
    const int amp    = ModuleId(s, RACK_ROW_AMP   );
    const int gain   = ModuleId(s, RACK_ROW_GAIN  );
    const int mix    = ModuleId(s, RACK_ROW_MIX   );

    if (NoiseRow(s))
    {
        Cable(writer, osc,  0x00,           filter, 0x03, "#c9b70e");
        Cable(writer, link, RACK_OUT_PITCH, filter, 0x00, "#0986ad");
    }
    else
    {
        Cable(writer, link, RACK_OUT_PITCH, osc,    0x00, "#0986ad");
        Cable(writer, osc,  RACK_WAVES[s],  filter, 0x03, "#c9b70e");
        if (s == SECTION_CHORDS || s == SECTION_LEAD)
            Cable(writer, adsr, 0x00, filter, 0x00, "#c91847");
        else if (s != SECTION_BASS)
            Cable(writer, link, RACK_OUT_MOD, filter, 0x00, "#0c8e15");
    }

    Cable(writer, link,   RACK_OUT_GATE, adsr, 0x04, "#c91847");
    Cable(writer, filter, 0x00,          amp,  0x01, "#c9b70e");
    Cable(writer, adsr,   0x00,          amp,  0x00, "#c91847");
    Cable(writer, amp,    0x00,          gain, 0x01, "#c9b70e");
    Cable(writer, link,   RACK_OUT_VEL,  gain, 0x00, "#0c8e15");
    Cable(writer, link,   RACK_OUT_RETRIG, adsr, RACK_IN_RETRIG, "#c91847");

    Cable(writer, gain, 0x00, mix, 0x01, "#ffffff");

    if (s > 0x00)
        Cable(writer, ModuleId(s - 0x01, RACK_ROW_MIX), 0x00, mix, 0x02, "#ffffff");
}
//----------------------------------------------------------------------
bool RackExport(const char* path)
{
    RACK_WRITER writer = { 0x00 };

    writer.file = fopen(path, "wb");
    if (writer.file == NULL)
    {
        Log("[rack] failed to create patch file");
        return false;
    }

    fprintf(writer.file, "{\n  \"version\": \"%s\",\n  \"zoom\": 0.8,\n  \"gridOffset\": [-1.0, -1.0],\n  \"modules\": [", RACK_VERSION);

    for (int s = 0x00; s < RACK_ROWS; s++)
    {
        SectionModules(&writer, s);
    }

    static const int   HALL_IDS   [] = { 0x00,  0x01,  0x02,   0x03,  0x05,  0x06,  0x07,  0x0A, 0x0B, 0x0C };
    static const float HALL_VALUES[] = { 1.0f,  0.22f, 0.015f, 3.50f, 0.65f, 10.0f, 0.60f, 0.1f, 0.5f, 0.5f };

    ModuleBegin(&writer, RACK_HALL, "Valley", "Plateau", RACK_WIDTH + 0x25, RACK_ROWS);
    ModuleParams(&writer, HALL_VALUES, HALL_IDS, (int)(sizeof(HALL_IDS) / sizeof(HALL_IDS[0x00])));
    ModuleEnd(&writer);

    ModuleBegin(&writer, RACK_AUDIO, "Core", "AudioInterface2", RACK_WIDTH + 0x25 + RACK_HALL_WIDTH, RACK_ROWS);
    Speaker(&writer);
    ModuleEnd(&writer);

    fprintf(writer.file, "\n  ],\n  \"cables\": [");

    for (int s = 0x00; s < RACK_ROWS; s++)
    {
        SectionCables(&writer, s);
    }

    Cable(&writer, ModuleId(RACK_ROWS - 0x01, RACK_ROW_MIX), 0x00, RACK_HALL,  0x00, "#ffffff");
    Cable(&writer, ModuleId(RACK_ROWS - 0x01, RACK_ROW_MIX), 0x00, RACK_HALL,  0x01, "#ffffff");
    Cable(&writer, RACK_HALL,                                0x00, RACK_AUDIO, 0x00, "#ffffff");
    Cable(&writer, RACK_HALL,                                0x01, RACK_AUDIO, 0x01, "#ffffff");

    fprintf(writer.file, "\n  ]\n}\n");
    fclose(writer.file);

    Log("[rack] patch written: %s", path);
    return true;
}