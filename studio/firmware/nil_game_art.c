// Original 120 x 160 pixel artwork. Rendered by the same code on the C3 and in the preview.
#include "nil_game.h"

#define RGB(c) ((((c) >> 8) & 0xf800) | (((c) >> 5) & 0x7e0) | (((c) >> 3) & 31))
enum { W = NIL_GAME_W, H = NIL_GAME_H, FLOOR = NIL_GAME_FLOOR,
       NIGHT = RGB(0x0a1029), ICE = RGB(0xdffff4), GOLD = RGB(0xffdb87),
       MINT = RGB(0x6bfad0), RED = RGB(0xff5264), TEAL = RGB(0x249793) };
typedef uint16_t *canvas_t;

static void box(canvas_t p, int x, int y, int w, int h, uint16_t color) {
    int x2 = x + w > W ? W : x + w;
    int y2 = y + h > H ? H : y + h;
    for (int j = y < 0 ? 0 : y; j < y2; j++)
        for (int i = x < 0 ? 0 : x; i < x2; i++) p[j*W+i] = color;
}

static void star(canvas_t p, int x, int y, int size, uint16_t color) {
    box(p,x-size,y,2*size+1,1,color);
    box(p,x,y-size,1,2*size+1,color);
}

static void planet(canvas_t p) {
    const uint16_t bands[] = { RGB(0xffefac), RGB(0xffcb82), RGB(0xff9875),
        RGB(0xff796e), RGB(0xf05a75), RGB(0xc73e78), RGB(0x8c3371) };
    for (int y = -20; y <= 20; y++) {
        for (int x = -20; x <= 20; x++) {
            int r = x*x + y*y;
            if (r > 400) continue;
            int stripe = (y * 4 + x + 84) / 28;
            if (r > 320 && y > -x/2) stripe++;
            if (stripe > 6) stripe = 6;
            p[(y+47)*W + 87+x] = bands[stripe];
        }
    }
    for (int x = -32; x <= 32; x++) {
        int edge = 8 - (x*x*8)/1024;
        int y = 47 - x*3/8;
        if (x < -20 || x > 16) box(p,87+x,y-edge,1,1,RGB(0xff998a));
        box(p,87+x,y+edge,1,3,RGB(0xfea581));
        box(p,87+x,y+edge,1,1,RGB(0xfff3ce));
        if (x > -28 && x < 29) box(p,87+x,y+edge+4,1,1,RGB(0xcf7195));
    }
}

static void landscape(canvas_t p, int scroll, unsigned time) {
    const uint16_t sky[] = { RGB(0x0c1331), RGB(0x11193d), RGB(0x171f4c), RGB(0x22265e),
        RGB(0x322e70), RGB(0x4b397e), RGB(0x754581), RGB(0xba618b), RGB(0xfc9481) };
    for (int i = 0; i < 9; i++) box(p,0,i*11,W,11,sky[i]);
    for (int i = 0; i < 42; i++) {
        int x = (i*71 + 17) % W, y = 23 + (i*i*11 + i*7) % 61;
        star(p,x,y, (time/350+i*3)%31 == 0, i%4 ? RGB(0x827db5) : ICE);
    }
    int comet = (time/64)%210;
    for (int i=0; i<12; i++) box(p,110-comet+i,28+(comet-i)/2,1,1,i < 3 ? ICE : RGB(0x706faf));
    planet(p);
    star(p,60,25,2,GOLD);
    star(p,103,70,1,ICE);
    // Three ridgelines, each moving at a different fraction of the track speed.
    static const uint8_t ridge[3][16] = {
        {86,80,87,92,81,74,85,89,92,85,78,87,84,76,81,89},
        {95,92,87,95,99,94,89,83,93,97,98,90,96,100,95,91},
        {102,99,105,108,106,102,104,100,96,101,105,107,105,100,104,106}
    };
    const uint16_t rock[] = {RGB(0x61518a), RGB(0x343e78), RGB(0x182957)};
    const uint16_t light[] = {RGB(0xb775a2), RGB(0x565291), RGB(0x2b4276)};
    for (int layer = 0; layer < 3; layer++) {
        for (int x=0; x<W; x++) {
            int u = x + (scroll >> (4-layer)), n = (u/10)%16;
            int a = ridge[layer][n], b = ridge[layer][(n+1)%16];
            int y = a + (b-a)*(u%10)/10;
            box(p,x,y,1,FLOOR-y,rock[layer]);
            if (a < b) box(p,x,y,1,1+(u%10)/2,light[layer]);
        }
    }
    for (int i=0; i<17; i++) {
        int x = (i*9 + 153 - (scroll/3)%153)%153 - 8;
        int h = 9 + (7*i)%14;
        for (int j=0; j<h; j++) {
            int r = (j%6)/2+j/7;
            box(p,x-r,FLOOR-h+j,2*r+1,1,RGB(0x101c41));
        }
    }
    box(p,0,FLOOR,W,H-FLOOR,NIGHT);
    box(p,0,FLOOR,W,1,RGB(0x93f5e0));
    box(p,0,FLOOR+1,W,2,RGB(0x338ca3));
    for (int x=0; x<W; x++) {
        int u = scroll+x, v = u%17;
        box(p,x,FLOOR+3,1,3+(u/4*13)%5,RGB(0x243b67));
        if (v<9) box(p,x,FLOOR+1,1,1,TEAL);
        if (v<5) box(p,x,FLOOR+5+(u/17*7)%4,1,1,RGB(0x2d537b));
        if (v<3) box(p,x,FLOOR+14+(u/17*7)%14,1,1,RGB(0x172344));
    }
}

