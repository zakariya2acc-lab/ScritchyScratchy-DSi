
#include <nds.h>

int main(void)
{
    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);

    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    int bg = bgInit(
        0,
        BgType_Text4bpp,
        BgSize_T_256x256,
        0,
        1
    );

    int bgSub = bgInitSub(
        0,
        BgType_Text4bpp,
        BgSize_T_256x256,
        0,
        1
    );

    BG_PALETTE[1] = RGB15(31, 0, 0);
    BG_PALETTE_SUB[1] = RGB15(0, 31, 0);

    u16 *map = bgGetMapPtr(bg);
    u16 *mapSub = bgGetMapPtr(bgSub);

    map[0] = 1;
    mapSub[0] = 1;

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
