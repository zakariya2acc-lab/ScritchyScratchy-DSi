
#include <nds.h>

int main(void)
{
    // Enable BG2 bitmap mode on both screens
    videoSetMode(MODE_5_2D | DISPLAY_BG2_ACTIVE);
    videoSetModeSub(MODE_5_2D | DISPLAY_BG2_ACTIVE);

    // Map VRAM
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);

    // Initialize BG2
    int mainBG = bgInit(
        2,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    int subBG = bgInitSub(
        2,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    // Direct VRAM addresses
    u16* mainPixels = (u16*)0x06000000;
    u16* subPixels  = (u16*)0x06200000;

    // Fill both screens
    for (int i = 0; i < 256 * 256; i++)
    {
        mainPixels[i] = RGB15(31, 0, 0) | BIT(15);
        subPixels[i]  = RGB15(0, 0, 31) | BIT(15);
    }

    bgShow(mainBG);
    bgShow(subBG);

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
