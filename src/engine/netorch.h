#pragma once

//----------------------------------------------------------------------
int NetorchStart(const char* options);

void NetorchStop(void);

int NetorchFrame(char* buffer, int size);

int NetorchStatus(char* buffer, int size);

int NetorchExportRack(const char* path);

const char* NetorchLast(void);
//----------------------------------------------------------------------