/*
 * SCRITCHY SCRATCHY - Nintendo DS / DSi
 * Playable single-file version for BlocksDS / libnds.
 *
 * Controls:
 *   Touch a ticket button to buy it.
 *   Rub a covered square with the stylus until its symbol appears.
 *   Match 3 or more symbols to win.
 *   A = buy / next ticket, B = change ticket, X = buy,
 *   SELECT = help, Y = close help, START = reset game.
 *
 * Display setup deliberately keeps the proven dual-screen arrangement:
 *   Main engine framebuffer -> lower screen (VRAM A)
 *   Sub engine text console -> upper screen (VRAM C)
 */

#include <nds.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SCREEN_W 256
#define SCREEN_H 192
#define GRID_COUNT 9
#define START_CASH 20
#define TICKET_COUNT 3

#define C15(r,g,b) ((u16)(RGB15((r),(g),(b)) | BIT(15)))

static u16 __attribute__((aligned(4))) mainFB[SCREEN_W * SCREEN_H];
static u16 __attribute__((aligned(4))) topFB[SCREEN_W * SCREEN_H];
static u16 *activeFB = mainFB;
static u16 *topVRAMPtr = 0;

typedef struct {
    int symbol;
    int progress;
    bool revealed;
} ScratchCell;

typedef struct {
    const char *name;
    int cost;
    int basePrize;
    u16 color;
} TicketType;

static const TicketType tickets[TICKET_COUNT] = {
    {"STARTER", 5, 12, C15(7,24,31)},
    {"LUCKY", 10, 28, C15(25,18,3)},
    {"GOLD", 20, 65, C15(31,22,4)}
};

static ScratchCell cells[GRID_COUNT];

static int cash = START_CASH;
static int totalWon = 0;
static int totalSpent = 0;
static int ticketsPlayed = 0;
static int selectedTicket = 0;
static int revealedCount = 0;
static int lastPrize = 0;
static int lastResult = 0; /* 0 none, 1 win, 2 no win */
static int frameCounter = 0;
static int scratchCooldown = 0;
static bool ticketActive = false;
static bool ticketFinished = false;
static bool showHelp = false;
static uint32_t rngState = 0xA53C91E7;

static void copyFB(u16 *dst16, const u16 *src16) {
    u32 *dst = (u32 *)dst16;
    const u32 *src = (const u32 *)src16;
    int i;
    for (i = 0; i < (SCREEN_W * SCREEN_H) / 2; i++) dst[i] = src[i];
}

static uint32_t random32(void) {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}

static int randomRange(int maxExclusive) {
    if (maxExclusive <= 0) return 0;
    return (int)(random32() % (uint32_t)maxExclusive);
}

static void putPixel(int x, int y, u16 color) {
    if ((unsigned)x >= SCREEN_W || (unsigned)y >= SCREEN_H) return;
    activeFB[y * SCREEN_W + x] = color;
}

static void fillRect(int x, int y, int w, int h, u16 color) {
    int xx, yy;
    if (w <= 0 || h <= 0) return;
    for (yy = y; yy < y + h; yy++)
        for (xx = x; xx < x + w; xx++)
            putPixel(xx, yy, color);
}

static void rect(int x, int y, int w, int h, u16 color) {
    int i;
    for (i = 0; i < w; i++) {
        putPixel(x + i, y, color);
        putPixel(x + i, y + h - 1, color);
    }
    for (i = 0; i < h; i++) {
        putPixel(x, y + i, color);
        putPixel(x + w - 1, y + i, color);
    }
}

static void line(int x0, int y0, int x1, int y1, u16 color) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx);
    int sy = (dy < 0 ? -dy : dy);
    int i;
    if (sy > steps) steps = sy;
    if (steps == 0) { putPixel(x0, y0, color); return; }
    for (i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        putPixel(x, y, color);
    }
}

