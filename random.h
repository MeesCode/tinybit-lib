#ifndef RANDOM_H
#define RANDOM_H

#include <stdint.h>
#include "memory.h"

// xorshift32: a tiny pseudo random generator that gives the same sequence on
// every platform (unlike the C library's rand()). The state must never be 0.
static inline uint32_t xorshift32(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

// rand()/srand() for games: the state lives in tinybit_memory->state.random_state
#define TB_RAND_MAX 0x7FFFFFFF

static inline int tb_rand(void) {
    return (int)(xorshift32(&tinybit_memory->state.random_state) >> 1);   // 0 .. TB_RAND_MAX
}

static inline void tb_srand(uint32_t seed) {
    tinybit_memory->state.random_state = seed ? seed : 0x9E3779B9;   // never 0
}

#endif
