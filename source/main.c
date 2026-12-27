
#include <nds.h>

#define SCREEN_W 256
#define SCREEN_H 192
#define VRAM_W 256
#define VRAM_H 256

static void drawTestScreen(u16 *vram, u16 color)
{
    for (int y = 0; y < VRAM_H; y++)
    {
        for (int x = 0; x < VRAM_W; x++)
        {
            u16 pixel = color;

            // إطار أبيض
            if (x < 5 || x >= 251 ||
                y < 5 || y >= 251)
            {
                pixel = RGB15(31, 31, 31);
            }

            // مربع أحمر
            if (x >= 30 && x < 110 &&
                y >= 50 && y < 130)
            {
                pixel = RGB15(31, 0, 0);
            }

            // مربع أخضر
            if (x >= 140 && x < 220 &&
                y >= 50 && y < 130)
            {
                pixel = RGB15(0, 31, 0);
            }

            vram[y * VRAM_W + x] = pixel | BIT(15);
        }
    }
}

int main(void)
{
    // Main screen
    videoSetMode(MODE_5_2D | DISPLAY_BG3_ACTIVE);
    vramSetBankA(VRAM_A_MAIN_BG);

    // Sub screen
    videoSetModeSub(MODE_5_2D | DISPLAY_BG3_ACTIVE);
    vramSetBankC(VRAM_C_SUB_BG);

    // Initialize bitmap backgrounds
    int mainBG = bgInit(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    int subBG = bgInitSub(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    // Get VRAM pointers
    u16 *mainVRAM = (u16 *)bgGetGfxPtr(mainBG);
    u16 *subVRAM  = (u16 *)bgGetGfxPtr(subBG);

    // Draw test graphics
    drawTestScreen(mainVRAM, RGB15(0, 0, 20));
    drawTestScreen(subVRAM, RGB15(0, 20, 0));

    // Put main engine on bottom screen
    lcdMainOnBottom();

    bgUpdate();

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