// Each '.' is transparent; the scarf, feet and eye have separate animation frames.
static void sprite(canvas_t p, int x, int y, const char *row) {
    const uint16_t palette[] = { NIGHT, MINT, TEAL, ICE, GOLD, RED, RGB(0xff9359), RGB(0x16717c) };
    for (int i=0; row[i]; i++) if (row[i] != '.') box(p,x+i,y,1,1,palette[row[i]-'0']);
}

static void dragon(canvas_t p, const nil_game_t *g) {
    static const char *const body[] = {
        "...........04...00.......",
        "..........046000440......",
        "..........06033333300....",
        ".........0011111111110...",
        ".........02111113331110..",
        "........060111130031110..",
        ".......046021113003111100",
        "........06021111331111010",
        ".........0021111111111110",
        ".......00.02211333333330.",
        "......05555555555550000..",
        ".....065502222111340.....",
        "00..460021111111134100...",
        "010.600211111111134410...",
        "021001211111211113400....",
        ".0211211111122213440.....",
        "..02221111111134440......",
        "....07722222224400.......",
        ".......000000000........."
    };
    int x = 10, y = FLOOR - 22 - g->lift;
    int phase = (g->clock_ms/96)%2;
    int bob = !g->jump_ms && (g->running ? phase : (int)(g->clock_ms/550)%2);
    int height = g->duck_ms ? 10 : 19;
    int top = y + 19-height + bob;
    if (g->dust_ms) {
        for (int i=0; i<4; i++) box(p,14-(160-g->dust_ms)/16-i*3,FLOOR-2-i*2,2,1,i%2 ? ICE : TEAL);
    }
    for (int j=0; j<height; j++) sprite(p,x,top+j,body[j*19/height]);
    box(p,x+3,top+height/2+1,6,2,RED);
    box(p,x,top+height/2+phase,4,2,RGB(0xff9359));
    if (!g->duck_ms) {
        if (g->game_over) {
            box(p,x+15,top+4,4,4,MINT);
            sprite(p,x+15,top+4,"0.0"); sprite(p,x+15,top+5,".0."); sprite(p,x+15,top+6,"0.0");
        } else if (g->clock_ms%3100 > 2980) {
            box(p,x+15,top+4,4,4,MINT); box(p,x+15,top+6,4,1,NIGHT);
        } else box(p,x+16,top+5,1,1,ICE);
    }
    for (int i=0; i<2; i++) {
        int raised = g->jump_ms || (g->running && phase==i);
        int foot = x+8+i*6 + (raised ? -2 : 0);
        box(p,foot,y+18,3,raised ? 2 : 4,i ? MINT : TEAL);
        box(p,foot,y+(raised ? 19 : 21),5,1,i ? ICE : MINT);
    }
}

