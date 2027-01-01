
#include <time.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

#include "graphics.h"
#include "memory.h"
#include "tinybit.h"
#include "random.h"
#include "stat.h"

static const int sin_table[] = {
    0, 1143, 2287, 3429, 4571, 5711, 6850, 7986, 9120, 10252, 11380,
    12504, 13625, 14742, 15854, 16961, 18064, 19160, 20251, 21336, 22414,
    23486, 24550, 25606, 26655, 27696, 28729, 29752, 30767, 31772, 32768,
    33753, 34728, 35693, 36647, 37589, 38521, 39440, 40347, 41243, 42125,
    42995, 43852, 44695, 45525, 46340, 47142, 47929, 48702, 49460, 50203,
    50931, 51643, 52339, 53019, 53683, 54331, 54963, 55577, 56175, 56755,
    57319, 57864, 58393, 58903, 59395, 59870, 60326, 60763, 61183, 61583,
    61965, 62328, 62672, 62997, 63302, 63589, 63856, 64103, 64331, 64540,
    64729, 64898, 65047, 65176, 65286, 65376, 65446, 65496, 65526, 65536,
};

// Reset all graphics state to defaults (called from tinybit_init)
void graphics_init() {
    register_cycles(10, STAT_GRAPHICS);
    tinybit_memory->state.fill_color = 0;
    tinybit_memory->state.stroke_color = 0;
    tinybit_memory->state.stroke_width = 0;
    tinybit_memory->state.polygon_point_count = 0;
    tinybit_memory->state.camera_x = 0;
    tinybit_memory->state.camera_y = 0;
}

// Fast sine approximation using lookup table
static int fast_sin(int angle) {
    angle = angle % 360;
    if (angle < 0) angle += 360;

    if (angle <= 90) return sin_table[angle];
    else if (angle <= 180) return sin_table[180 - angle];
    else if (angle <= 270) return -sin_table[angle - 180];
    else return -sin_table[360 - angle];
}

// Fast cosine approximation using sine lookup table
static int fast_cos(int angle) {
    return fast_sin(angle + 90);
}

// Alpha blend foreground pixel onto destination pixel
// Pixel format: uint16_t where low byte = RRRRGGGG, high byte = BBBBAAAA
void blend(uint16_t* dst, uint16_t fg) {
    register_cycles(30, STAT_GRAPHICS);    // call, alpha check and the opaque/transparent write

    uint8_t fg_r = fg & 0xF0;
    uint8_t fg_g = (fg & 0x0F) << 4;
    uint8_t fg_b = (fg >> 8) & 0xF0;
    uint8_t fg_a = ((fg >> 8) & 0x0F) << 4;

    if (fg_a == 0xF0) {
        *dst = fg;
        return;
    }
    if (fg_a == 0x00) {
        return;
    }

    register_cycles(50, STAT_GRAPHICS);    // read, mix and pack a semi-transparent pixel

    uint16_t bg = *dst;
    uint8_t bg_r = bg & 0xF0;
    uint8_t bg_g = (bg & 0x0F) << 4;
    uint8_t bg_b = (bg >> 8) & 0xF0;
    uint8_t bg_a = ((bg >> 8) & 0x0F) << 4;

    uint8_t inverse_alpha = 0xF0 - fg_a;

    uint8_t out_r = (fg_r * fg_a + bg_r * inverse_alpha) >> 8;
    uint8_t out_g = (fg_g * fg_a + bg_g * inverse_alpha) >> 8;
    uint8_t out_b = (fg_b * fg_a + bg_b * inverse_alpha) >> 8;
    uint8_t out_a = fg_a + ((bg_a * inverse_alpha) >> 8);

    *dst = pack_color(out_r, out_g, out_b, out_a);
}

// Generate random integer within specified range
int random_range(int min, int max) {
    register_cycles(120, STAT_GRAPHICS);    // xorshift plus two divisions

    if(min > max){
        int temp = min;
        min = max;
        max = temp;
    }
    return min + tb_rand() / (TB_RAND_MAX / (max - min + 1) + 1);
}

