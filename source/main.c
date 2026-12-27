
#include <nds.h>

int main(void)
{
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);

    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    int bgMain = bgInit(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    int bgSub = bgInitSub(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    u16* top = bgGetGfxPtr(bgMain);
    u16* bottom = bgGetGfxPtr(bgSub);

    u16 red = RGB15(31, 0, 0) | BIT(15);
    u16 blue = RGB15(0, 0, 31) | BIT(15);

    for (int i = 0; i < 256 * 256; i++)
    {
        top[i] = red;
        bottom[i] = blue;
    }

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
