#ifndef TINYBIT_H
#define TINYBIT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "ABC-parser/abc_parser.h"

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

// Channel indices
#define CHANNEL_MUSIC 0
#define CHANNEL_SFX 1
#define NUM_CHANNELS 2

#define MY_ABC_MAX_CHORD_NOTES 3
#define MY_ABC_MAX_VOICES 3
#define MUSIC_MAX_NOTES 400
#define SFX_MAX_NOTES 10

typedef enum {
	SINE,
	SAW,
	SQUARE,
	NOISE,
	REST
} WAVEFORM;


// Bandpass filter state for pitched noise
struct bandpass_state {
    float low;   // Low-pass output
    float band;  // Band-pass output
    float freq;  // frequency the coefficient below was computed for
    float f;     // filter coefficient for that frequency
};

// Channel state for playback - each channel can have multiple voices from ABC
// Note storage is external (separate arrays for music vs SFX to save memory)
struct channel_state {
    struct sheet sheet;
    NotePool pools[MY_ABC_MAX_VOICES];

    // Per-voice playback state
    struct {
        struct note *current_note;
        uint32_t sample_processed;
        uint32_t total_samples;
        float phase[MY_ABC_MAX_CHORD_NOTES];  // Phase per chord note
        WAVEFORM waveform;
        bool active;
        struct bandpass_state bp[MY_ABC_MAX_CHORD_NOTES];  // Bandpass filter state per chord note
    } voices[MY_ABC_MAX_VOICES];

    bool repeat;
    bool channel_active;
};

struct Point {
    int x, y;
};

#define MAX_POLYGON_POINTS 32

// game state
struct TinyBitState {

    // graphics
    uint16_t fillColor;
    uint16_t strokeColor;
    int strokeWidth;
    int cameraX;
    int cameraY;
    struct Point polygonPoints[MAX_POLYGON_POINTS];
    int polygonPointCount;

    // text
    int setCursorX;
    int cursorX;
    int cursorY;
    uint16_t textColor;

    // audio
    struct channel_state channels[NUM_CHANNELS];

    // input
    uint8_t button_input[8];
    uint8_t prev_button_input[8];
};

// Memory sizes
#define TB_MEM_SPRITESHEET_SIZE     (TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT * 2) // 32Kb
#define TB_MEM_DISPLAY_SIZE         (TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT * 2) // 32Kb
#define TB_MEM_SCRIPT_SIZE          (32 * 1024 - TB_HEADER_SIZE) // 32622 bytes; matches cartridge script payload
#define TB_MEM_LUA_STATE_SIZE       (256 * 1024) // 256Kb
#define TB_MEM_AUDIO_DATA_SIZE      (12 * 1024) // 12Kb
#define TB_MEM_PNGLE_SIZE           (48 * 1024) // 48Kb
#define TB_MEM_AUDIO_BUFFER_SIZE    (TB_AUDIO_FRAME_SAMPLES * 2) // 734 bytes (367 16-bit samples)
#define TB_MEM_BUTTON_INPUT_SIZE    8 // 8 bytes (button inputs)
#define TB_MEM_USER_SIZE            (10 * 1024) // 10Kb

struct TinyBitMemory {
    uint8_t  header[TB_HEADER_SIZE];
    uint16_t spritesheet[TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT];
    uint16_t display[TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT];
    uint8_t  script[TB_MEM_SCRIPT_SIZE];
    uint8_t  lua_state[TB_MEM_LUA_STATE_SIZE];
    uint8_t  audio_data[TB_MEM_AUDIO_DATA_SIZE];
    uint8_t  pngle_data[TB_MEM_PNGLE_SIZE];
    int16_t  audio_buffer[TB_AUDIO_FRAME_SAMPLES];;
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

// Core TinyBit API functions
void tinybit_init(struct TinyBitMemory* memory);
bool tinybit_feed_cartridge(const uint8_t* cartridge_buffer, size_t bytes);
bool tinybit_start();
bool tinybit_restart();
void tinybit_loop();
void tinybit_stop();
void tinybit_sleep(int ms);
size_t tinybit_lua_memory_used();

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