// Draw a sprite from spritesheet to display with scaling and clipping
void draw_sprite(int source_x, int source_y, int source_w, int source_h, int target_x, int target_y, int target_w, int target_h, enum Target target) {
    uint16_t* src_buf;
    if (target == TARGET_SPRITESHEET) {
        src_buf = tinybit_memory->spritesheet;
    } else {
        src_buf = tinybit_memory->display;
    }

    target_x -= tinybit_memory->state.camera_x;
    target_y -= tinybit_memory->state.camera_y;

    int clip_start_x = target_x < 0 ? -target_x : 0;
    int clip_start_y = target_y < 0 ? -target_y : 0;
    int clip_end_x = (target_x + target_w > TB_SCREEN_WIDTH) ? TB_SCREEN_WIDTH - target_x : target_w;
    int clip_end_y = (target_y + target_h > TB_SCREEN_HEIGHT) ? TB_SCREEN_HEIGHT - target_y : target_h;

    if (clip_start_x >= clip_end_x || clip_start_y >= clip_end_y) return;

    int scale_x_fixed_point = (source_w << 16) / target_w;
    int scale_y_fixed_point = (source_h << 16) / target_h;

    // setup with two divisions, then per row and per pixel (scaling, bounds check, read)
    register_cycles(200 + (clip_end_y - clip_start_y) * (70 + (clip_end_x - clip_start_x) * 24), STAT_GRAPHICS);

    // When copying display -> display the source and target can overlap. Like
    // memmove, walk the target backwards along an axis where it lies after the
    // source, so every source pixel is read before it gets overwritten. Exact
    // for unscaled copies (e.g. scrolling / slide transitions) and needs no
    // scratch buffer.
    bool reverse_y = target == TARGET_DISPLAY && target_y > source_y;
    bool reverse_x = target == TARGET_DISPLAY && target_x > source_x;

    for (int iy = clip_start_y; iy < clip_end_y; ++iy) {
        int y = reverse_y ? clip_end_y - 1 - (iy - clip_start_y) : iy;
        int source_pixel_y = source_y + ((y * scale_y_fixed_point) >> 16);

        if (source_pixel_y < 0 || source_pixel_y >= TB_SCREEN_HEIGHT) {
            continue;
        }

        uint16_t* src_row = src_buf + source_pixel_y * TB_SCREEN_WIDTH;
        uint16_t* dst_row = tinybit_memory->display + (target_y + y) * TB_SCREEN_WIDTH + target_x;

        for (int ix = clip_start_x; ix < clip_end_x; ++ix) {
            int x = reverse_x ? clip_end_x - 1 - (ix - clip_start_x) : ix;
            int source_pixel_x = source_x + ((x * scale_x_fixed_point) >> 16);
            if (source_pixel_x >= 0 && source_pixel_x < TB_SCREEN_WIDTH) {
                blend(&dst_row[x], src_row[source_pixel_x]);
            }
        }
    }
}

