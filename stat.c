#include <string.h>

#include "stat.h"

#define CYCLE_BUDGET 2500000

static uint32_t cycles[STAT_COUNT];        // the frame being built
static uint32_t last_frame[STAT_COUNT];    // the last finished frame

void cycles_init(){
    memset(cycles, 0, sizeof(cycles));
    memset(last_frame, 0, sizeof(last_frame));
}

void register_cycles(uint32_t c, enum CycleSource src){
    cycles[src] += c;
}

// called once at the end of every tinybit_loop()
void end_frame_cycles(){
    memcpy(last_frame, cycles, sizeof(cycles));
    memset(cycles, 0, sizeof(cycles));
}

struct TinyBitCycles get_frame_cycles(){
    struct TinyBitCycles c = {
        .graphics = last_frame[STAT_GRAPHICS],
        .lua_vm   = last_frame[STAT_LUA_VM],
        .lua_pool = last_frame[STAT_LUA_POOL],
        .audio    = last_frame[STAT_AUDIO],
        .other    = last_frame[STAT_OTHER],
        .budget   = CYCLE_BUDGET,
    };
    c.total = c.graphics + c.lua_vm + c.lua_pool + c.audio + c.other;
    return c;
}
