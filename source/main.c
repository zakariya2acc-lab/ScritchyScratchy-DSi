
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ==========================================
// SCRITCHY SCRATCHY DSi
// REAL SCRATCH ENGINE - VERSION 0.3
// ==========================================

#define SCREEN_W 256
#define SCREEN_H 192

#define GRID 3
#define CELLS 9

#define CELL_W 68
#define CELL_H 40
#define CELL_GAP_X 8
#define CELL_GAP_Y 7
#define START_X 14
#define START_Y 32

#define BRUSH_RADIUS 7
#define SCRATCH_LIMIT 55

#define RGB(r,g,b) RGB15(r,g,b)

typedef struct {
    unsigned long long money;
    unsigned int totalScratches;
    unsigned int ticketsBought;
} GameData;

static GameData game = {100, 0, 0};

static PrintConsole topConsole;

static int bitmapBG;
static u16* framebuffer;
static u16 baseImage[SCREEN_W * SCREEN_H];

static u8 scratched[SCREEN_W * SCREEN_H];

static int ticket[CELLS];
static int scratchCount[CELLS];
static bool revealed[CELLS];

static bool ticketFinished = false;
static int ticketPrize = 0;

// ==========================================
// COLORS
// ==========================================

#define BG_COLOR       RGB(3, 3, 5)
#define SILVER_1       RGB(22, 23, 25)
#define SILVER_2       RGB(17, 18, 20)
#define SILVER_3       RGB(26, 27, 29)
#define WHITE          RGB(31, 31, 31)
#define GOLD           RGB(31, 24, 3)

// ==========================================
// DRAW PIXEL
// ==========================================

static void putPixel(u16* target, int x, int y, u16 color) {

    if (x < 0 || x >= SCREEN_W ||
        y < 0 || y >= SCREEN_H) return;

    target[y * SCREEN_W + x] = color;
}

// ==========================================
// DRAW RECTANGLE
// ==========================================

static void fillRect(
    u16* target,
    int x, int y,
    int w, int h,
    u16 color
) {

    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            putPixel(target, px, py, color);
        }
    }
}

// ==========================================
// DRAW CIRCLE
// ==========================================

static void fillCircle(
    u16* target,
    int cx, int cy,
    int radius,
    u16 color
) {

    for (int y = -radius; y <= radius; y++) {
        for (int x = -radius; x <= radius; x++) {

            if (x*x + y*y <= radius*radius) {
                putPixel(target, cx+x, cy+y, color);
            }
        }
    }
}

// ==========================================
// CELL POSITION
// ==========================================

static int cellX(int index) {
    return START_X + (index % GRID) * (CELL_W + CELL_GAP_X);
}

static int cellY(int index) {
    return START_Y + (index / GRID) * (CELL_H + CELL_GAP_Y);
}

// ==========================================
// DRAW SYMBOL UNDER SILVER
// ==========================================

static void drawSymbol(int index) {

    int x = cellX(index);
    int y = cellY(index);

    u16 colors[4] = {
        RGB(5, 25, 10),
        RGB(5, 15, 29),
        RGB(29, 21, 3),
        RGB(28, 5, 8)
    };

    u16 color = colors[ticket[index]];

    fillRect(baseImage, x, y, CELL_W, CELL_H, color);

    if (ticket[index] == 0) {

        fillCircle(baseImage, x+34, y+20, 12, GOLD);
        fillCircle(baseImage, x+34, y+20, 7, RGB(10,10,10));

    } else if (ticket[index] == 1) {

        fillRect(baseImage, x+22, y+8, 24, 24, WHITE);
        fillRect(baseImage, x+27, y+13, 14, 14, color);

    } else if (ticket[index] == 2) {

        for (int i = 0; i < 5; i++) {
            fillRect(baseImage, x+14+i*9, y+9, 5, 22, GOLD);
        }

    } else {

        fillCircle(baseImage, x+34, y+20, 14, WHITE);
        fillCircle(baseImage, x+34, y+20, 8, GOLD);
    }
}

// ==========================================
// DRAW SILVER COATING
// ==========================================

static void drawSilverCell(int index) {

    int x = cellX(index);
    int y = cellY(index);

    for (int py = 0; py < CELL_H; py++) {
        for (int px = 0; px < CELL_W; px++) {

            u16 color;

            if ((px + py) % 7 == 0) {
                color = SILVER_3;
            } else if ((px + py) % 3 == 0) {
                color = SILVER_2;
            } else {
                color = SILVER_1;
            }

            putPixel(framebuffer, x+px, y+py, color);
        }
    }
}

// ==========================================
// DRAW CARD FRAME
// ==========================================

static void drawCardFrame(int index) {

    int x = cellX(index);
    int y = cellY(index);

    fillRect(framebuffer, x-2, y-2,
             CELL_W+4, CELL_H+4, GOLD);

    fillRect(framebuffer, x, y,
             CELL_W, CELL_H, SILVER_1);
}

// ==========================================
// CREATE NEW TICKET
// ==========================================