/* Compact 5x7 uppercase font. Each byte stores one 5-bit row. */
static const uint8_t font[37][7] = {
    {0,0,0,0,0,0,0},                 /* space */
    {14,17,17,31,17,17,17},           /* A */
    {30,17,17,30,17,17,30},           /* B */
    {14,17,16,16,16,17,14},           /* C */
    {30,17,17,17,17,17,30},           /* D */
    {31,16,16,30,16,16,31},           /* E */
    {31,16,16,30,16,16,16},           /* F */
    {14,17,16,23,17,17,15},           /* G */
    {17,17,17,31,17,17,17},           /* H */
    {31,4,4,4,4,4,31},                /* I */
    {7,2,2,2,18,18,12},               /* J */
    {17,18,20,24,20,18,17},           /* K */
    {16,16,16,16,16,16,31},           /* L */
    {17,27,21,21,17,17,17},           /* M */
    {17,25,21,19,17,17,17},           /* N */
    {14,17,17,17,17,17,14},           /* O */
    {30,17,17,30,16,16,16},           /* P */
    {14,17,17,17,21,18,13},           /* Q */
    {30,17,17,30,20,18,17},           /* R */
    {15,16,16,14,1,1,30},             /* S */
    {31,4,4,4,4,4,4},                 /* T */
    {17,17,17,17,17,17,14},           /* U */
    {17,17,17,17,17,10,4},            /* V */
    {17,17,17,21,21,21,10},            /* W */
    {17,17,10,4,10,17,17},             /* X */
    {17,17,10,4,4,4,4},                /* Y */
    {31,1,2,4,8,16,31},                /* Z */
    {14,17,19,21,25,17,14},            /* 0 */
    {4,12,4,4,4,4,14},                 /* 1 */
    {14,17,1,2,4,8,31},                /* 2 */
    {30,1,1,14,1,1,30},                /* 3 */
    {2,6,10,18,31,2,2},                /* 4 */
    {31,16,16,30,1,1,30},              /* 5 */
    {14,16,16,30,17,17,14},            /* 6 */
    {31,1,2,4,8,8,8},                  /* 7 */
    {14,17,17,14,17,17,14},            /* 8 */
    {14,17,17,15,1,1,14}               /* 9 */
};

static int glyphIndex(char c) {
    if (c == ' ') return 0;
    if (c >= 'A' && c <= 'Z') return 1 + (c - 'A');
    if (c >= '0' && c <= '9') return 27 + (c - '0');
    return 0;
}

static void drawText(int x, int y, const char *s, u16 color, int scale) {
    int i, row, col;
    for (i = 0; s[i]; i++) {
        int g = glyphIndex(s[i]);
        for (row = 0; row < 7; row++) {
            uint8_t bits = font[g][row];
            for (col = 0; col < 5; col++) {
                if (bits & (1 << (4 - col)))
                    fillRect(x + col * scale, y + row * scale,
                             scale, scale, color);
            }
        }
        x += 6 * scale;
    }
}

static void drawNumber(int x, int y, int value, u16 color, int scale) {
    char buf[16];
    int i;
    snprintf(buf, sizeof(buf), "%d", value);
    for (i = 0; buf[i]; i++) {
        int g = glyphIndex(buf[i]);
        int row, col;
        for (row = 0; row < 7; row++)
            for (col = 0; col < 5; col++)
                if (font[g][row] & (1 << (4 - col)))
                    fillRect(x + col * scale, y + row * scale,
                             scale, scale, color);
        x += 6 * scale;
    }
}

static void drawCircle(int cx, int cy, int r, u16 color) {
    int x, y;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x*x + y*y <= r*r) putPixel(cx+x, cy+y, color);
}

static void drawSymbol(int symbol, int cx, int cy) {
    u16 white = C15(31,31,31);
    u16 gold = C15(31,24,4);
    u16 blue = C15(7,22,31);
    u16 pink = C15(31,8,19);
    switch (symbol) {
        case 0: /* star */
            line(cx,cy-9,cx+3,cy-2,gold); line(cx+3,cy-2,cx+10,cy-2,gold);
            line(cx+10,cy-2,cx+4,cy+3,gold); line(cx+4,cy+3,cx+6,cy+10,gold);
            line(cx+6,cy+10,cx,cy+5,gold); line(cx,cy+5,cx-6,cy+10,gold);
            line(cx-6,cy+10,cx-4,cy+3,gold); line(cx-4,cy+3,cx-10,cy-2,gold);
            line(cx-10,cy-2,cx-3,cy-2,gold); line(cx-3,cy-2,cx,cy-9,gold);
            break;
        case 1: /* coin */
            drawCircle(cx,cy,10,gold); drawCircle(cx,cy,7,C15(20,13,2));
            drawText(cx-2,cy-4,"1",white,1); break;
        case 2: /* gem */
            line(cx-10,cy-4,cx-4,cy-10,blue); line(cx-4,cy-10,cx+5,cy-10,blue);
            line(cx+5,cy-10,cx+10,cy-3,blue); line(cx+10,cy-3,cx,cy+10,blue);
            line(cx,cy+10,cx-10,cy-4,blue); line(cx-10,cy-4,cx+10,cy-3,blue);
            line(cx-4,cy-10,cx,cy+10,white); break;
        case 3: /* crown */
            line(cx-11,cy+7,cx-11,cy-5,gold); line(cx-11,cy-5,cx-4,cy+1,gold);
            line(cx-4,cy+1,cx,cy-8,gold); line(cx,cy-8,cx+5,cy+1,gold);
            line(cx+5,cy+1,cx+11,cy-5,gold); line(cx+11,cy-5,cx+11,cy+7,gold);
            line(cx-11,cy+7,cx+11,cy+7,gold); break;
        default: /* bell */
            drawCircle(cx,cy-1,8,pink); fillRect(cx-8,cy,16,8,pink);
            fillRect(cx-11,cy+7,22,3,white); drawCircle(cx,cy+12,2,gold);
            break;
    }
}

