#include <string.h>

#include "stat.h"
#include "lua/lua.h"

static uint32_t cycles[STAT_COUNT];        // the frame being built
static uint32_t last_frame[STAT_COUNT];    // the last finished frame

void cycles_init(){
    memset(cycles, 0, sizeof(cycles));
    memset(last_frame, 0, sizeof(last_frame));
}

void register_cycles(uint32_t c, enum CycleSource src){
    cycles[src] += c;
}

// Lua work not registered yet: opcodes and C function calls are counted inside Lua
static uint32_t pending_lua_cycles(){
    return lua_icount * LUA_OPCODE_CYCLES + lua_ccount * LUA_CCALL_CYCLES + lua_cargs * LUA_CARG_CYCLES;
}

// called at the end of every tinybit_loop(), before end_frame_cycles()
void register_lua_cycles(){
    register_cycles(pending_lua_cycles(), STAT_LUA_VM);
    lua_icount = 0;
    lua_ccount = 0;
    lua_cargs = 0;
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

// the frame so far; Lua work is only registered at the end of the frame, so add what ran until now
struct TinyBitCycles get_current_frame_cycles(){
    struct TinyBitCycles c = {
        .graphics = cycles[STAT_GRAPHICS],
        .lua_vm   = cycles[STAT_LUA_VM] + pending_lua_cycles(),
        .lua_pool = cycles[STAT_LUA_POOL],
        .audio    = cycles[STAT_AUDIO],
        .other    = cycles[STAT_OTHER],
        .budget   = CYCLE_BUDGET,
    };
    c.total = c.graphics + c.lua_vm + c.lua_pool + c.audio + c.other;
    return c;
}