// Draw a rotated sprite from spritesheet to display with scaling and clipping
void draw_sprite_rotated(int source_x, int source_y, int source_w, int source_h, int target_x, int target_y, int target_w, int target_h, int angle_degrees, enum Target target) {
    uint16_t* src_buf;
    if (target == TARGET_SPRITESHEET) {
        src_buf = tinybit_memory->spritesheet;
    } else {
        src_buf = tinybit_memory->display;
    }

    int cos_a = fast_cos(angle_degrees);
    int sin_a = fast_sin(angle_degrees);

    int center_x = target_w >> 1;
    int center_y = target_h >> 1;

    // Calculate expanded bounds for rotated sprite to prevent clipping
    int abs_cos_sin = (abs(cos_a) + abs(sin_a)) >> 16;
    if (abs_cos_sin == 0) abs_cos_sin = 1;

    int expanded_w = (target_w * abs_cos_sin) + target_w;
    int expanded_h = (target_h * abs_cos_sin) + target_h;

    int expand_x = (expanded_w - target_w) >> 1;
    int expand_y = (expanded_h - target_h) >> 1;

    target_x -= tinybit_memory->state.camera_x;
    target_y -= tinybit_memory->state.camera_y;

    int clip_start_x = (target_x - expand_x) < 0 ? -(target_x - expand_x) : 0;
    int clip_start_y = (target_y - expand_y) < 0 ? -(target_y - expand_y) : 0;
    int clip_end_x = (target_x - expand_x + expanded_w > TB_SCREEN_WIDTH) ? TB_SCREEN_WIDTH - (target_x - expand_x) : expanded_w;
    int clip_end_y = (target_y - expand_y + expanded_h > TB_SCREEN_HEIGHT) ? TB_SCREEN_HEIGHT - (target_y - expand_y) : expanded_h;

    if (clip_start_x >= clip_end_x || clip_start_y >= clip_end_y) return;

    register_cycles(240 + (clip_end_y - clip_start_y) * (20 + (clip_end_x - clip_start_x) * 34), STAT_GRAPHICS);

    int scale_x_fixed_point = (source_w << 16) / target_w;
    int scale_y_fixed_point = (source_h << 16) / target_h;

    uint16_t* display = tinybit_memory->display;

    for (int y = clip_start_y; y < clip_end_y; ++y) {
        for (int x = clip_start_x; x < clip_end_x; ++x) {
            int screen_x = target_x - expand_x + x;
            int screen_y = target_y - expand_y + y;

            if (screen_x < 0 || screen_x >= TB_SCREEN_WIDTH || screen_y < 0 || screen_y >= TB_SCREEN_HEIGHT) continue;

            int rel_x = x - expand_x - center_x;
            int rel_y = y - expand_y - center_y;

            int rot_x = ((rel_x * cos_a + rel_y * sin_a) >> 16) + center_x;
            int rot_y = ((-rel_x * sin_a + rel_y * cos_a) >> 16) + center_y;

            if (rot_x >= 0 && rot_x < target_w && rot_y >= 0 && rot_y < target_h) {
                int source_pixel_x = source_x + ((rot_x * scale_x_fixed_point) >> 16);
                int source_pixel_y = source_y + ((rot_y * scale_y_fixed_point) >> 16);

                if (source_pixel_x >= 0 && source_pixel_x < TB_SCREEN_WIDTH &&
                    source_pixel_y >= 0 && source_pixel_y < TB_SCREEN_HEIGHT) {

                    blend(&display[screen_y * TB_SCREEN_WIDTH + screen_x],
                          src_buf[source_pixel_y * TB_SCREEN_WIDTH + source_pixel_x]);
                }
            }
        }
    }
}

// Draw a rectangle with optional stroke and fill
void draw_rect(int x, int y, int w, int h) {

    x -= tinybit_memory->state.camera_x;
    y -= tinybit_memory->state.camera_y;
     
    if (w <= 0 || h <= 0) return;

    // visible region in screen space
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w > TB_SCREEN_WIDTH) ? TB_SCREEN_WIDTH : x + w;
    int y1 = (y + h > TB_SCREEN_HEIGHT) ? TB_SCREEN_HEIGHT : y + h;

    if (x0 >= x1 || y0 >= y1) return;

    uint16_t* display = tinybit_memory->display;
    int fill_visible = (tinybit_memory->state.fill_color & 0x0F00) != 0;

    // a transparent fill jumps over the inside, so only the border pixels cost anything
    int drawn = (x1 - x0) * (y1 - y0);
    if (!fill_visible) {
        int sw = tinybit_memory->state.stroke_width;
        int ix0 = x + sw > x0 ? x + sw : x0;
        int ix1 = x + w - sw < x1 ? x + w - sw : x1;
        int iy0 = y + sw > y0 ? y + sw : y0;
        int iy1 = y + h - sw < y1 ? y + h - sw : y1;
        if (ix0 < ix1 && iy0 < iy1) drawn -= (ix1 - ix0) * (iy1 - iy0);
    }
    register_cycles(200 + (y1 - y0) * 55 + drawn * 20, STAT_GRAPHICS);

    // stroke/fill is decided by position within the unclipped rect, so the
    // border stays on the real edges and is simply cut off at the screen edge
    for (int py = y0; py < y1; py++) {
        int ly = py - y;
        bool stroke_row = ly < tinybit_memory->state.stroke_width || ly >= h - tinybit_memory->state.stroke_width;

        for (int px = x0; px < x1; px++) {
            int lx = px - x;
            bool stroke = stroke_row || lx < tinybit_memory->state.stroke_width || lx >= w - tinybit_memory->state.stroke_width;
            if (!stroke && !fill_visible) {
                // transparent fill: jump over the inside to the right border
                px = x + w - tinybit_memory->state.stroke_width - 1;
                continue;
            }
            blend(&display[py * TB_SCREEN_WIDTH + px], stroke ? tinybit_memory->state.stroke_color : tinybit_memory->state.fill_color);
        }
    }
}

