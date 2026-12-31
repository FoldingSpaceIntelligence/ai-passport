#include "nil_game_sound.h"

// Original 8-bar loop, 128 bpm. Compute samples on demand instead of storing
// a long PCM track in the badge's flash. Each voice fades to zero before a rest.
static int wave(unsigned phase) {
    int n = phase & 255;
    int v = (n < 128 ? n : 255 - n) - 64;
    return v * (128 - (v < 0 ? -v : v)) / 32;
}

static int pluck(int hz, int t, int length, int level) {
    if (!hz || t >= length) return 0;
    int phase = hz*t*2/125;
    int env = (length-t)*level/length;
    if (t < 72) env = env*t/72;
    return (wave(phase) + wave(phase*2)/4) * env;
}

static int music(unsigned index) {
    static const uint16_t lead[8][8] = {
        {659, 0, 784, 880, 0, 659, 523, 587}, {659, 784, 0, 988, 0, 784, 587, 0},
        {523, 659, 0, 880, 784, 659, 0, 523}, {587, 0, 698, 659, 0, 523, 440, 0},
        {659, 0, 784, 880, 0, 1047, 988, 784}, {880, 659, 0, 523, 0, 587, 659, 0},
        {698, 880, 0, 1047, 880, 0, 784, 698}, {587, 0, 784, 988, 0, 587, 494, 392}
    };
    static const uint16_t bass[8][2] = {
        {131,196},{123,196},{110,165},{175,262},{165,247},{110,165},{147,220},{98,147}
    };
    int slot = index / (GAME_BEAT/2), t = index % (GAME_BEAT/2);
    int bar = slot/8, s = slot%8;
    int out = pluck(lead[bar][s], t, 3250, 24);
    if (s%2 == 0) out += pluck(bass[bar][s/4], t, 3600, 22);
    else out += pluck(bass[bar][1]*2, t, 1700, 9);
    // Light kick, offbeat hat and backbeat, deterministic so the loop joins cleanly.
    if (s%4 == 0 && t < 1500) out += wave((2600-t)*t/1000) * (1500-t)/90;
    int len = s%4 == 2 ? 920 : 280;
    if (t < len) {
        unsigned noise = (index * 2654435761u) ^ (index * index * 27077u);
        out += ((int)(noise>>24)-128) * (len-t)/100;
    }
    return out;
}

int16_t nil_game_sample(nil_game_cue_t cue, unsigned i) {
    if (cue == CUE_RUN) return music(i % GAME_LOOP);
    if (cue != CUE_JUMP && cue != CUE_LOSS) return 0;
    unsigned n = cue == CUE_JUMP ? GAME_HOP : GAME_END;
    if (i >= n) return 0;
    // Upward bubble for a jump, longer falling chirp on collision.
    unsigned phase = cue == CUE_JUMP ? (3000+i)*i/450 : (15600-i)*i/1250;
    int env = 80*(n-i)/n;
    if (i < 72) env = env*(int)i/72;
    return (wave(phase) + wave(phase*2)/5)*env;
}