static void resetTicket(void) {
    int i;
    for (i = 0; i < GRID_COUNT; i++) {
        cells[i].symbol = randomRange(5);
        cells[i].progress = 0;
        cells[i].revealed = false;
    }
    revealedCount = 0;
    lastPrize = 0;
    lastResult = 0;
    ticketActive = true;
    ticketFinished = false;
}

static int calculatePrize(void) {
    int counts[5] = {0,0,0,0,0};
    int i, best = 0;
    for (i = 0; i < GRID_COUNT; i++) counts[cells[i].symbol]++;
    for (i = 0; i < 5; i++) if (counts[i] > best) best = counts[i];
    if (best >= 5) return tickets[selectedTicket].basePrize * 5;
    if (best == 4) return tickets[selectedTicket].basePrize * 2;
    if (best == 3) return tickets[selectedTicket].basePrize;
    return 0;
}

static void finishTicket(void) {
    int prize = calculatePrize();
    ticketActive = false;
    ticketFinished = true;
    ticketsPlayed++;
    lastPrize = prize;
    if (prize > 0) {
        cash += prize;
        totalWon += prize;
        lastResult = 1;
    } else lastResult = 2;
}

static bool buyTicket(int type) {
    if (type < 0 || type >= TICKET_COUNT) return false;
    if (ticketActive || cash < tickets[type].cost) return false;
    selectedTicket = type;
    cash -= tickets[type].cost;
    totalSpent += tickets[type].cost;
    resetTicket();
    return true;
}

static void revealCell(int index) {
    if (!ticketActive || index < 0 || index >= GRID_COUNT) return;
    if (cells[index].revealed) return;
    if (cells[index].progress < 6) cells[index].progress++;
    if (cells[index].progress >= 6) {
        cells[index].revealed = true;
        revealedCount++;
        if (revealedCount >= GRID_COUNT) finishTicket();
    }
}

static int touchToCell(int x, int y) {
    const int left = 27, top = 57, cw = 66, ch = 30, gap = 2;
    int col, row;
    if (x < left || y < top) return -1;
    col = (x - left) / (cw + gap);
    row = (y - top) / (ch + gap);
    if (col < 0 || col > 2 || row < 0 || row > 2) return -1;
    if (x >= left + col*(cw+gap) + cw || y >= top + row*(ch+gap) + ch) return -1;
    return row*3 + col;
}

static void drawCell(int index, int x, int y) {
    u16 border = C15(5,7,13);
    u16 cover = C15(20,22,25);
    u16 silver = C15(27,28,29);
    fillRect(x,y,66,30,border);
    fillRect(x+1,y+1,64,28,cells[index].revealed ? C15(4,6,12) : cover);

    if (cells[index].revealed) {
        drawSymbol(cells[index].symbol, x+33, y+15);
    } else {
        int p = cells[index].progress;
        int k;
        /* Scratched-away flecks become more visible with each rub. */
        for (k = 0; k < 24 - p*3; k++) {
            int px = x + 4 + (k*17 + index*11) % 58;
            int py = y + 3 + (k*7 + index*5) % 24;
            putPixel(px, py, silver);
            if ((k & 3) == 0) putPixel(px+1,py,silver);
        }
        fillRect(x+5,y+5,56,2,C15(31,31,31));
        drawText(x+25,y+12,"?",C15(4,5,8),1);
    }
}

