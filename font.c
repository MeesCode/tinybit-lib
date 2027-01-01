#include <stdint.h>

#include "graphics.h"
#include "memory.h"
#include "font.h"
#include "assets/basic_font.h"
#include "tinybit.h"
#include "stat.h"

static const int font_width = 4;
static const int font_height = 6;

static const char characters[16 * 8] = {
	'?', '"', '%', '\'', '(', ')', '*', '+', ',', '-', '.', '/', '!',  ' ', ' ', ' ',
	'0', '1', '2', '3', '4',  '5', '6', '7', '8', '9', ':', ';', '<', '=',  '>', '?',
	'@', 'a', 'b', 'c',  'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l',  'm', 'n', 'o',
	'p', 'q', 'r', 's',  't', 'u', 'v', 'w', 'x', 'y', 'z', '[', '\\', ']', '^', '_',
	'`', 'A', 'B', 'C',  'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L',  'M', 'N', 'O',
	'P', 'Q', 'R', 'S',  'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '{', '|',  '}', ' ', ' ',
	' ', ' ', ' ', ' ',  ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ', ' ', ' ',
	' ', ' ', ' ', ' ',  ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ', ' ', ' '
};

// Reset all font state to defaults (called from tinybit_init)
void font_init() {
	tinybit_memory->state.set_cursor_x = 0;
	tinybit_memory->state.cursor_x = 0;
	tinybit_memory->state.cursor_y = 0;
	tinybit_memory->state.text_color = 0xFFFF;
}

// Set the text color for font rendering
void font_text_color(uint16_t color) {
	register_cycles(6, STAT_GRAPHICS);
	tinybit_memory->state.text_color = color;
}

// Set the cursor position for text rendering
void font_cursor(int x, int y) {
	register_cycles(8, STAT_GRAPHICS);
	tinybit_memory->state.set_cursor_x = x;
	tinybit_memory->state.cursor_x = x;
	tinybit_memory->state.cursor_y = y;
}

// Print text string at current cursor position using bitmap font
void font_print(const char* str) {
	const char* ptr = str;
	int location = 0;

	while (*ptr) {

		// process newline character
		if (*ptr == '\n') {
			register_cycles(10, STAT_GRAPHICS);
			tinybit_memory->state.cursor_y += font_height;
			tinybit_memory->state.cursor_x = tinybit_memory->state.set_cursor_x;
			ptr++;
			continue;
		}

		// get character location
		location = 0;
		for (int i = 0; i < 16 * 8; i++) {
			if (*ptr == characters[i]) {
				location = i;
				break; // Stop at the first match
			}
		}

		register_cycles(60 + (location + 1) * 8 + font_width * font_height * 55, STAT_GRAPHICS);

		// draw the character using direct pixel blending
		int char_row = location / 16;
		int char_col = location % 16;

		for (int y = 0; y < font_height; y++) {
			for (int x = 0; x < font_width; x++) {
				int px = tinybit_memory->state.cursor_x + x - tinybit_memory->state.camera_x;
				int py = tinybit_memory->state.cursor_y + y - tinybit_memory->state.camera_y;
				
				if (px >= 0 && px < TB_SCREEN_WIDTH && py >= 0 && py < TB_SCREEN_HEIGHT) {
					int byte_index = (char_row * (font_height+2)+y) * 16 + char_col;
					
					// Bounds check for font array access
					if (byte_index >= 0 && byte_index < sizeof(basic_font)) {
						int bit_position = 7 - x;
						uint8_t font_byte = basic_font[byte_index];
						uint16_t* pixel = &tinybit_memory->display[py * TB_SCREEN_WIDTH + px];

						if ((font_byte >> bit_position) & 1) {
							blend(pixel, tinybit_memory->state.text_color);
						}
						else {
							blend(pixel, tinybit_memory->state.fill_color);
						}
					}
				}
			}
		}

		tinybit_memory->state.cursor_x += font_width;
		ptr++;
	}

}