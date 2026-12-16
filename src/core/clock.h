#pragma once

#include <stdint.h>

//----------------------------------------------------------------------
double ClockNow(void);

uint32_t ClockRandom(uint32_t* seed);

float ClockUniform(uint32_t* seed);
//----------------------------------------------------------------------