static void drawBottomScreen(void) {
    int i, x, y;
    activeFB = mainFB;
    u16 bg = C15(2,4,10);
    u16 white = C15(31,31,31);
    u16 cyan = C15(8,25,31);
    u16 gold = C15(31,23,5);
    u16 panel = C15(7,10,19);

    for (i = 0; i < SCREEN_W*SCREEN_H; i++) mainFB[i] = bg;

    fillRect(0,0,256,34,panel);
    fillRect(0,33,256,2,cyan);
    drawText(12,10,"SCRATCH CARD",white,2);

    if (!ticketActive && !ticketFinished) {
        drawText(18,53,"CHOOSE YOUR TICKET",white,1);
        for (i = 0; i < TICKET_COUNT; i++) {
            x = 8 + i*83;
            fillRect(x,88,78,62,tickets[i].color);
            rect(x,88,78,62,white);
            drawText(x+7,98,tickets[i].name,white,1);
            drawText(x+13,121,"COST",white,1);
            drawNumber(x+43,120,tickets[i].cost,gold,1);
        }
        drawText(20,165,"TAP A CARD TO BUY",cyan,1);
        drawText(34,178,"A OR X TO BUY",white,1);
    } else {
        drawText(12,42,tickets[selectedTicket].name,white,1);
        drawText(145,42,"RUB TO REVEAL",cyan,1);
        for (i = 0; i < GRID_COUNT; i++) {
            x = 27 + (i%3)*68;
            y = 57 + (i/3)*32;
            drawCell(i,x,y);
        }
        fillRect(12,157,232,27,panel);
        if (ticketActive) {
            drawText(22,167,"REVEALED",white,1);
            drawNumber(83,166,revealedCount, gold,1);
            drawText(101,167,"/ 9",white,1);
            drawText(150,167,"KEEP RUBBING",cyan,1);
        } else {
            if (lastPrize > 0) {
                drawText(22,167,"YOU WON",gold,1);
                drawNumber(88,166,lastPrize,gold,1);
                drawText(122,167,"CASH",white,1);
            } else {
                drawText(22,167,"NO MATCH THIS TIME",white,1);
            }
            drawText(174,167,"A = NEXT",cyan,1);
        }
    }
}

static void drawTopScreen(void) {
    int i;
    u16 bg = C15(2,4,10);
    u16 white = C15(31,31,31);
    u16 cyan = C15(8,25,31);
    u16 gold = C15(31,23,5);
    u16 panel = C15(7,10,19);

    activeFB = topFB;
    for (i = 0; i < SCREEN_W*SCREEN_H; i++) topFB[i] = bg;

    fillRect(0,0,256,34,panel);
    fillRect(0,33,256,2,cyan);
    drawText(35,10,"SCRITCHY SCRATCHY",white,2);

    fillRect(10,45,236,42,panel);
    drawText(20,54,"CASH",cyan,1);
    drawText(100,54,"TOTAL WON",cyan,1);
    drawText(184,54,"SPENT",cyan,1);
    drawText(20,70,"$",white,1);
    drawNumber(29,69,cash,gold,1);
    drawText(100,70,"$",white,1);
    drawNumber(157,69,totalWon,gold,1);
    drawText(184,70,"$",white,1);
    drawNumber(217,69,totalSpent,gold,1);

    fillRect(10,96,236,35,panel);
    drawText(20,104,"CARDS PLAYED",cyan,1);
    drawNumber(115,103,ticketsPlayed,white,2);

    fillRect(10,139,236,43,panel);
    if (ticketActive || ticketFinished) {
        drawText(20,147,"CURRENT",cyan,1);
        drawText(82,147,tickets[selectedTicket].name,white,1);
        drawText(20,164,"REVEALED",cyan,1);
        drawNumber(85,162,revealedCount,gold,1);
        drawText(101,164,"/ 9",white,1);
        if (lastResult == 1) {
            drawText(145,164,"WIN",gold,1);
            drawText(174,164,"$",white,1);
            drawNumber(183,162,lastPrize,gold,1);
        } else if (lastResult == 2) {
            drawText(145,164,"NO WIN",white,1);
        } else {
            drawText(145,164,"PLAYING",cyan,1);
        }
    } else {
        drawText(20,148,"CHOOSE A TICKET",cyan,1);
        drawText(20,165,"START WITH $20",white,1);
    }
}

