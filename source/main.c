
#include <nds.h>
#include <string.h>

static void setupScreen(int bg, bool sub)
{
    u16 *tiles = (u16 *)bgGetGfxPtr(bg);
    u16 *map = (u16 *)bgGetMapPtr(bg);

    // Tile 0: solid color
    for (int i = 0; i < 16; i++)
        tiles[i] = 0x1111;

    // Tile 1: transparent color
    for (int i = 16; i < 32; i++)
        tiles[i] = 0x0000;

    // Initialize complete tile map
    for (int i = 0; i < 1024; i++)
        map[i] = 1;

    // Draw one visible tile
    map[0] = 0;

    if (sub)
    {
        BG_PALETTE_SUB[0] = RGB15(0, 0, 20);
        BG_PALETTE_SUB[1] = RGB15(31, 0, 0);
    }
    else
    {
        BG_PALETTE[0] = RGB15(0, 0, 20);
        BG_PALETTE[1] = RGB15(0, 31, 0);
    }
}

int main(void)
{
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);

    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    int top = bgInit(
        0, BgType_Text4bpp,
        BgSize_T_256x256, 0, 1
    );

    int bottom = bgInitSub(
        0, BgType_Text4bpp,
        BgSize_T_256x256, 0, 1
    );

    setupScreen(top, false);
    setupScreen(bottom, true);

    while (1)
        swiWaitForVBlank();

    return 0;
}
