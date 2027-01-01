#include "lua_pool.h"

#include <stdbool.h>
#include <string.h>

#include "lua/lua.h"
#include "lua/lualib.h"
#include "lua/lauxlib.h"

#include "lua_functions.h"
#include "memory.h"
#include "stat.h"

// First-fit allocator for the Lua heap (tinybit_memory->lua_state).
//
// Blocks sit back to back in the heap, each with a small header. Free blocks
// are also linked into a list kept in address order, so allocating only looks
// at free blocks, and taking the first one that fits picks exactly the block a
// full heap scan would. Each header stores the previous block's size too, so a
// freed block finds and merges with its neighbours without scanning the heap.
//
// Memory cost is the same as a plain size+flag header: the free flag lives in
// the low bit of `size` (sizes are pointer-aligned), and the list links are
// stored inside the free blocks themselves.

struct BlockHeader {
    size_t size;       // usable size (excluding header); bit 0 set = free
    size_t prev_size;  // usable size of the block before this one (0 for the first)
};

// Links stored in the payload of a free block
struct FreeLinks {
    struct BlockHeader *next;
    struct BlockHeader *prev;
};

#define BLOCK_HDR_SIZE (sizeof(struct BlockHeader))
#define MIN_BLOCK_SIZE (sizeof(struct FreeLinks) > 8 ? sizeof(struct FreeLinks) : 8)
#define FREE_BIT ((size_t)1)

#define HEAP_START (tinybit_memory->lua_state)
#define HEAP_END   (tinybit_memory->lua_state + TB_MEM_LUA_STATE_SIZE)

static bool lua_heap_initialized = false;
static size_t lua_heap_used = 0;
static struct BlockHeader *free_head = NULL;

static inline size_t block_size(const struct BlockHeader *h) { return h->size & ~FREE_BIT; }
static inline bool block_free(const struct BlockHeader *h) { return (h->size & FREE_BIT) != 0; }
static inline struct FreeLinks *links(struct BlockHeader *h) { return (struct FreeLinks *)((uint8_t *)h + BLOCK_HDR_SIZE); }

static inline struct BlockHeader *next_block(struct BlockHeader *h) {
    uint8_t *next = (uint8_t *)h + BLOCK_HDR_SIZE + block_size(h);
    return next < HEAP_END ? (struct BlockHeader *)next : NULL;
}

static inline struct BlockHeader *prev_block(struct BlockHeader *h) {
    if ((uint8_t *)h == HEAP_START) return NULL;
    return (struct BlockHeader *)((uint8_t *)h - h->prev_size - BLOCK_HDR_SIZE);
}

// tell the block after `h` how big `h` is now
static inline void update_next_prev_size(struct BlockHeader *h) {
    struct BlockHeader *next = next_block(h);
    if (next) next->prev_size = block_size(h);
}

static void list_remove(struct BlockHeader *h) {
    struct FreeLinks *l = links(h);
    if (l->prev) links(l->prev)->next = l->next; else free_head = l->next;
    if (l->next) links(l->next)->prev = l->prev;
}

// put `h` where `old` is in the free list (same address order position)
static void list_replace(struct BlockHeader *old, struct BlockHeader *h) {
    struct FreeLinks *o = links(old);
    struct FreeLinks *n = links(h);
    struct BlockHeader *next = o->next, *prev = o->prev;
    n->next = next;
    n->prev = prev;
    if (prev) links(prev)->next = h; else free_head = h;
    if (next) links(next)->prev = h;
}

static void list_insert_sorted(struct BlockHeader *h) {
    struct BlockHeader *prev = NULL, *cur = free_head;
    uint32_t visited = 0;
    while (cur && cur < h) {
        prev = cur;
        cur = links(cur)->next;
        visited++;
    }
    register_cycles(20 + visited * 6, STAT_LUA_POOL);
    links(h)->prev = prev;
    links(h)->next = cur;
    if (prev) links(prev)->next = h; else free_head = h;
    if (cur) links(cur)->prev = h;
}

static void lua_heap_init(void) {
    struct BlockHeader *first = (struct BlockHeader *)HEAP_START;
    first->size = (TB_MEM_LUA_STATE_SIZE - BLOCK_HDR_SIZE) | FREE_BIT;
    first->prev_size = 0;
    links(first)->next = NULL;
    links(first)->prev = NULL;
    free_head = first;
    lua_heap_initialized = true;
    lua_heap_used = 0;
}