// Draw an oval with optional stroke and fill
void draw_oval(int x, int y, int w, int h) {
    x -= tinybit_memory->state.camera_x;
    y -= tinybit_memory->state.camera_y;

    int rx = w >> 1;
    int ry = h >> 1;
    int rx2 = rx * rx;
    int ry2 = ry * ry;

    int stroke_rx = rx - tinybit_memory->state.stroke_width;
    int stroke_ry = ry - tinybit_memory->state.stroke_width;
    int stroke_rx2 = stroke_rx * stroke_rx;
    int stroke_ry2 = stroke_ry * stroke_ry;

    // a transparent fill draws nothing; without a stroke ring that's the whole oval
    int fill_visible = (tinybit_memory->state.fill_color & 0x0F00) != 0;
    int has_ring = tinybit_memory->state.stroke_width > 0 && stroke_rx > 0 && stroke_ry > 0;
    if (!fill_visible && !has_ring) return;

    // the loop visits the whole bounding box: off-screen pixels only fail the
    // bounds check, on-screen ones also do the ellipse test
    if (w > 0 && h > 0) {
        int vw = (x + w > TB_SCREEN_WIDTH ? TB_SCREEN_WIDTH : x + w) - (x < 0 ? 0 : x);
        int vh = (y + h > TB_SCREEN_HEIGHT ? TB_SCREEN_HEIGHT : y + h) - (y < 0 ? 0 : y);
        int visible = vw > 0 && vh > 0 ? vw * vh : 0;
        register_cycles(100 + h * 20 + w * h * 12 + visible * 28, STAT_GRAPHICS);
    }

    uint16_t* display = tinybit_memory->display;

    for (int j = 0; j < h; j++) {
        int dy = j - ry;
        int dy2 = dy * dy;

        for (int i = 0; i < w; i++) {
            int px = x + i;
            int py = y + j;

            if (px < 0 || px >= TB_SCREEN_WIDTH || py < 0 || py >= TB_SCREEN_HEIGHT) continue;

            int dx = i - rx;
            int dx2 = dx * dx;

            int outer_test = dx2 * ry2 + dy2 * rx2;

            if (outer_test <= rx2 * ry2) {
                if (has_ring) {
                    int inner_test = dx2 * stroke_ry2 + dy2 * stroke_rx2;
                    if (inner_test > stroke_rx2 * stroke_ry2) {
                        blend(&display[py * TB_SCREEN_WIDTH + px], tinybit_memory->state.stroke_color);
                    }
                    else if (fill_visible) {
                        blend(&display[py * TB_SCREEN_WIDTH + px], tinybit_memory->state.fill_color);
                    }
                    else if (dx < 0) {
                        // transparent fill: the inside of a row is symmetric around
                        // the center, so jump to its mirrored right end
                        i = 2 * rx - i;
                    }
                }
                else {
                    blend(&display[py * TB_SCREEN_WIDTH + px], tinybit_memory->state.fill_color);
                }
            }
        }
    }
}

// Set stroke color and width for drawing operations
void set_stroke(int width, uint16_t color) {
    register_cycles(6, STAT_GRAPHICS);
    tinybit_memory->state.stroke_width = width >= 0 ? width : 0;
    tinybit_memory->state.stroke_color = color;
}

// Set stroke width only, keeping the current stroke color
void set_stroke_width(int width) {
    register_cycles(6, STAT_GRAPHICS);
    tinybit_memory->state.stroke_width = width >= 0 ? width : 0;
}

// Set fill color for drawing operations
void set_fill(uint16_t color) {
    register_cycles(6, STAT_GRAPHICS);
    tinybit_memory->state.fill_color = color;
}

// Set camera location
void set_camera(int x, int y) {
    register_cycles(6, STAT_GRAPHICS);
    tinybit_memory->state.camera_x = x;
    tinybit_memory->state.camera_y = y;
}

// Set a pixel at specified coordinates to a specific color
void pset(int x, int y, uint16_t color) {
    register_cycles(100, STAT_GRAPHICS);
    x -= tinybit_memory->state.camera_x;
    y -= tinybit_memory->state.camera_y;
    if (x < 0 || x >= TB_SCREEN_WIDTH || y < 0 || y >= TB_SCREEN_HEIGHT) {
        return;
    }
    uint16_t* display = tinybit_memory->display;
    display[y * TB_SCREEN_WIDTH + x] = color;
}

