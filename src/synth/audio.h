#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <windows.h>
#include <mmsystem.h>

//----------------------------------------------------------------------
enum
{
    AUDIO_RATE    = 0xBB80,
    AUDIO_FRAMES  = 0x0200,
    AUDIO_BUFFERS = 0x0006
};
//----------------------------------------------------------------------
typedef void (*AUDIO_RENDER)(void* context, float* out, int frames);
//----------------------------------------------------------------------
typedef struct _AUDIO
{
    HWAVEOUT      device;
    HANDLE        event;
    HANDLE        thread;
    WAVEHDR       headers[AUDIO_BUFFERS];
    int16_t       blocks [AUDIO_BUFFERS][AUDIO_FRAMES * 0x02];
    float         mix    [AUDIO_FRAMES * 0x02];
    AUDIO_RENDER  render;
    void*         context;
    volatile LONG running;
    bool          opened;
} AUDIO, *PAUDIO;
//----------------------------------------------------------------------
bool AudioInit(AUDIO* audio, AUDIO_RENDER render, void* context);

void AudioFree(AUDIO* audio);
//----------------------------------------------------------------------