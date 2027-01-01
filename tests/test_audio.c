// Engine audio tests: ABC text in, samples out. Built natively by "make test-audio".
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "tinybit.h"
#include "memory.h"

// stat.c reads Lua's counters; this test runs no Lua
uint32_t lua_icount = 0;
uint32_t lua_ccount = 0;
uint32_t lua_cargs = 0;

static struct TinyBitMemory memory;
struct TinyBitMemory *tinybit_memory = &memory;

#define RATE TB_AUDIO_SAMPLE_RATE
#define MAX_SAMPLES (RATE * 12)

static int16_t out[MAX_SAMPLES];
static int failed = 0;

// Play a tune to its end (or for max_samples) and return the samples rendered.
static int play(int channel, const char *abc, bool repeat, int max_samples) {
    int n = 0;
    audio_stop_all();
    if (audio_load_abc(channel, abc, SINE, repeat) != 0) return -1;
    while (is_channel_active(channel) && n + TB_AUDIO_FRAME_SAMPLES <= max_samples) {
        process_audio();
        memcpy(out + n, memory.audio_buffer, sizeof(memory.audio_buffer));
        n += TB_AUDIO_FRAME_SAMPLES;
    }
    return n;
}

static int peak(int from, int to) {
    int p = 0;
    for (int i = from; i < to; i++) if (abs(out[i]) > p) p = abs(out[i]);
    return p;
}

// Strength of one frequency in out[from, to), by correlation (0..1 of full gain).
static double tone(double freq, int from, int to) {
    double re = 0, im = 0;
    for (int i = from; i < to; i++) {
        double a = 6.283185307179586 * freq * i / RATE;
        re += out[i] * __builtin_cos(a);
        im += out[i] * __builtin_sin(a);
    }
    return 2 * __builtin_sqrt(re * re + im * im) / (to - from) / 4000;
}

static void check(int ok, const char *what) {
    printf("  %-58s [%s]\n", what, ok ? "PASS" : "FAIL");
    if (!ok) failed++;
}

static int is_near(int samples, double seconds) {  // within one frame and 1 ms per note
    return abs(samples - (int)(seconds * RATE)) <= TB_AUDIO_FRAME_SAMPLES * 2;
}

#define Q120 "Q:1/4=120\nL:1/4\nK:C\n"  // a quarter note is half a second
#define SEC(s) ((int)((s) * RATE))

int main(void) {
    printf("Engine audio tests\n");
    tb_audio_init();

    int n = play(CHANNEL_MUSIC, Q120 "A2", false, MAX_SAMPLES);
    check(is_near(n, 1.0), "note length");
    check(tone(440, SEC(.1), SEC(.9)) > .8 && tone(466.2, SEC(.1), SEC(.9)) < .1, "note pitch");

    n = play(CHANNEL_MUSIC, Q120 "A8", false, MAX_SAMPLES);
    check(is_near(n, 4.0) && tone(440, SEC(3.2), SEC(3.8)) > .8, "note longer than 255 ticks");

    n = play(CHANNEL_MUSIC, Q120 "c''2", false, MAX_SAMPLES);
    check(tone(2093, SEC(.1), SEC(.9)) > .8, "pitch above B6");

    n = play(CHANNEL_MUSIC, Q120 "A x A", false, MAX_SAMPLES);
    check(is_near(n, 1.5) && peak(SEC(.55), SEC(.95)) == 0 && peak(SEC(1.1), SEC(1.4)) > 1000, "rest is silent");

    n = play(CHANNEL_MUSIC, Q120 "[Ace]2", false, MAX_SAMPLES);
    check(tone(440, SEC(.1), SEC(.9)) > .8 && tone(523.3, SEC(.1), SEC(.9)) > .8 &&
          tone(659.3, SEC(.1), SEC(.9)) > .8, "chord sounds all notes");

    n = play(CHANNEL_MUSIC, Q120 "|:^c A:|", false, MAX_SAMPLES);
    check(is_near(n, 2.0) && tone(554.4, SEC(1.1), SEC(1.4)) > .8, "repeat keeps the sharp");

    n = play(CHANNEL_MUSIC, Q120 "A[Q:1/4=60]A", false, MAX_SAMPLES);
    check(is_near(n, 1.5), "tempo change inside a tune");

    n = play(CHANNEL_MUSIC, "Q:1/4=120\nL:1/4\nV:1\nV:2 octave=-1\nK:C\nV:1\nA2\nV:2\ne2\n", false, MAX_SAMPLES);
    check(tone(440, SEC(.1), SEC(.9)) > .4 && tone(329.6, SEC(.1), SEC(.9)) > .4, "two voices sound together");

    n = play(CHANNEL_MUSIC, Q120 "A2|A2&e2|", false, MAX_SAMPLES);
    check(tone(659.3, SEC(.1), SEC(.9)) < .1 && tone(659.3, SEC(1.1), SEC(1.9)) > .4, "overlay enters in its own bar");

    n = play(CHANNEL_MUSIC, Q120 "V:1\nA\nV:2\ne4\n", false, MAX_SAMPLES);
    check(is_near(n, 2.0) && tone(659.3, SEC(1.1), SEC(1.8)) > .4, "a short voice does not cut off a longer one");
    n = play(CHANNEL_MUSIC, Q120 "V:1\ne4\nV:2\nA\n", false, MAX_SAMPLES);
    check(is_near(n, 2.0), "same, with the short voice last");

    n = play(CHANNEL_MUSIC, Q120 "A", true, SEC(3));
    check(n > SEC(2.9) && peak(SEC(2.6), SEC(2.9)) > 1000, "looping music keeps playing");

    n = play(CHANNEL_SFX, Q120 "A\nW:abcdefg abcdefg\n!trill!A % ABCDEFG\n", false, MAX_SAMPLES);
    check(is_near(n, 1.0), "text adds no sound");

    printf("%s\n", failed ? "FAILED" : "all passed");
    return failed != 0;
}
