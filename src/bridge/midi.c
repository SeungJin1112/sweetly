#include "midi.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/log.h"
#include "../core/section.h"

static const float        MIDI_GATE_FLOOR = 1.5f;
static const int          MIDI_MOD_STEP   = 0x06;
static const char* const MIDI_AUTO    [0x04]          = { "loopmidi", "netorch", "rack", "virtual" };
static const int         MIDI_PROGRAMS[SECTION_COUNT] = { 0x30, 0x00, 0x49, 0x08, 0x2B, 0x3C, 0x2F };

static void Lower(char* text)
{
    for (; *text != 0x00; text++)
    {
        *text = (char)tolower((unsigned char)*text);
    }
}

static bool NameMatch(const char* name, const char* pattern)
{
    char left [0x40];
    char right[0x40];

    snprintf(left,  sizeof(left ), "%s", name   );
    snprintf(right, sizeof(right), "%s", pattern);
    Lower(left );
    Lower(right);

    return strstr(left, right) != NULL;
}

static int DeviceFind(const char* match)
{
    const UINT count = midiOutGetNumDevs();

    if (match != NULL && match[0x00] >= '0' && match[0x00] <= '9')
    {
        const int index = atoi(match);
        return (index < (int)count) ? index : -0x01;
    }

    for (UINT i = 0x00; i < count; i++)
    {
        MIDIOUTCAPSA caps;

        if (midiOutGetDevCapsA(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
            continue;

        if (match != NULL && match[0x00] != 0x00)
        {
            if (NameMatch(caps.szPname, match))
                return (int)i;
            continue;
        }

        for (int k = 0x00; k < 0x04; k++)
        {
            if (NameMatch(caps.szPname, MIDI_AUTO[k]))
                return (int)i;
        }
    }

    return -0x01;
}

static void RowSend(MIDI* midi, int channel, bool full)
{
    char            address[0x20];
    const MIDI_ROW* row = &midi->rows[channel];

    if (midi->link.opened == false)
        return;

    if (full)
    {
        snprintf(address, sizeof(address), "/r%d/pitch", channel + 0x01);
        OscSendFloats(&midi->link, address, row->pitch, row->count);
    }

    snprintf(address, sizeof(address), "/r%d/gate", channel + 0x01);
    OscSendFloats(&midi->link, address, row->gate, row->count);
}

static void RowFlush(MIDI* midi, int channel)
{
    MIDI_ROW* row = &midi->rows[channel];

    if (row->dirty > 0x00)
        RowSend(midi, channel, row->dirty > 0x01);

    row->dirty = 0x00;
    memset(row->fresh, 0x00, sizeof(row->fresh));
}

static void LinkInit(MIDI* midi)
{
    static const int VOICES[MIDI_ROWS] = { 0x10, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x06 };

    if (OscInit(&midi->link, "127.0.0.1", MIDI_PORT) == false)
        return;

    for (int c = 0x00; c < MIDI_ROWS; c++)
    {
        midi->rows[c].count = VOICES[c];

        for (int v = 0x00; v < MIDI_VOICES; v++)
        {
            midi->rows[c].notes[v] = -0x01;
        }

        RowSend(midi, c, true);
    }

    Log("[midi] vcv osc link: 127.0.0.1:%d", MIDI_PORT);
}

static void Send(MIDI* midi, int status, int first, int second)
{
    if (midi->opened == false)
        return;

    midiOutShortMsg(midi->device, (DWORD)(status | (first << 0x08) | (second << 0x10)));
}

bool MidiInit(MIDI* midi, const char* match)
{
    memset(midi, 0x00, sizeof(MIDI));

    midi->device = NULL;
    midi->opened = false;

    for (int i = 0x00; i < 0x10; i++)
    {
        midi->controls[i] = -0x01;
    }

    for (int i = 0x00; i < MIDI_ROWS; i++)
    {
        midi->sent[i] = -0x80;
    }

    if (match != NULL && strcmp(match, "none") == 0x00)
        return false;

    const int index = DeviceFind(match);
    if (index < 0x00)
    {
        LinkInit(midi);
        snprintf(midi->name, sizeof(midi->name), "osc %d", MIDI_PORT);
        Log("[midi] no matching midi output, osc link only");
        return midi->link.opened;
    }

    MIDIOUTCAPSA caps;
    if (midiOutGetDevCapsA((UINT)index, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
    {
        Log("[midi] failed to read device caps");
        return false;
    }

    if (midiOutOpen(&midi->device, (UINT)index, 0x00, 0x00, CALLBACK_NULL) != MMSYSERR_NOERROR)
    {
        Log("[midi] failed to open %s", caps.szPname);
        return false;
    }

    midi->opened = true;
    snprintf(midi->name, sizeof(midi->name), "%s", caps.szPname);

    for (int s = 0x00; s < SECTION_COUNT; s++)
    {
        Send(midi, 0xC0 | s, MIDI_PROGRAMS[s], 0x00);
    }

    Log("[midi] output: %s", midi->name);
    return true;
}

void MidiFree(MIDI* midi)
{
    if (midi->link.opened)
    {
        for (int c = 0x00; c < MIDI_ROWS; c++)
        {
            memset(midi->rows[c].gate, 0x00, sizeof(midi->rows[c].gate));
            RowSend(midi, c, false);
        }

        OscFree(&midi->link);
    }

    if (midi->opened == false)
        return;

    for (int channel = 0x00; channel < 0x10; channel++)
    {
        Send(midi, 0xB0 | channel, 0x7B, 0x00);
    }

    midiOutReset(midi->device);
    midiOutClose(midi->device);
    midi->opened = false;
}

void MidiNoteOn(MIDI* midi, int channel, int note, int velocity)
{
    Send(midi, 0x90 | (channel & 0x0F), note & 0x7F, (velocity < 0x01) ? 0x01 : velocity & 0x7F);

    if (channel < 0x00 || channel >= MIDI_ROWS)
        return;

    MIDI_ROW* row   = &midi->rows[channel];
    int       voice = -0x01;

    for (int v = 0x00; v < row->count; v++)
    {
        if (row->gate[v] <= 0.0f && (voice < 0x00 || row->stamp[v] < row->stamp[voice]))
            voice = v;
    }

    if (voice < 0x00)
    {
        voice = 0x00;
        for (int v = 0x01; v < row->count; v++)
        {
            if (row->stamp[v] < row->stamp[voice])
                voice = v;
        }
    }

    if (row->fresh[voice])
        RowFlush(midi, channel);

    row->notes [voice] = note;
    row->pitch [voice] = (float)(note - 0x3C) / 12.0f;
    row->weight[voice] = (float)((velocity < 0x01) ? 0x01 : velocity & 0x7F) * 10.0f / 127.0f;
    row->gate  [voice] = (row->weight[voice] < MIDI_GATE_FLOOR) ? MIDI_GATE_FLOOR : row->weight[voice];
    row->stamp [voice] = ++row->clock;
    row->dirty         = 0x02;
}

void MidiNoteOff(MIDI* midi, int channel, int note)
{
    Send(midi, 0x80 | (channel & 0x0F), note & 0x7F, 0x00);

    if (channel < 0x00 || channel >= MIDI_ROWS)
        return;

    MIDI_ROW* row = &midi->rows[channel];

    for (int v = 0x00; v < MIDI_VOICES; v++)
    {
        if (row->notes[v] == note && row->gate[v] > 0.0f)
        {
            row->gate [v] = 0.0f;
            row->stamp[v] = ++row->clock;
            row->fresh[v] = true;
            if (row->dirty < 0x01)
                row->dirty = 0x01;
            return;
        }
    }
}

void MidiFlush(MIDI* midi)
{
    for (int c = 0x00; c < MIDI_ROWS; c++)
    {
        RowFlush(midi, c);
    }
}

void MidiControl(MIDI* midi, int channel, int control, int value)
{
    if (midi->controls[channel & 0x0F] == value)
        return;

    midi->controls[channel & 0x0F] = value;
    Send(midi, 0xB0 | (channel & 0x0F), control & 0x7F, value & 0x7F);

    if (control == 0x01 && channel >= 0x00 && channel < MIDI_ROWS && midi->link.opened && abs(value - midi->sent[channel]) >= MIDI_MOD_STEP)
    {
        midi->sent[channel] = value;
        char        address[0x20];
        const float mod = (float)(value & 0x7F) * 10.0f / 127.0f;

        snprintf(address, sizeof(address), "/r%d/mod", channel + 0x01);
        OscSendFloats(&midi->link, address, &mod, 0x01);
    }
}

int MidiList(char* buffer, size_t size)
{
    const UINT count = midiOutGetNumDevs();
    size_t     used  = 0x00;

    buffer[0x00] = 0x00;

    for (UINT i = 0x00; i < count && used < size; i++)
    {
        MIDIOUTCAPSA caps;

        if (midiOutGetDevCapsA(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
            continue;

        used += (size_t)snprintf(buffer + used, size - used, "  [%u] %s\n", i, caps.szPname);
    }

    return (int)count;
}