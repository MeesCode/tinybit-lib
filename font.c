#include <stdint.h>

#include "graphics.h"
#include "memory.h"
#include "font.h"
#include "assets/basic_font.h"
#include "tinybit.h"

static const int fontWidth = 4;
static const int fontHeight = 6;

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
	tinybit_memory->state.setCursorX = 0;
	tinybit_memory->state.cursorX = 0;
	tinybit_memory->state.cursorY = 0;
	tinybit_memory->state.textColor = 0xFFFF;
}

// Set the text color for font rendering
void font_text_color(uint16_t color) {
	tinybit_memory->state.textColor = color;
}

// Set the cursor position for text rendering
void font_cursor(int x, int y) {
	tinybit_memory->state.setCursorX = x;
	tinybit_memory->state.cursorX = x;
	tinybit_memory->state.cursorY = y;
}

// Print text string at current cursor position using bitmap font
void font_print(const char* str) {
	const char* ptr = str;
	int location = 0;

	while (*ptr) {

		// process newline character
		if (*ptr == '\n') {
			tinybit_memory->state.cursorY += fontHeight;
			tinybit_memory->state.cursorX = tinybit_memory->state.setCursorX;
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

		// draw the character using direct pixel blending
		int charRow = location / 16;
		int charCol = location % 16;

		for (int y = 0; y < fontHeight; y++) {
			for (int x = 0; x < fontWidth; x++) {
				int px = tinybit_memory->state.cursorX + x - tinybit_memory->state.cameraX;
				int py = tinybit_memory->state.cursorY + y - tinybit_memory->state.cameraY;
				
				if (px >= 0 && px < TB_SCREEN_WIDTH && py >= 0 && py < TB_SCREEN_HEIGHT) {
					int byteIndex = (charRow * (fontHeight+2)+y) * 16 + charCol;
					
					// Bounds check for font array access
					if (byteIndex >= 0 && byteIndex < sizeof(basic_font)) {
						int bitPosition = 7 - x;
						uint8_t font_byte = basic_font[byteIndex];
						uint16_t* pixel = &tinybit_memory->display[py * TB_SCREEN_WIDTH + px];

						if ((font_byte >> bitPosition) & 1) {
							blend(pixel, tinybit_memory->state.textColor);
						}
						else {
							blend(pixel, tinybit_memory->state.fillColor);
						}
					}
				}
			}
		}

		tinybit_memory->state.cursorX += fontWidth;
		ptr++;
	}

}