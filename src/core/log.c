#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static FILE* gLogFile        = NULL;
static char  gLogLast[0x200] = { 0x00 };

bool LogOpen(const char* path)
{
    if (gLogFile != NULL)
        fclose(gLogFile);

    gLogFile = fopen(path, "a");
    if (gLogFile == NULL)
    {
        fprintf(stderr, "[log] failed to open log file\n");
        return false;
    }

    return true;
}

void LogClose(void)
{
    if (gLogFile == NULL)
        return;

    fclose(gLogFile);
    gLogFile = NULL;
}

void Log(const char* format, ...)
{
    va_list args;

    va_start(args, format);
    vsnprintf(gLogLast, sizeof(gLogLast), format, args);
    va_end(args);

    fprintf(stderr, "%s\n", gLogLast);

    if (gLogFile != NULL)
    {
        fprintf(gLogFile, "%s\n", gLogLast);
        fflush(gLogFile);
    }
}

const char* LogLast(void)
{
    return gLogLast;
}