// Get the color of a pixel at specified coordinates
uint16_t pget(int x, int y) {
    register_cycles(100, STAT_GRAPHICS);
    x -= tinybit_memory->state.camera_x;
    y -= tinybit_memory->state.camera_y;
    if (x < 0 || x >= TB_SCREEN_WIDTH || y < 0 || y >= TB_SCREEN_HEIGHT) {
        return 0;
    }
    uint16_t* display = tinybit_memory->display;
    return display[y * TB_SCREEN_WIDTH + x];
}

// Set a spritesheet pixel at specified coordinates to a specific color
void sset(int x, int y, uint16_t color) {
    register_cycles(100, STAT_GRAPHICS);
    if (x < 0 || x >= TB_SCREEN_WIDTH || y < 0 || y >= TB_SCREEN_HEIGHT) {
        return;
    }
    uint16_t* display = tinybit_memory->spritesheet;
    display[y * TB_SCREEN_WIDTH + x] = color;
}

// Get the color of a pixel at specified coordinates from the spritesheet
uint16_t sget(int x, int y) {
    register_cycles(100, STAT_GRAPHICS);
    if (x < 0 || x >= TB_SCREEN_WIDTH || y < 0 || y >= TB_SCREEN_HEIGHT) {
        return 0;
    }
    uint16_t* display = tinybit_memory->spritesheet;
    return display[y * TB_SCREEN_WIDTH + x];
}

// Draw a line between two points using Bresenham's algorithm
void draw_line(int x1, int y1, int x2, int y2) {
    if (tinybit_memory->state.stroke_width <= 0) return;

    x1 -= tinybit_memory->state.camera_x;
    y1 -= tinybit_memory->state.camera_y;
    x2 -= tinybit_memory->state.camera_x;
    y2 -= tinybit_memory->state.camera_y;

    uint16_t* display = tinybit_memory->display;

    int dx = abs(x2 - x1);
    int dy = abs(y2 - y1);
    int sx = x1 < x2 ? 1 : -1;
    int sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;

    int side = tinybit_memory->state.stroke_width == 1 ? 1 : (tinybit_memory->state.stroke_width >> 1) * 2 + 1;
    register_cycles(75 + ((dx > dy ? dx : dy) + 1) * (35 + side * side * 25), STAT_GRAPHICS);

    int x = x1;
    int y = y1;

    while (1) {
        if (tinybit_memory->state.stroke_width == 1) {
            if (x >= 0 && x < TB_SCREEN_WIDTH && y >= 0 && y < TB_SCREEN_HEIGHT) {
                blend(&display[y * TB_SCREEN_WIDTH + x], tinybit_memory->state.stroke_color);
            }
        } else {
            int radius = tinybit_memory->state.stroke_width >> 1;
            for (int dy = -radius; dy <= radius; dy++) {
                for (int dx = -radius; dx <= radius; dx++) {
                    int px = x + dx;
                    int py = y + dy;
                    if (px >= 0 && px < TB_SCREEN_WIDTH && py >= 0 && py < TB_SCREEN_HEIGHT) {
                        blend(&display[py * TB_SCREEN_WIDTH + px], tinybit_memory->state.stroke_color);
                    }
                }
            }
        }

        if (x == x2 && y == y2) break;

        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x += sx;
        }
        if (e2 < dx) {
            err += dx;
            y += sy;
        }
    }
}

// Fill the display with a color (0 = transparent black, the plain cls())
void draw_cls(uint16_t color) {
    uint16_t* display = tinybit_memory->display;
    if (color == 0) {
        register_cycles(19500, STAT_GRAPHICS);
        memset(display, 0, sizeof(tinybit_memory->display));
        return;
    }
    register_cycles(41000, STAT_GRAPHICS);         // compiled to one 32-bit store per two pixels
    // memset only repeats a single byte, so fill whole 16-bit pixels
    for (int i = 0; i < TB_SCREEN_WIDTH * TB_SCREEN_HEIGHT; i++) {
        display[i] = color;
    }
}

