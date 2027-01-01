#ifndef STAT_H
#define STAT_H

#include <stdint.h>

#include "tinybit.h"

enum CycleSource { STAT_GRAPHICS, STAT_LUA_VM, STAT_LUA_POOL, STAT_AUDIO, STAT_OTHER, STAT_COUNT };

void cycles_init();
void register_cycles(uint32_t cycles, enum CycleSource);
void end_frame_cycles();
struct TinyBitCycles get_frame_cycles();

#endif
