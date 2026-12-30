#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>

struct Color{
    uint8_t r, g, b, a;
};

enum Target {
	TARGET_MEMORY,
    TARGET_DISPLAY,
    TARGET_SPRITESHEET
};

// Pack RGBA components (8-bit each, upper 4 bits used) into a RGBA4444 pixel
static inline uint16_t pack_color(int r, int g, int b, int a) {
    uint8_t rg = (r & 0xF0) | ((g >> 4) & 0x0F);
    uint8_t ba = (b & 0xF0) | ((a >> 4) & 0x0F);
    return (uint16_t)rg | ((uint16_t)ba << 8);
}

// Graphics function declarations
void graphics_init();
int random_range(int, int);
void draw_sprite(int source_x, int source_y, int source_w, int source_h, int target_x, int target_y, int target_w, int target_h, enum Target target);
void draw_sprite_rotated(int source_x, int source_y, int source_w, int source_h, int target_x, int target_y, int target_w, int target_h, int angle_degrees, enum Target target);
void draw_rect(int x, int y, int w, int h);
void draw_oval(int x, int y, int w, int h);
void set_stroke(int width, uint16_t color);
void set_stroke_width(int width);
void set_fill(uint16_t color);
void set_camera(int x, int y);
void pset(int x, int y, uint16_t color);
uint16_t pget(int x, int y);
void sset(int x, int y, uint16_t color);
uint16_t sget(int x, int y);
void draw_line(int x1, int y1, int x2, int y2);
void draw_cls(uint16_t color);
void poly_add(int x, int y);
void poly_clear();
void draw_polygon();
void blend(uint16_t* dst, uint16_t fg);

#endif
