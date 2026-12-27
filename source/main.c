
#include <nds.h>
#include <stdio.h>
#include <string.h>

#define SCREEN_W 256
#define SCREEN_H 192

static u16 mainFB[SCREEN_W * SCREEN_H];
static u16 topFB[SCREEN_W * SCREEN_H];

static u16* currentFB;

static void putPixel(int x, int y, u16 color)
{
    if (x < 0 || x >= SCREEN_W ||
        y < 0 || y >= SCREEN_H)
        return;

    currentFB[y * SCREEN_W + x] = color;
}

static void fillScreen(u16 color)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        currentFB[i] = color;
}

static void copyFB(u16* dst, const u16* src)
{
    u32* d = (u32*)dst;
    const u32* s = (const u32*)src;

    for (int i = 0; i < (SCREEN_W * SCREEN_H) / 2; i++)
        d[i] = s[i];
}

static void initializeDisplay(void)
{
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);

    int topBG = bgInitSub(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    bgUpdate();

    u16* topVRAM = bgGetGfxPtr(topBG);

    lcdMainOnBottom();

    currentFB = mainFB;
    fillScreen(RGB15(5, 5, 8));

    currentFB = topFB;
    fillScreen(RGB15(0, 20, 31));

    currentFB = mainFB;

    swiWaitForVBlank();

    copyFB(VRAM_A, mainFB);
    copyFB(topVRAM, topFB);
}

int main(void)
{
    initializeDisplay();

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
