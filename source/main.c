
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ======================================
// SCRITCHY SCRATCHY - NINTENDO DSi
// Main Game Engine
// ======================================

#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 192

typedef struct {
    unsigned long long money;
    unsigned int totalScratches;
    unsigned int ticketsBought;
} GameData;

static GameData game = {
    100,
    0,
    0
};

static bool stylusWasDown = false;

// ======================================
// COLORS
// ======================================

#define COLOR_BG       RGB15(3, 3, 5)
#define COLOR_WHITE    RGB15(31, 31, 31)
#define COLOR_GREEN    RGB15(0, 27, 8)
#define COLOR_YELLOW   RGB15(31, 25, 0)
#define COLOR_GRAY     RGB15(12, 12, 14)
#define COLOR_RED      RGB15(31, 3, 3)

// ======================================
// TOP SCREEN
// ======================================

void drawTopScreen(void) {

    consoleClear();

    iprintf("\x1b[2J");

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
    iprintf("Nintendo DSi Edition");
}

// ======================================
// BOTTOM SCREEN
// ======================================

void drawBottomScreen(void) {

    consoleClear();

    iprintf("\x1b[2J");

    iprintf("\x1b[1;5H");
    iprintf("SCRATCH TICKET");

    iprintf("\x1b[4;3H");
    iprintf("+------------------------+");

    iprintf("\x1b[6;3H");
    iprintf("|                        |");

    iprintf("\x1b[8;3H");
    iprintf("|       SCRATCH ME       |");

    iprintf("\x1b[10;3H");
    iprintf("|                        |");

    iprintf("\x1b[12;3H");
    iprintf("+------------------------+");

    iprintf("\x1b[15;3H");
    iprintf("Touch the ticket!");

    iprintf("\x1b[18;3H");
    iprintf("Tap to scratch");
}

// ======================================
// GAME INPUT
// ======================================

void updateInput(void) {

    scanKeys();

    touchPosition touch;
    bool stylusDown = keysHeld() & KEY_TOUCH;

    if (stylusDown && !stylusWasDown) {

        touchRead(&touch);

        if (touch.px >= 20 &&
            touch.px <= 236 &&
            touch.py >= 45 &&
            touch.py <= 145) {

            game.totalScratches++;
            game.money += 5;

            drawTopScreen();
        }
    }

    stylusWasDown = stylusDown;
}

// ======================================
// INITIALIZATION
// ======================================

void initializeGame(void) {

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);

    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    consoleDemoInit();
    consoleDemoInitSub();

    drawTopScreen();
    drawBottomScreen();
}

// ======================================
// MAIN
// ======================================

int main(void) {

    initializeGame();

    while (1) {

        updateInput();

        swiWaitForVBlank();
    }

    return 0;
}