// Add a point to the polygon vertex list
void poly_add(int x, int y) {
    register_cycles(12, STAT_GRAPHICS);
    if (tinybit_memory->state.polygon_point_count < MAX_POLYGON_POINTS) {
        tinybit_memory->state.polygon_points[tinybit_memory->state.polygon_point_count].x = x;
        tinybit_memory->state.polygon_points[tinybit_memory->state.polygon_point_count].y = y;
        tinybit_memory->state.polygon_point_count++;
    }
}

// Clear the polygon vertex list
void poly_clear() {
    register_cycles(6, STAT_GRAPHICS);
    tinybit_memory->state.polygon_point_count = 0;
}

// Draw a filled polygon using the current vertex list with optional stroke
void draw_polygon() {
    if (tinybit_memory->state.polygon_point_count < 3) return;

    uint16_t* display = tinybit_memory->display;

    // The points stay in game coordinates: the fill adds the camera offset
    // itself, and the outline goes through draw_line(), which adds it too
    int min_y = tinybit_memory->state.polygon_points[0].y - tinybit_memory->state.camera_y;
    int max_y = min_y;

    for (int i = 1; i < tinybit_memory->state.polygon_point_count; i++) {
        int py = tinybit_memory->state.polygon_points[i].y - tinybit_memory->state.camera_y;
        if (py < min_y) min_y = py;
        if (py > max_y) max_y = py;
    }

    register_cycles(60 + tinybit_memory->state.polygon_point_count * 16, STAT_GRAPHICS);

    if (min_y >= TB_SCREEN_HEIGHT || max_y < 0) return;

    min_y = min_y < 0 ? 0 : min_y;
    max_y = max_y >= TB_SCREEN_HEIGHT ? TB_SCREEN_HEIGHT - 1 : max_y;

    // A fully transparent fill draws nothing: skip the scanline pass and only stroke
    int fill_visible = (tinybit_memory->state.fill_color & 0x0F00) != 0;

    for (int y = min_y; fill_visible && y <= max_y; y++) {
        int intersections[MAX_POLYGON_POINTS];
        int intersection_count = 0;

        register_cycles(40 + tinybit_memory->state.polygon_point_count * 50, STAT_GRAPHICS);

        for (int i = 0; i < tinybit_memory->state.polygon_point_count; i++) {
            int j = (i + 1) % tinybit_memory->state.polygon_point_count;
            int y1 = tinybit_memory->state.polygon_points[i].y - tinybit_memory->state.camera_y;
            int y2 = tinybit_memory->state.polygon_points[j].y - tinybit_memory->state.camera_y;

            if ((y1 <= y && y2 > y) || (y2 <= y && y1 > y)) {
                int x1 = tinybit_memory->state.polygon_points[i].x - tinybit_memory->state.camera_x;
                int x2 = tinybit_memory->state.polygon_points[j].x - tinybit_memory->state.camera_x;
                int x = x1 + ((y - y1) * (x2 - x1)) / (y2 - y1);
                intersections[intersection_count++] = x;
            }
        }

        for (int i = 0; i < intersection_count - 1; i++) {
            for (int j = i + 1; j < intersection_count; j++) {
                if (intersections[i] > intersections[j]) {
                    int temp = intersections[i];
                    intersections[i] = intersections[j];
                    intersections[j] = temp;
                }
            }
        }

        for (int i = 0; i < intersection_count; i += 2) {
            if (i + 1 < intersection_count) {
                int x1 = intersections[i];
                int x2 = intersections[i + 1];

                x1 = x1 < 0 ? 0 : x1;
                x2 = x2 >= TB_SCREEN_WIDTH ? TB_SCREEN_WIDTH - 1 : x2;

                register_cycles(30 + (x2 >= x1 ? (x2 - x1 + 1) * 12 : 0), STAT_GRAPHICS);

                for (int x = x1; x <= x2; x++) {
                    blend(&display[y * TB_SCREEN_WIDTH + x], tinybit_memory->state.fill_color);
                }
            }
        }
    }

    if (tinybit_memory->state.stroke_width > 0) {
        for (int i = 0; i < tinybit_memory->state.polygon_point_count; i++) {
            int j = (i + 1) % tinybit_memory->state.polygon_point_count;
            draw_line(tinybit_memory->state.polygon_points[i].x, tinybit_memory->state.polygon_points[i].y,
                     tinybit_memory->state.polygon_points[j].x, tinybit_memory->state.polygon_points[j].y);
        }
    }
}