static void drawHelpScreen(void) {
    int i;
    u16 bg = C15(2,4,10);
    u16 white = C15(31,31,31);
    u16 cyan = C15(8,25,31);
    activeFB = topFB;
    for (i = 0; i < SCREEN_W*SCREEN_H; i++) topFB[i] = bg;
    fillRect(0,0,256,34,C15(7,10,19));
    drawText(75,10,"HOW TO PLAY",white,2);
    drawText(16,48,"1 BUY A SCRATCH CARD",cyan,1);
    drawText(16,70,"2 RUB ALL 9 SQUARES",white,1);
    drawText(16,92,"3 MATCH 3 OR MORE",cyan,1);
    drawText(16,114,"3 MATCH = BASE PRIZE",white,1);
    drawText(16,134,"4 MATCH = 2X PRIZE",white,1);
    drawText(16,154,"5+ MATCH = 5X PRIZE",white,1);
    drawText(16,176,"SELECT TO RETURN",cyan,1);
}

static void resetGame(void) {
    cash = START_CASH;
    totalWon = 0;
    totalSpent = 0;
    ticketsPlayed = 0;
    selectedTicket = 0;
    revealedCount = 0;
    lastPrize = 0;
    lastResult = 0;
    ticketActive = false;
    ticketFinished = false;
    showHelp = false;
}

int main(void) {
    touchPosition touch;
    int i;

    /* Proven dual-screen layout: main framebuffer below, bitmap BG above. */
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    {
        int bg = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
        topVRAMPtr = bgGetGfxPtr(bg);
        for (i = 0; i < 256*256; i++) topVRAMPtr[i] = C15(2,4,10);
    }
    bgUpdate();
    lcdMainOnBottom();

    rngState ^= (uint32_t)timerElapsed(0) ^ (uint32_t)REG_VCOUNT;
    if (rngState == 0) rngState = 0xA53C91E7;

    for (i = 0; i < GRID_COUNT; i++) {
        cells[i].symbol = 0;
        cells[i].progress = 0;
        cells[i].revealed = false;
    }

    drawBottomScreen();
    drawTopScreen();
    copyFB(VRAM_A, mainFB);
    copyFB(topVRAMPtr, topFB);

    while (1) {
        scanKeys();
        touchRead(&touch);

        {
            u32 down = keysDown();
            u32 held = keysHeld();

            if (down & KEY_START) resetGame();

            if (down & KEY_SELECT) showHelp = !showHelp;
            if (down & KEY_Y) showHelp = false;

            if (!showHelp) {
                if (down & KEY_B) {
                    if (!ticketActive)
                        selectedTicket = (selectedTicket + 1) % TICKET_COUNT;
                }

                if ((down & KEY_A) || (down & KEY_X)) {
                    if (!ticketActive) {
                        if (ticketFinished) {
                            if (cash >= tickets[selectedTicket].cost)
                                buyTicket(selectedTicket);
                        } else {
                            buyTicket(selectedTicket);
                        }
                    }
                }

                if (ticketActive && (held & KEY_TOUCH)) {
                    int idx = touchToCell(touch.px, touch.py);
                    if (scratchCooldown > 0) scratchCooldown--;
                    else if (idx >= 0) {
                        revealCell(idx);
                        scratchCooldown = 2;
                    }
                } else {
                    scratchCooldown = 0;
                }

                /* Touch ticket choices before a card is active. */
                if (!ticketActive && !ticketFinished && (held & KEY_TOUCH)) {
                    if (touch.py >= 88 && touch.py < 150) {
                        int choice = touch.px / 83;
                        if (choice >= 0 && choice < TICKET_COUNT) {
                            if (buyTicket(choice)) scratchCooldown = 8;
                        }
                    }
                }

                /* After a finished ticket, tapping the lower result strip buys next. */
                if (ticketFinished && (held & KEY_TOUCH) &&
                    touch.py >= 157 && touch.px >= 160 &&
                    cash >= tickets[selectedTicket].cost) {
                    if (scratchCooldown == 0) {
                        buyTicket(selectedTicket);
                        scratchCooldown = 8;
                    }
                }
            }
        }

        if ((frameCounter & 3) == 0) {
            if (showHelp) drawHelpScreen();
            else drawTopScreen();
            drawBottomScreen();
            copyFB(VRAM_A, mainFB);
            copyFB(topVRAMPtr, topFB);
        }

        frameCounter++;
        swiWaitForVBlank();
    }

    return 0;
}
