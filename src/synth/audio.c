#include "audio.h"

#include <string.h>

#include "../core/clock.h"
#include "../core/log.h"

static void BlockFill(AUDIO* audio, int16_t* block)
{
    audio->render(audio->context, audio->mix, AUDIO_FRAMES);

    for (int i = 0x00; i < AUDIO_FRAMES * 0x02; i++)
    {
        float value = audio->mix[i];

        if (value >  1.0f) value =  1.0f;
        if (value < -1.0f) value = -1.0f;

        block[i] = (int16_t)(value * 32767.0f);
    }
}

static DWORD WINAPI DeviceThread(LPVOID context)
{
    AUDIO* audio = (AUDIO*)context;

    for (int i = 0x00; i < AUDIO_BUFFERS; i++)
    {
        BlockFill(audio, audio->blocks[i]);
        waveOutWrite(audio->device, &audio->headers[i], sizeof(WAVEHDR));
    }

    while (audio->running != 0x00)
    {
        WaitForSingleObject(audio->event, 0x64);

        for (int i = 0x00; i < AUDIO_BUFFERS; i++)
        {
            if ((audio->headers[i].dwFlags & WHDR_DONE) == 0x00)
                continue;

            if (audio->running == 0x00)
                break;

            BlockFill(audio, audio->blocks[i]);
            waveOutWrite(audio->device, &audio->headers[i], sizeof(WAVEHDR));
        }
    }

    return 0x00;
}

static DWORD WINAPI SilentThread(LPVOID context)
{
    AUDIO*       audio  = (AUDIO*)context;
    const double period = (double)AUDIO_FRAMES / (double)AUDIO_RATE;
    double       next   = ClockNow();

    while (audio->running != 0x00)
    {
        audio->render(audio->context, audio->mix, AUDIO_FRAMES);
        next += period;

        const double wait = next - ClockNow();
        if (wait > 0.0)
            Sleep((DWORD)(wait * 1000.0));
    }

    return 0x00;
}

static bool DeviceOpen(AUDIO* audio)
{
    WAVEFORMATEX format = { 0x00 };

    format.wFormatTag      = WAVE_FORMAT_PCM;
    format.nChannels       = 0x02;
    format.nSamplesPerSec  = AUDIO_RATE;
    format.wBitsPerSample  = 0x10;
    format.nBlockAlign     = 0x04;
    format.nAvgBytesPerSec = AUDIO_RATE * 0x04;
    format.cbSize          = 0x00;

    if (waveOutOpen(&audio->device, WAVE_MAPPER, &format, (DWORD_PTR)audio->event, 0x00, CALLBACK_EVENT) != MMSYSERR_NOERROR)
    {
        Log("[audio] no output device, running silent clock");
        return false;
    }

    for (int i = 0x00; i < AUDIO_BUFFERS; i++)
    {
        WAVEHDR* header = &audio->headers[i];

        header->lpData         = (LPSTR)audio->blocks[i];
        header->dwBufferLength = sizeof(audio->blocks[i]);
        header->dwFlags        = 0x00;

        if (waveOutPrepareHeader(audio->device, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
        {
            Log("[audio] failed to prepare buffer");
            waveOutClose(audio->device);
            return false;
        }
    }

    return true;
}

bool AudioInit(AUDIO* audio, AUDIO_RENDER render, void* context)
{
    memset(audio, 0x00, sizeof(AUDIO));

    audio->device  = NULL;
    audio->event   = CreateEventA(NULL, FALSE, FALSE, NULL);
    audio->thread  = NULL;
    audio->render  = render;
    audio->context = context;
    audio->running = 0x01;
    audio->opened  = false;

    if (audio->event == NULL)
    {
        Log("[audio] failed to create event");
        return false;
    }

    audio->opened = DeviceOpen(audio);
    audio->thread = CreateThread(NULL, 0x00, audio->opened ? DeviceThread : SilentThread, audio, 0x00, NULL);

    if (audio->thread == NULL)
    {
        Log("[audio] failed to start thread");
        AudioFree(audio);
        return false;
    }

    SetThreadPriority(audio->thread, THREAD_PRIORITY_TIME_CRITICAL);
    return true;
}

void AudioFree(AUDIO* audio)
{
    InterlockedExchange(&audio->running, 0x00);

    if (audio->thread != NULL)
    {
        SetEvent(audio->event);
        WaitForSingleObject(audio->thread, INFINITE);
        CloseHandle(audio->thread);
        audio->thread = NULL;
    }

    if (audio->opened)
    {
        waveOutReset(audio->device);

        for (int i = 0x00; i < AUDIO_BUFFERS; i++)
        {
            waveOutUnprepareHeader(audio->device, &audio->headers[i], sizeof(WAVEHDR));
        }

        waveOutClose(audio->device);
        audio->opened = false;
    }

    if (audio->event != NULL)
    {
        CloseHandle(audio->event);
        audio->event = NULL;
    }
}