static void crystal(canvas_t p, int x, int h) {
    for (int j=0; j<h; j++) {
        int r = j<4 ? j : 3;
        int y = FLOOR-h+j;
        box(p,x-r,y,r+1,1,j<4 ? ICE : GOLD);
        box(p,x+1,y,r,1,j<4 ? GOLD : RED);
        if (j>5) box(p,x-1,y,2,1,RGB(0xff8750));
    }
}

static void obstacle(canvas_t p, const nil_game_t *g) {
    int x = g->obstacle_x;
    if (g->obstacle == GLIDER) {
        int y = FLOOR-19;
        int flap = (g->clock_ms/130)%2 ? 1 : -1;
        for (int i=0; i<6; i++) box(p,x+5+i,y+2+flap*i,5,2,RED);
        sprite(p,x,y+1,"..444444...."); sprite(p,x,y+2,".440466666..");
        sprite(p,x,y+3,"344446665555"); sprite(p,x,y+4,"..66665555..");
        sprite(p,x,y+5,"....5555....");
    } else {
        crystal(p,x+3,8);
        crystal(p,x+8,g->obstacle==CRYSTAL ? 16 : 13);
        if (g->obstacle==DOUBLE_CRYSTAL) crystal(p,x+14,9);
    }
}

static void score(canvas_t p, int x, int y, unsigned value, uint16_t c) {
    static const unsigned digits[] = {0x7b6f,0x3497,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
    for (int i=3; i>=0; i--,value/=10) {
        unsigned bits = digits[value%10];
        for (int k=0; k<15; k++) if (bits & (1u << (14-k))) box(p,x+i*8+k%3*2,y+k/3*2,2,2,c);
    }
}

// Seven rows per glyph, set on a five-column grid.
static void word(canvas_t p, int x, int y, const char *letters, uint16_t c) {
    static const uint8_t glyphs[][7] = {
        ['A'-'A']={14,27,27,31,27,27,27}, ['D'-'A']={30,27,27,27,27,27,30},
        ['E'-'A']={31,24,24,30,24,24,31}, ['G'-'A']={15,24,24,27,27,27,15},
        ['H'-'A']={27,27,27,31,27,27,27}, ['I'-'A']={31,14,14,14,14,14,31},
        ['M'-'A']={17,27,31,31,21,17,17}, ['N'-'A']={19,27,27,31,27,27,25},
        ['O'-'A']={14,27,27,27,27,27,14}, ['R'-'A']={30,27,27,30,28,30,27},
        ['S'-'A']={15,24,24,14,3,3,30}, ['V'-'A']={27,27,27,27,27,14,4}
    };
    for (int shadow=1; shadow>=0; shadow--)
        for (int i=0; letters[i]; i++)
            for (int j=0; j<7; j++)
                for (int k=0; k<5; k++)
                    if (glyphs[letters[i]-'A'][j] & (16>>k))
                        box(p,x+12*i+k*2+(6-j)/3,y+j*2+shadow*2,2,2,shadow ? NIGHT : (j==0 ? ICE : c));
}

void nil_game_draw(const nil_game_t *g, uint16_t *pixels) {
    landscape(pixels,g->distance/1000,g->clock_ms);
    obstacle(pixels,g);
    dragon(pixels,g);
    score(pixels,81,10,g->score,ICE);
    // Trophy and session best.
    box(pixels,10,10,7,5,GOLD); box(pixels,8,11,11,2,GOLD);
    box(pixels,12,15,3,3,GOLD); box(pixels,10,18,7,2,GOLD);
    score(pixels,23,10,g->best,GOLD);
    if (!g->running) {
        word(pixels,8,32,g->game_over ? "GAME" : "DINO",ICE);
        word(pixels,6,49,g->game_over ? "OVER" : "DASH",g->game_over ? RGB(0xff9085) : MINT);
        if (g->game_over) {
            box(pixels,55,138,10,2,ICE); box(pixels,65,140,2,7,ICE);
            box(pixels,53,141,2,5,ICE); box(pixels,55,147,10,2,ICE);
            for (int i=0; i<5; i++) box(pixels,51+i,139+i,9-2*i,1,ICE);
        } else {
            for (int i=0; i<7; i++) box(pixels,57+i,137+i,1,13-2*i,MINT);
        }
    }
}
