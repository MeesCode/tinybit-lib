#ifndef TINYBIT_H
#define TINYBIT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// cartridge dimensions
#define TB_CARTRIDGE_WIDTH 256
#define TB_CARTRIDGE_HEIGHT 256

// Screen dimensions
#define TB_SCREEN_WIDTH 128
#define TB_SCREEN_HEIGHT 128

// Audio configuration
#define TB_AUDIO_SAMPLE_RATE 22000
#define TB_AUDIO_FRAME_SAMPLES 367 // samples per 60fps frame

// define cover location
#define TB_COVER_X 64
#define TB_COVER_Y 64

// Cartridge header (on-disk layout, little-endian, 146 bytes)
#define TB_HEADER_TITLE_SIZE    64
#define TB_HEADER_AUTHOR_SIZE   64
#define TB_HEADER_SIZE          146

struct TinyBitHeader {
    uint16_t format_version;
    uint16_t flags;
    uint32_t script_size;
    uint32_t checksum;      // CRC-32 (IEEE 802.3) of the lua script bytes
    char     title[TB_HEADER_TITLE_SIZE];
    char     author[TB_HEADER_AUTHOR_SIZE];
    uint16_t game_version;
    uint32_t package_date;
};

#define MAX_POLYGON_POINTS 32

struct Point {
    int32_t x, y;
};

// Running game state
struct TinyBitState {                                     // offset
    // graphics
    int32_t  stroke_width;                                //   0
    int32_t  camera_x;                                    //   4
    int32_t  camera_y;                                    //   8
    int32_t  polygon_point_count;                         //  12
    struct Point polygon_points[MAX_POLYGON_POINTS];      //  16
    // text
    int32_t  set_cursor_x;                                // 272
    int32_t  cursor_x;                                    // 276
    int32_t  cursor_y;                                    // 280
    // time (milliseconds from the platform clock)
    int32_t  frame_time;                                  // 284
    int32_t  sleep_ms;                                    // 288
    int32_t  sleep_ms_start;                              // 292
    // random
    uint32_t random_state;                                // 296
    // colors (RGBA4444)
    uint16_t fill_color;                                  // 300
    uint16_t stroke_color;                                // 302
    uint16_t text_color;                                  // 304
    // input, one byte per TinyBitButton (1 = pressed)
    uint8_t  button_input[8];                             // 306
    uint8_t  prev_button_input[8];                        // 314
    // vibration (milliseconds, 0 = off)
    int32_t  vibration_ms;                                // 324
    int32_t  vibration_ms_start;                          // 328 
};

// Memory sizes
#define TB_MEM_SPRITESHEET_SIZE     (TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT * 2) // 32Kb
#define TB_MEM_DISPLAY_SIZE         (TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT * 2) // 32Kb
#define TB_MEM_SCRIPT_SIZE          (32 * 1024 - TB_HEADER_SIZE) // 32622 bytes; matches cartridge script payload
#define TB_MEM_LUA_STATE_SIZE       (256 * 1024) // 256Kb
#define TB_MEM_AUDIO_DATA_SIZE      (12 * 1024) // 12Kb
#define TB_MEM_PNGLE_SIZE           (48 * 1024) // 48Kb
#define TB_MEM_AUDIO_BUFFER_SIZE    (TB_AUDIO_FRAME_SAMPLES * 2) // 734 bytes (367 16-bit samples)

struct TinyBitMemory {
    uint8_t  header[TB_HEADER_SIZE];
    uint16_t spritesheet[TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT];
    uint16_t display[TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT];
    uint8_t  script[TB_MEM_SCRIPT_SIZE];
    uint8_t  lua_state[TB_MEM_LUA_STATE_SIZE];
    uint8_t  audio_data[TB_MEM_AUDIO_DATA_SIZE];
    uint8_t  pngle_data[TB_MEM_PNGLE_SIZE];
    int16_t  audio_buffer[TB_AUDIO_FRAME_SAMPLES];
    struct TinyBitState state;
};

#define TB_MEM_SIZE (sizeof(struct TinyBitMemory))

enum TinyBitButton {
    TB_BUTTON_A,
    TB_BUTTON_B,
    TB_BUTTON_UP,
    TB_BUTTON_DOWN,
    TB_BUTTON_LEFT,
    TB_BUTTON_RIGHT,
    TB_BUTTON_START,
    TB_BUTTON_SELECT,
    TB_BUTTON_COUNT
};

// Estimated cycles per subsystem for one frame
struct TinyBitCycles {
    uint32_t graphics;
    uint32_t lua_vm;
    uint32_t lua_pool;
    uint32_t audio;
    uint32_t other;
    uint32_t total;
    uint32_t budget;    // cycles available per frame
};

// Core TinyBit API functions
void tinybit_init(struct TinyBitMemory* memory);
bool tinybit_feed_cartridge(const uint8_t* cartridge_buffer, size_t bytes);
bool tinybit_start();
void tinybit_srand(uint32_t seed);
bool tinybit_restart();
void tinybit_loop();
void tinybit_stop();
void tinybit_sleep(int ms);
void tinybit_vibrate(int ms);
bool tinybit_vibrating();
size_t tinybit_lua_memory_used();
struct TinyBitCycles tinybit_frame_cycles();

// Callback function setters
void tinybit_log_cb(void (*log_func_ptr)(const char*));
void tinybit_get_ticks_ms_cb(int (*get_ticks_ms_func_ptr)());
void tinybit_render_cb(void (*render_func_ptr)());
void tinybit_poll_input_cb(void (*poll_input_func_ptr)());
void tinybit_audio_queue_cb(void (*audio_queue_func_ptr)());
void tinybit_gamecount_cb(int (*gamecount_func_ptr)());
void tinybit_gameload_cb(void (*gameload_func_ptr)(int index));
void tinybit_error_cb(void (*error_func_ptr)(const char* message, const char* traceback));

#endif