static void generateTicket(void) {

    memset(scratched, 0, sizeof(scratched));

    for (int i = 0; i < CELLS; i++) {

        ticket[i] = rand() % 4;
        scratchCount[i] = 0;
        revealed[i] = false;
    }

    ticketFinished = false;
    ticketPrize = 0;

    game.ticketsBought++;
}

// ==========================================
// RENDER TICKET
// ==========================================

static void drawTicket(void) {

    fillRect(framebuffer, 0, 0,
             SCREEN_W, SCREEN_H, BG_COLOR);

    for (int i = 0; i < CELLS; i++) {

        drawSymbol(i);
        drawCardFrame(i);
        drawSilverCell(i);
    }

    swiWaitForVBlank();
}

// ==========================================
// TOP SCREEN
// ==========================================

static void drawTopScreen(void) {

    consoleSelect(&topConsole);
    consoleClear();

    iprintf("\x1b[2;5H");
    iprintf("SCRITCHY SCRATCHY");

    iprintf("\x1b[5;3H");
    iprintf("YOUR MONEY");

    iprintf("\x1b[7;3H");
    iprintf("$%llu", game.money);

    iprintf("\x1b[11;3H");
    iprintf("STATISTICS");

    iprintf("\x1b[13;3H");
    iprintf("Scratches: %u", game.totalScratches);

    iprintf("\x1b[14;3H");
    iprintf("Tickets: %u", game.ticketsBought);

    iprintf("\x1b[18;3H");
    iprintf("SCRATCH ENGINE V0.3");
}

// ==========================================
// SCRATCH PIXELS
// ==========================================

static void scratchAt(int px, int py) {

    int index = -1;

    for (int i = 0; i < CELLS; i++) {

        int x = cellX(i);
        int y = cellY(i);

        if (px >= x && px < x + CELL_W &&
            py >= y && py < y + CELL_H) {

            index = i;
            break;
        }
    }

    if (index < 0 || revealed[index]) return;

    int cx = cellX(index);
    int cy = cellY(index);

    for (int dy = -BRUSH_RADIUS;
         dy <= BRUSH_RADIUS; dy++) {

        for (int dx = -BRUSH_RADIUS;
             dx <= BRUSH_RADIUS; dx++) {

            if (dx*dx + dy*dy >
                BRUSH_RADIUS*BRUSH_RADIUS) continue;

            int x = px + dx;
            int y = py + dy;

            if (x < cx || x >= cx + CELL_W ||
                y < cy || y >= cy + CELL_H) continue;

            int pos = y * SCREEN_W + x;

            if (!scratched[pos]) {

                scratched[pos] = 1;

                framebuffer[pos] = baseImage[pos];

                scratchCount[index]++;
            }
        }
    }

    game.totalScratches++;

    int area = CELL_W * CELL_H;
    int threshold = area * SCRATCH_LIMIT / 100;

    if (scratchCount[index] >= threshold) {

        revealed[index] = true;

        for (int y = cy; y < cy + CELL_H; y++) {
            for (int x = cx; x < cx + CELL_W; x++) {

                int pos = y * SCREEN_W + x;

                scratched[pos] = 1;
                framebuffer[pos] = baseImage[pos];
            }
        }
    }
}

// ==========================================
// CHECK WIN
// ==========================================

static void checkTicket(void) {

    for (int i = 0; i < CELLS; i++) {
        if (!revealed[i]) return;
    }

    ticketFinished = true;
    ticketPrize = 0;

    for (int row = 0; row < GRID; row++) {

        int first = ticket[row*GRID];

        if (ticket[row*GRID+1] == first &&
            ticket[row*GRID+2] == first) {

            ticketPrize += (first + 1) * 5;
        }
    }

    game.money += ticketPrize;

    drawTopScreen();
}

// ==========================================
// INPUT
// ==========================================

static void updateInput(void) {

    scanKeys();

    if (keysHeld() & KEY_TOUCH) {

        touchPosition touch;
        touchRead(&touch);

        if (!ticketFinished) {

            scratchAt(touch.px, touch.py);

            checkTicket();

        } else if (touch.px > 35 &&
                   touch.px < 220 &&
                   touch.py > 145) {

            generateTicket();
            drawTicket();
            drawTopScreen();
        }
    }
}

// ==========================================
// INITIALIZE
// ==========================================

static void initializeGame(void) {

    videoSetMode(MODE_0_2D);

    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    consoleInit(
        &topConsole,
        0,
        BgType_Text4bpp,
        BgSize_T_256x256,
        31,
        0,
        false,
        true
    );

    videoSetModeSub(
        MODE_5_2D | DISPLAY_BG2_ACTIVE
    );

    bitmapBG = bgInitSub(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    framebuffer = (u16*)bgGetGfxPtrSub(bitmapBG);

    memset(baseImage, 0, sizeof(baseImage));
    memset(scratched, 0, sizeof(scratched));

    srand(12345);

    generateTicket();
    drawTicket();
    drawTopScreen();
}

// ==========================================
// MAIN
// ==========================================

int main(void) {

    initializeGame();

    while (1) {

        updateInput();

        swiWaitForVBlank();
    }

    return 0;
}