static void *pool_alloc(size_t size) {
    // align to pointer size; a free block must be able to hold its list links
    size = (size + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
    if (size < MIN_BLOCK_SIZE) size = MIN_BLOCK_SIZE;

    uint32_t visited = 0;
    for (struct BlockHeader *h = free_head; h; h = links(h)->next) {
        size_t avail = block_size(h);
        visited++;
        if (avail < size) continue;

        // first-fit walk (~6 per free block looked at), then split or unlink
        register_cycles(40 + visited * 6, STAT_LUA_POOL);

        if (avail >= size + BLOCK_HDR_SIZE + MIN_BLOCK_SIZE) {
            // split: the remainder stays free and takes h's place in the list
            struct BlockHeader *rest = (struct BlockHeader *)((uint8_t *)h + BLOCK_HDR_SIZE + size);
            rest->size = (avail - size - BLOCK_HDR_SIZE) | FREE_BIT;
            rest->prev_size = size;
            list_replace(h, rest);
            update_next_prev_size(rest);
            h->size = size;
        } else {
            list_remove(h);
            h->size = avail;
        }
        lua_heap_used += block_size(h);
        return (uint8_t *)h + BLOCK_HDR_SIZE;
    }
    register_cycles(20 + visited * 6, STAT_LUA_POOL);
    return NULL; // out of memory
}

static void pool_free(void *ptr) {
    if (!ptr) return;

    struct BlockHeader *h = (struct BlockHeader *)((uint8_t *)ptr - BLOCK_HDR_SIZE);
    lua_heap_used -= block_size(h);

    // neighbour lookup and merging; a free without a free neighbour also walks
    // the free list (list_insert_sorted counts that)
    register_cycles(40, STAT_LUA_POOL);

    struct BlockHeader *prev = prev_block(h);
    struct BlockHeader *next = next_block(h);

    if (prev && block_free(prev)) {
        // merge into the free block before us (already in the list)
        prev->size = (block_size(prev) + BLOCK_HDR_SIZE + block_size(h)) | FREE_BIT;
        if (next && block_free(next)) {
            list_remove(next);
            prev->size = (block_size(prev) + BLOCK_HDR_SIZE + block_size(next)) | FREE_BIT;
        }
        update_next_prev_size(prev);
    } else if (next && block_free(next)) {
        // absorb the free block after us and take its place in the list
        list_replace(next, h);
        h->size = (block_size(h) + BLOCK_HDR_SIZE + block_size(next)) | FREE_BIT;
        update_next_prev_size(h);
    } else {
        h->size |= FREE_BIT;
        list_insert_sorted(h);
    }
}

#define GC_CYCLES_PER_BYTE 7

static void *l_alloc_pool(void *ud, void *ptr, size_t osize, size_t nsize) {
    (void)ud;

    register_cycles(10, STAT_LUA_POOL);    // the call from L, STAT_LUA_POOLua
    if (nsize > (ptr ? osize : 0)) {
        register_cycles((nsize - (ptr ? osize : 0)) * GC_CYCLES_PER_BYTE, STAT_LUA_POOL);
    }

    if (!lua_heap_initialized) {
        lua_heap_init();
    }

    if (nsize == 0) {
        pool_free(ptr);
        return NULL;
    }

    if (ptr == NULL) {
        return pool_alloc(nsize);
    }

    // realloc: allocate new block, copy, free old
    void *new_ptr = pool_alloc(nsize);
    if (new_ptr) {
        register_cycles(20 + (osize < nsize ? osize : nsize) / 2, STAT_LUA_POOL);   // memcpy, word-siz, STAT_LUA_POOLed
        memcpy(new_ptr, ptr, osize < nsize ? osize : nsize);
        pool_free(ptr);
    }
    return new_ptr;
}

lua_State* lua_pool_newstate(void) {
    lua_State *L = lua_newstate(l_alloc_pool, NULL);
    if (L) {
        lua_setup(L);
        // Tune GC for small 256KB memory pool:
        // - pause=120: (default 100) start new cycle when memory is 120% of last cycle
        // - stepmul=200: (default 100) do 2x more work per step
        lua_gc(L, LUA_GCINC, 120, 200, 0);
    }
    return L;
}

size_t lua_pool_get_used(void) {
    return lua_heap_used;
}

void lua_pool_reset(void) {
    lua_heap_initialized = false;
    lua_heap_used = 0;
}
