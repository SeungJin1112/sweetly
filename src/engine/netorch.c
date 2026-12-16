#include "netorch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../bridge/rack.h"
#include "../core/log.h"
#include "engine.h"

static void OptionApply(ENGINE_OPTIONS* options, const char* key, const char* value)
{
    if      (strcmp(key, "simulate") == 0x00) options->simulate = atoi(value) != 0x00;
    else if (strcmp(key, "audible" ) == 0x00) options->audible  = atoi(value) != 0x00;
    else if (strcmp(key, "volume"  ) == 0x00) options->volume   = (float)atof(value);
    else if (strcmp(key, "midi"    ) == 0x00) snprintf(options->midi,  sizeof(options->midi ), "%s", value);
    else if (strcmp(key, "score"   ) == 0x00) snprintf(options->score, sizeof(options->score), "%s", value);
    else if (strcmp(key, "song"    ) == 0x00) snprintf(options->song,  sizeof(options->song ), "%s", value);
    else if (strcmp(key, "log"     ) == 0x00) snprintf(options->log,   sizeof(options->log  ), "%s", value);
    else Log("[netorch] unknown option: %s", key);
}

static void OptionParse(ENGINE_OPTIONS* options, const char* text)
{
    char  copy[0x400];
    char* context = NULL;

    snprintf(copy, sizeof(copy), "%s", (text != NULL) ? text : "");

    for (char* pair = strtok_s(copy, ";", &context); pair != NULL; pair = strtok_s(NULL, ";", &context))
    {
        char* equal = strchr(pair, '=');
        if (equal == NULL)
            continue;

        *equal = 0x00;
        OptionApply(options, pair, equal + 0x01);
    }
}

int NetorchStart(const char* options)
{
    ENGINE_OPTIONS parsed;

    EngineDefaults(&parsed);
    OptionParse(&parsed, options);

    return EngineStart(&parsed) ? 0x01 : 0x00;
}

void NetorchStop(void)
{
    EngineStop();
}

int NetorchFrame(char* buffer, int size)
{
    return EngineFrame(buffer, size);
}

int NetorchStatus(char* buffer, int size)
{
    return EngineStatus(buffer, size);
}

int NetorchExportRack(const char* path)
{
    return RackExport(path) ? 0x01 : 0x00;
}

const char* NetorchLast(void)
{
    return LogLast();
}