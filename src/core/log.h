#pragma once

#include <stdbool.h>

//----------------------------------------------------------------------
bool LogOpen(const char* path);

void LogClose(void);

void Log(const char* format, ...);

const char* LogLast(void);
//----------------------------------------------------------------------