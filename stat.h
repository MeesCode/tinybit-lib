#ifndef STAT_H
#define STAT_H

#include <stdint.h>

#include "tinybit.h"

// the cycle estimates are calibrated on an RP2350 at 200 MHz with the benchmark game
#define CYCLE_BUDGET      2500000  // estimated cycles that fit in a frame at 60 fps, with margin
#define LUA_OPCODE_CYCLES 50       // a Lua opcode costs ~50 cycles on average
#define LUA_CCALL_CYCLES  180      // calling a C function from Lua (checks, call info, return)...
#define LUA_CARG_CYCLES   30       // ...plus per argument (reading and converting it)

enum CycleSource { STAT_GRAPHICS, STAT_LUA_VM, STAT_LUA_POOL, STAT_AUDIO, STAT_OTHER, STAT_COUNT };

void cycles_init();
void register_cycles(uint32_t cycles, enum CycleSource);
void register_lua_cycles();
void end_frame_cycles();
struct TinyBitCycles get_frame_cycles();
struct TinyBitCycles get_current_frame_cycles();

#endif
