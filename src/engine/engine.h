#pragma once

#include <stdbool.h>

//----------------------------------------------------------------------
typedef struct _ENGINE_OPTIONS
{
    bool  simulate;
    bool  audible;
    float volume;
    char  midi [0x40];
    char  score[0x104];
    char  song [0x104];
    char  log  [0x104];
} ENGINE_OPTIONS, *PENGINE_OPTIONS;
//----------------------------------------------------------------------
void EngineDefaults(ENGINE_OPTIONS* options);

bool EngineStart(const ENGINE_OPTIONS* options);

void EngineStop(void);

bool EngineRunning(void);

int EngineFrame(char* buffer, int size);

int EngineStatus(char* buffer, int size);
//----------------------------------------------------------------------