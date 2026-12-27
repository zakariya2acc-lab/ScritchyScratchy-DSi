
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>

// ==========================================
// SCRITCHY SCRATCHY DSi
// Scratch Card System - Version 0.2
// ==========================================

typedef struct {
    unsigned long long money;
    unsigned int totalScratches;
    unsigned int ticketsBought;
} GameData;

static GameData game = {100, 0, 0};

static PrintConsole topConsole;
static PrintConsole bottomConsole;

#define GRID_SIZE 3
#define SYMBOL_COUNT 4

static const char *symbols[SYMBOL_COUNT] = {
    "$5", "$10", "$20", "$50"
};

static const int rewards[SYMBOL_COUNT] = {
    5, 10, 20, 50
};

static int ticket[GRID_SIZE][GRID_SIZE];
static bool revealed[GRID_SIZE][GRID_SIZE];

static bool ticketFinished = false;
static int ticketPrize = 0;

// ==========================================
// GENERATE NEW TICKET
// ==========================================

void generateTicket(void) {

    for (int y = 0; y < GRID_SIZE; y++) {
        for (int x = 0; x < GRID_SIZE; x++) {

            ticket[y][x] = rand() % SYMBOL_COUNT;
            revealed[y][x] = false;
        }
    }

    ticketFinished = false;
    ticketPrize = 0;

    game.ticketsBought++;
}

// ==========================================
// TOP SCREEN
// ==========================================

void drawTopScreen(void) {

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
    iprintf("DSi Edition - V0.2");
}

// ==========================================
// DRAW BOTTOM SCREEN
// ==========================================

void drawBottomScreen(void) {

    consoleSelect(&bottomConsole);
    consoleClear();

    iprintf("\x1b[2;7H");
    iprintf("SCRATCH TICKET");

    iprintf("\x1b[4;3H");
    iprintf("Reveal all 9 symbols!");

    for (int y = 0; y < GRID_SIZE; y++) {

        for (int x = 0; x < GRID_SIZE; x++) {

            int screenRow = 6 + y * 3;
            int screenCol = 3 + x * 9;

            iprintf("\x1b[%d;%dH",
                    screenRow, screenCol);

            if (revealed[y][x]) {

                iprintf("[%-5s]",
                        symbols[ticket[y][x]]);

            } else {

                iprintf("[#####]");
            }
        }
    }

    iprintf("\x1b[17;3H");

    if (ticketFinished) {

        if (ticketPrize > 0) {
            iprintf("YOU WON $%d!", ticketPrize);
        } else {
            iprintf("NO WIN THIS TIME!");
        }

        iprintf("\x1b[20;4H");
        iprintf("TAP FOR NEW TICKET");

    } else {

        iprintf("SCRATCH WITH STYLUS!");
    }
}

// ==========================================
// CHECK TICKET
// ==========================================

void checkTicket(void) {

    bool allRevealed = true;

    for (int y = 0; y < GRID_SIZE; y++) {
        for (int x = 0; x < GRID_SIZE; x++) {

            if (!revealed[y][x]) {
                allRevealed = false;
            }
        }
    }

    if (!allRevealed || ticketFinished) {
        return;
    }

    ticketFinished = true;
    ticketPrize = 0;

    // Check horizontal winning rows

    for (int y = 0; y < GRID_SIZE; y++) {

        int first = ticket[y][0];

        if (ticket[y][1] == first &&
            ticket[y][2] == first) {

            ticketPrize += rewards[first];
        }
    }

    game.money += ticketPrize;

    drawTopScreen();
    drawBottomScreen();
}

// ==========================================
// INPUT SYSTEM
// ==========================================

void updateInput(void) {

    scanKeys();

    if (!(keysHeld() & KEY_TOUCH)) {
        return;
    }

    touchPosition touch;
    touchRead(&touch);

    // New ticket button

    if (ticketFinished) {

        if (touch.px >= 32 &&
            touch.px <= 224 &&
            touch.py >= 152) {

            generateTicket();
            drawBottomScreen();
            drawTopScreen();
        }

        return;
    }

    // Scratch area

    if (touch.px < 24 ||
        touch.px >= 231 ||
        touch.py < 40 ||
        touch.py >= 136) {

        return;
    }

    int x = (touch.px - 24) / 69;
    int y = (touch.py - 40) / 32;

    if (x >= 0 && x < GRID_SIZE &&
        y >= 0 && y < GRID_SIZE) {

        if (!revealed[y][x]) {

            revealed[y][x] = true;

            game.totalScratches++;

            checkTicket();

            if (!ticketFinished) {
                drawBottomScreen();
            }
        }
    }
}

// ==========================================
// INITIALIZE GAME
// ==========================================

void initializeGame(void) {

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);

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

    consoleInit(
        &bottomConsole,
        0,
        BgType_Text4bpp,
        BgSize_T_256x256,
        31,
        0,
        true,
        true
    );

    srand(12345);

    generateTicket();

    drawTopScreen();
    drawBottomScreen();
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
