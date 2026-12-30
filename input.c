
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "input.h"
#include "tinybit.h"
#include "memory.h"

// act as if all button were previously pressed so btnp calls don't active first frame
void set_initial_button_state(){
	for(int i = 0; i < TB_BUTTON_COUNT; i++){
        tinybit_memory->state.prev_button_input[i] = true;
    }
}

// Check if a button is currently being pressed
static bool button_down(enum TinyBitButton b){
	return tinybit_memory->state.button_input[b];
}

// Save the current button state for next frame comparison
void save_button_state(){
	memcpy(tinybit_memory->state.prev_button_input, tinybit_memory->state.button_input, sizeof(tinybit_memory->state.prev_button_input));
}

// Check if a button is currently being held down
bool input_btn(enum TinyBitButton b) {
	return button_down(b);
}

// Check if a button was just pressed this frame (not held from previous frame)
bool input_btnp(enum TinyBitButton b) {
	return button_down(b) && !tinybit_memory->state.prev_button_input[b];
}